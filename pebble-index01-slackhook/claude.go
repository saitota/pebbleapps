package slackhook

import (
	"context"
	"errors"
	"fmt"
	"log/slog"
	"net/http"
	"strings"
	"sync"
	"time"

	"github.com/anthropics/anthropic-sdk-go"
	"github.com/anthropics/anthropic-sdk-go/option"
	"github.com/anthropics/anthropic-sdk-go/packages/ssestream"
)

const (
	// web検索を含むagentループが完了するまでの上限
	claudeTimeout = 10 * time.Minute
	// ストリーム切断後にセッション完了を待つポーリング間隔
	pollInterval = 5 * time.Second
)

var (
	errSessionTerminated = errors.New("session terminated")
	errStreamInterrupted = errors.New("event stream interrupted")

	// 同一セッションへの並行exchangeでストリームに互いの応答が混入するのを防ぐ。
	// この直列化はプロセス内でのみ有効で、Taskfileのdeployにある--max-instances=1が前提。
	// インスタンス数を増やすならGCS等での分散排他に置き換えが必要
	claudeMu sync.Mutex
)

func answerWithClaude(ctx context.Context, cfg config, question string) {
	ctx, cancel := context.WithTimeout(ctx, claudeTimeout)
	defer cancel()

	claudeMu.Lock()
	reply, err := runClaudeExchange(ctx, cfg, question)
	claudeMu.Unlock()

	if err != nil {
		slog.Error("claude exchange failed", "error", err)
		payload := attachmentPayload(colorError, labelAgent, "応答の取得に失敗: "+err.Error())
		if perr := postToSlack(cfg.slackURL, payload); perr != nil {
			slog.Error("slack error post failed", "error", perr)
		}
		return
	}
	if reply == "" {
		reply = "(応答テキストなし)"
	}
	if err := postClaudeReply(cfg.slackURL, reply); err != nil {
		slog.Error("slack reply post failed", "error", err)
		return
	}
	slog.Info("posted claude reply", "chars", len(reply))
}

// runClaudeExchange は保存済みセッションで質問を送り、
// セッションが使えなくなっていたら作り直して一度だけ再試行する
func runClaudeExchange(ctx context.Context, cfg config, question string) (string, error) {
	client := anthropic.NewClient(option.WithAPIKey(cfg.anthropicKey))

	sessionID, gen, err := loadSessionID(ctx, cfg.stateBucket)
	if err != nil {
		return "", fmt.Errorf("load session id: %w", err)
	}

	if sessionID != "" {
		reply, err := exchange(ctx, client, sessionID, question)
		if err == nil {
			return reply, nil
		}
		if !isSessionUnusable(err) {
			return "", fmt.Errorf("session %s: %w", sessionID, err)
		}
		slog.Warn("session unusable, creating new one", "session_id", sessionID, "error", err)
	}

	sessionID, err = createSession(ctx, client, cfg)
	if err != nil {
		return "", fmt.Errorf("create session: %w", err)
	}
	saved, err := saveSessionID(ctx, cfg.stateBucket, sessionID, gen)
	if err != nil {
		return "", fmt.Errorf("save session id: %w", err)
	}
	if !saved {
		// 並行リクエストが先にセッションを保存済み。履歴の分裂を避けそちらを使う
		storedID, _, lerr := loadSessionID(ctx, cfg.stateBucket)
		if lerr != nil {
			return "", fmt.Errorf("reload session id: %w", lerr)
		}
		slog.Warn("session save conflicted, using stored session", "orphaned", sessionID, "stored", storedID)
		sessionID = storedID
	} else {
		slog.Info("created new claude session", "session_id", sessionID)
	}

	reply, err := exchange(ctx, client, sessionID, question)
	if err != nil {
		return "", fmt.Errorf("session %s: %w", sessionID, err)
	}
	return reply, nil
}

func createSession(ctx context.Context, client anthropic.Client, cfg config) (string, error) {
	sess, err := client.Beta.Sessions.New(ctx, anthropic.BetaSessionNewParams{
		Agent:         anthropic.BetaSessionNewParamsAgentUnion{OfString: anthropic.String(cfg.agentID)},
		EnvironmentID: cfg.environmentID,
		Title:         anthropic.String("pebble-index01-slackhook"),
	})
	if err != nil {
		return "", err
	}
	return sess.ID, nil
}

func exchange(ctx context.Context, client anthropic.Client, sessionID, question string) (string, error) {
	// 初期イベントを取りこぼさないため、送信より先にストリームを開く
	stream := client.Beta.Sessions.Events.StreamEvents(ctx, sessionID, anthropic.BetaSessionEventStreamParams{})
	defer stream.Close()

	sent, err := client.Beta.Sessions.Events.Send(ctx, sessionID, anthropic.BetaSessionEventSendParams{
		Events: []anthropic.BetaManagedAgentsEventParamsUnion{{
			OfUserMessage: &anthropic.BetaManagedAgentsUserMessageEventParams{
				Type: anthropic.BetaManagedAgentsUserMessageEventParamsTypeUserMessage,
				Content: []anthropic.BetaManagedAgentsUserMessageEventParamsContentUnion{{
					OfText: &anthropic.BetaManagedAgentsTextBlockParam{
						Type: anthropic.BetaManagedAgentsTextBlockTypeText,
						Text: question,
					},
				}},
			},
		}},
	})
	if err != nil {
		return "", err
	}
	var userEventID string
	if len(sent.Data) > 0 {
		userEventID = sent.Data[0].ID
	}

	reply, err := collectReply(stream)
	if !errors.Is(err, errStreamInterrupted) {
		return reply, err
	}

	// 長いagentループ中のSSE切断は起こりうる。完了した応答を捨てないよう
	// セッションがidleになるのを待ってイベント履歴から回収する
	slog.Warn("stream interrupted, falling back to polling", "session_id", sessionID, "error", err)
	return collectByPolling(ctx, client, sessionID, userEventID)
}

func agentMessageText(ev anthropic.BetaManagedAgentsAgentMessageEvent) string {
	var sb strings.Builder
	for _, block := range ev.Content {
		if block.Type == "text" {
			sb.WriteString(block.Text)
		}
	}
	return sb.String()
}

func collectReply(stream *ssestream.Stream[anthropic.BetaManagedAgentsStreamSessionEventsUnion]) (string, error) {
	var parts []string
	for stream.Next() {
		switch ev := stream.Current().AsAny().(type) {
		case anthropic.BetaManagedAgentsAgentMessageEvent:
			if text := agentMessageText(ev); text != "" {
				parts = append(parts, text)
			}
		case anthropic.BetaManagedAgentsSessionErrorEvent:
			return "", fmt.Errorf("session error: %s", ev.Error.Message)
		case anthropic.BetaManagedAgentsSessionStatusIdleEvent:
			return strings.Join(parts, "\n\n"), nil
		case anthropic.BetaManagedAgentsSessionStatusTerminatedEvent:
			return "", errSessionTerminated
		}
	}
	if err := stream.Err(); err != nil {
		return "", fmt.Errorf("%w: %w", errStreamInterrupted, err)
	}
	return "", fmt.Errorf("%w: closed before idle", errStreamInterrupted)
}

func collectByPolling(ctx context.Context, client anthropic.Client, sessionID, userEventID string) (string, error) {
	if userEventID == "" {
		return "", errors.New("cannot poll: user event id unknown")
	}

	for {
		sess, err := client.Beta.Sessions.Get(ctx, sessionID, anthropic.BetaSessionGetParams{})
		if err != nil {
			return "", fmt.Errorf("poll session: %w", err)
		}
		if sess.Status == anthropic.BetaManagedAgentsSessionStatusIdle ||
			sess.Status == anthropic.BetaManagedAgentsSessionStatusTerminated {
			break
		}
		select {
		case <-ctx.Done():
			return "", ctx.Err()
		case <-time.After(pollInterval):
		}
	}

	var parts []string
	afterUserEvent := false
	iter := client.Beta.Sessions.Events.ListAutoPaging(ctx, sessionID, anthropic.BetaSessionEventListParams{})
	for iter.Next() {
		ev := iter.Current()
		if ev.ID == userEventID {
			afterUserEvent = true
			continue
		}
		if !afterUserEvent || ev.Type != "agent.message" {
			continue
		}
		if text := agentMessageText(ev.AsAgentMessage()); text != "" {
			parts = append(parts, text)
		}
	}
	if err := iter.Err(); err != nil {
		return "", fmt.Errorf("list events: %w", err)
	}
	if len(parts) == 0 {
		return "", errors.New("no agent reply found after polling")
	}
	return strings.Join(parts, "\n\n"), nil
}

func isSessionUnusable(err error) bool {
	if errors.Is(err, errSessionTerminated) {
		return true
	}
	var apierr *anthropic.Error
	if errors.As(err, &apierr) {
		// 400はリクエスト内容起因の可能性があり、セッション再作成(履歴リセット)の理由にしない
		switch apierr.StatusCode {
		case http.StatusNotFound, http.StatusConflict, http.StatusGone:
			return true
		}
	}
	return false
}
