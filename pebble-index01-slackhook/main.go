package slackhook

import (
	"context"
	"fmt"
	"log/slog"
	"net/http"
	"os"
	"strings"

	"github.com/GoogleCloudPlatform/functions-framework-go/functions"
)

const (
	authHeader    = "X-Auth"
	triggerHeader = "X-Index-Trigger"
	maxFormMemory = 1 << 20

	triggerDoubleClickHold = "double-click-hold"
)

func init() {
	functions.HTTP("PebbleIndexSlackhook", handler)
	slog.SetDefault(slog.New(slog.NewJSONHandler(os.Stdout, nil)))
}

type config struct {
	slackURL      string
	authToken     string
	anthropicKey  string
	agentID       string
	environmentID string
	stateBucket   string
}

func loadConfig() config {
	return config{
		slackURL:      os.Getenv("SLACK_WEBHOOK_URL"),
		authToken:     os.Getenv("AUTH_TOKEN"),
		anthropicKey:  os.Getenv("ANTHROPIC_API_KEY"),
		agentID:       os.Getenv("AGENT_ID"),
		environmentID: os.Getenv("ENVIRONMENT_ID"),
		stateBucket:   os.Getenv("SESSION_STATE_BUCKET"),
	}
}

func (c config) claudeEnabled() bool {
	return c.anthropicKey != "" && c.agentID != "" && c.environmentID != "" && c.stateBucket != ""
}

func handler(w http.ResponseWriter, r *http.Request) {
	cfg := loadConfig()
	if cfg.authToken == "" || cfg.slackURL == "" {
		slog.Error("missing required env vars")
		http.Error(w, "server misconfigured", http.StatusInternalServerError)
		return
	}

	if r.Method != http.MethodPost {
		http.Error(w, "method not allowed", http.StatusMethodNotAllowed)
		return
	}
	if r.Header.Get(authHeader) != cfg.authToken {
		slog.Warn("auth failed")
		http.Error(w, "forbidden", http.StatusForbidden)
		return
	}

	if err := r.ParseMultipartForm(maxFormMemory); err != nil {
		slog.Warn("multipart parse failed", "error", err)
		http.Error(w, "bad request", http.StatusBadRequest)
		return
	}

	transcription := strings.TrimSpace(r.FormValue("transcription"))
	if transcription == "" {
		// 音声のみのペイロードはリトライさせず正常終了で捨てる
		slog.Info("no transcription, skipped")
		fmt.Fprintln(w, "ok")
		return
	}

	isQuestion := r.Header.Get(triggerHeader) == triggerDoubleClickHold
	payload := notePayload(transcription)
	if isQuestion {
		payload = attachmentPayload(colorUser, labelUser, transcription)
	}
	if err := postToSlack(cfg.slackURL, payload); err != nil {
		slog.Error("slack post failed", "error", err)
		http.Error(w, "slack post failed", http.StatusBadGateway)
		return
	}

	if isQuestion {
		if cfg.claudeEnabled() {
			// Pebbleアプリは2分でタイムアウトし自動リトライしないため、
			// 先に200を返しClaude連携はバックグラウンドで行う
			go answerWithClaude(context.Background(), cfg, transcription)
		} else {
			slog.Warn("claude disabled: missing env vars, slack post only")
		}
	}

	slog.Info("posted to slack", "chars", len(transcription))
	fmt.Fprintln(w, "ok")
}
