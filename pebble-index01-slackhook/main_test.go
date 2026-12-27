package slackhook

import (
	"bytes"
	"encoding/json"
	"io"
	"mime/multipart"
	"net/http"
	"net/http/httptest"
	"testing"
)

const testToken = "test-token"

type slackBlock struct {
	Type string `json:"type"`
	Text struct {
		Type string `json:"type"`
		Text string `json:"text"`
	} `json:"text"`
	Elements []struct {
		Type string `json:"type"`
		Text string `json:"text"`
	} `json:"elements"`
}

type slackPayload struct {
	Text        string       `json:"text"`
	Blocks      []slackBlock `json:"blocks"`
	Attachments []struct {
		Color    string       `json:"color"`
		Fallback string       `json:"fallback"`
		Blocks   []slackBlock `json:"blocks"`
	} `json:"attachments"`
}

func newMultipartRequest(t *testing.T, fields map[string]string) *http.Request {
	t.Helper()
	var buf bytes.Buffer
	mw := multipart.NewWriter(&buf)
	for k, v := range fields {
		if err := mw.WriteField(k, v); err != nil {
			t.Fatal(err)
		}
	}
	mw.Close()
	req := httptest.NewRequest(http.MethodPost, "/", &buf)
	req.Header.Set("Content-Type", mw.FormDataContentType())
	req.Header.Set(authHeader, testToken)
	return req
}

// setupSlack はSlack webhookのスタブを立てて環境変数を向ける。
// statusにhttp.StatusOK以外を渡すと投稿失敗を再現する
func setupSlack(t *testing.T, status int) *[]slackPayload {
	t.Helper()
	var received []slackPayload
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if status != http.StatusOK {
			http.Error(w, "boom", status)
			return
		}
		body, _ := io.ReadAll(r.Body)
		var payload slackPayload
		if err := json.Unmarshal(body, &payload); err != nil {
			t.Errorf("invalid slack payload: %v", err)
		}
		received = append(received, payload)
	}))
	t.Cleanup(srv.Close)
	t.Setenv("SLACK_WEBHOOK_URL", srv.URL)
	t.Setenv("AUTH_TOKEN", testToken)
	return &received
}

func TestPostsTranscription(t *testing.T) {
	received := setupSlack(t, http.StatusOK)
	req := newMultipartRequest(t, map[string]string{
		"transcription": "牛乳を買う",
		"recordedAt":    "1785398400000",
		"client":        "ring",
	})
	rec := httptest.NewRecorder()
	handler(rec, req)

	if rec.Code != http.StatusOK {
		t.Fatalf("status = %d, want 200", rec.Code)
	}
	if len(*received) != 1 {
		t.Fatalf("slack received %d messages, want 1", len(*received))
	}
	got := (*received)[0]
	if got.Text != "牛乳を買う" {
		t.Errorf("text = %q, want %q", got.Text, "牛乳を買う")
	}
	if len(got.Attachments) != 0 {
		t.Errorf("attachments = %d, want 0", len(got.Attachments))
	}
	if len(got.Blocks) != 2 {
		t.Fatalf("blocks = %d, want 2", len(got.Blocks))
	}
	if got.Blocks[0].Type != "context" || got.Blocks[0].Elements[0].Text != labelNote {
		t.Errorf("context block = %+v, want label %q", got.Blocks[0], labelNote)
	}
	if got.Blocks[1].Type != "section" || got.Blocks[1].Text.Text != "牛乳を買う" {
		t.Errorf("section block = %+v, want text %q", got.Blocks[1], "牛乳を買う")
	}
}

func TestDoubleClickPostsUserAttachment(t *testing.T) {
	received := setupSlack(t, http.StatusOK)
	req := newMultipartRequest(t, map[string]string{"transcription": "今日の天気"})
	req.Header.Set(triggerHeader, triggerDoubleClickHold)
	rec := httptest.NewRecorder()
	handler(rec, req)

	if rec.Code != http.StatusOK {
		t.Fatalf("status = %d, want 200", rec.Code)
	}
	if len(*received) != 1 {
		t.Fatalf("slack received %d messages, want 1", len(*received))
	}
	got := (*received)[0]
	if len(got.Attachments) != 1 {
		t.Fatalf("attachments = %d, want 1", len(got.Attachments))
	}
	att := got.Attachments[0]
	if att.Color != colorUser {
		t.Errorf("color = %q, want %q", att.Color, colorUser)
	}
	if len(att.Blocks) != 2 {
		t.Fatalf("blocks = %d, want 2", len(att.Blocks))
	}
	if att.Blocks[0].Type != "context" || att.Blocks[0].Elements[0].Text != labelUser {
		t.Errorf("context block = %+v, want label %q", att.Blocks[0], labelUser)
	}
	if att.Blocks[1].Type != "section" || att.Blocks[1].Text.Text != "今日の天気" {
		t.Errorf("section block = %+v, want text %q", att.Blocks[1], "今日の天気")
	}
}

func TestSkipsAudioOnlyPayload(t *testing.T) {
	received := setupSlack(t, http.StatusOK)
	req := newMultipartRequest(t, map[string]string{"recordedAt": "1785398400000"})
	rec := httptest.NewRecorder()
	handler(rec, req)

	if rec.Code != http.StatusOK {
		t.Fatalf("status = %d, want 200", rec.Code)
	}
	if len(*received) != 0 {
		t.Errorf("slack received %d messages, want 0", len(*received))
	}
}

func TestRejectsBadAuth(t *testing.T) {
	received := setupSlack(t, http.StatusOK)
	req := newMultipartRequest(t, map[string]string{"transcription": "x"})
	req.Header.Set(authHeader, "wrong")
	rec := httptest.NewRecorder()
	handler(rec, req)

	if rec.Code != http.StatusForbidden {
		t.Fatalf("status = %d, want 403", rec.Code)
	}
	if len(*received) != 0 {
		t.Errorf("slack received %d messages, want 0", len(*received))
	}
}

func TestRejectsNonPost(t *testing.T) {
	setupSlack(t, http.StatusOK)
	req := httptest.NewRequest(http.MethodGet, "/", nil)
	rec := httptest.NewRecorder()
	handler(rec, req)

	if rec.Code != http.StatusMethodNotAllowed {
		t.Fatalf("status = %d, want 405", rec.Code)
	}
}

func TestSlackFailureReturns502(t *testing.T) {
	setupSlack(t, http.StatusInternalServerError)
	req := newMultipartRequest(t, map[string]string{"transcription": "x"})
	rec := httptest.NewRecorder()
	handler(rec, req)

	if rec.Code != http.StatusBadGateway {
		t.Fatalf("status = %d, want 502", rec.Code)
	}
}

func TestMissingEnvReturns500(t *testing.T) {
	t.Setenv("SLACK_WEBHOOK_URL", "")
	t.Setenv("AUTH_TOKEN", "")
	req := newMultipartRequest(t, map[string]string{"transcription": "x"})
	rec := httptest.NewRecorder()
	handler(rec, req)

	if rec.Code != http.StatusInternalServerError {
		t.Fatalf("status = %d, want 500", rec.Code)
	}
}

func TestClaudeEnabled(t *testing.T) {
	cfg := config{anthropicKey: "k", agentID: "a", environmentID: "e", stateBucket: "b"}
	if !cfg.claudeEnabled() {
		t.Error("claudeEnabled() = false, want true")
	}
	for _, mutate := range []func(*config){
		func(c *config) { c.anthropicKey = "" },
		func(c *config) { c.agentID = "" },
		func(c *config) { c.environmentID = "" },
		func(c *config) { c.stateBucket = "" },
	} {
		c := cfg
		mutate(&c)
		if c.claudeEnabled() {
			t.Errorf("claudeEnabled() = true with missing field: %+v", c)
		}
	}
}
