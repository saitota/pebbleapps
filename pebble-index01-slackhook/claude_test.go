package slackhook

import (
	"context"
	"errors"
	"fmt"
	"io"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"

	"github.com/anthropics/anthropic-sdk-go"
	"github.com/anthropics/anthropic-sdk-go/option"
)

func newSSEHandler(events ...[2]string) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "text/event-stream")
		f := w.(http.Flusher)
		for _, ev := range events {
			fmt.Fprintf(w, "event: %s\ndata: %s\n\n", ev[0], ev[1])
			f.Flush()
		}
	}
}

func newAnthropicClient(t *testing.T, mux *http.ServeMux) anthropic.Client {
	t.Helper()
	srv := httptest.NewServer(mux)
	t.Cleanup(srv.Close)
	return anthropic.NewClient(option.WithAPIKey("test-key"), option.WithBaseURL(srv.URL))
}

func TestExchangeCollectsAgentMessages(t *testing.T) {
	mux := http.NewServeMux()
	mux.Handle("GET /v1/sessions/sess_1/events/stream", newSSEHandler(
		[2]string{"agent.message", `{"type":"agent.message","id":"sevt_1","processed_at":"2026-01-01T00:00:00Z","content":[{"type":"text","text":"調べた結果、"}]}`},
		[2]string{"agent.message", `{"type":"agent.message","id":"sevt_2","processed_at":"2026-01-01T00:00:01Z","content":[{"type":"text","text":"答えは42。"}]}`},
		[2]string{"session.status_idle", `{"type":"session.status_idle","id":"sevt_3","processed_at":"2026-01-01T00:00:02Z","stop_reason":{"type":"end_turn"}}`},
	))
	var sentBody []byte
	mux.HandleFunc("POST /v1/sessions/sess_1/events", func(w http.ResponseWriter, r *http.Request) {
		sentBody, _ = io.ReadAll(r.Body)
		w.Header().Set("Content-Type", "application/json")
		fmt.Fprint(w, `{"events":[]}`)
	})
	client := newAnthropicClient(t, mux)

	reply, err := exchange(context.Background(), client, "sess_1", "テスト質問")
	if err != nil {
		t.Fatalf("exchange: %v", err)
	}
	want := "調べた結果、\n\n答えは42。"
	if reply != want {
		t.Errorf("reply = %q, want %q", reply, want)
	}
	body := string(sentBody)
	if !strings.Contains(body, "user.message") || !strings.Contains(body, "テスト質問") {
		t.Errorf("sent body = %s, want user.message with question", body)
	}
}

func TestExchangeTerminatedSession(t *testing.T) {
	mux := http.NewServeMux()
	mux.Handle("GET /v1/sessions/sess_1/events/stream", newSSEHandler(
		[2]string{"session.status_terminated", `{"type":"session.status_terminated","id":"sevt_1","processed_at":"2026-01-01T00:00:00Z"}`},
	))
	mux.HandleFunc("POST /v1/sessions/sess_1/events", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "application/json")
		fmt.Fprint(w, `{"events":[]}`)
	})
	client := newAnthropicClient(t, mux)

	_, err := exchange(context.Background(), client, "sess_1", "q")
	if !errors.Is(err, errSessionTerminated) {
		t.Fatalf("err = %v, want errSessionTerminated", err)
	}
	if !isSessionUnusable(err) {
		t.Error("isSessionUnusable = false, want true")
	}
}

func TestExchangeSendFailureIsUnusable(t *testing.T) {
	mux := http.NewServeMux()
	mux.Handle("GET /v1/sessions/sess_gone/events/stream", newSSEHandler())
	mux.HandleFunc("POST /v1/sessions/sess_gone/events", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "application/json")
		http.Error(w, `{"type":"error","error":{"type":"not_found_error","message":"session not found"}}`, http.StatusNotFound)
	})
	client := newAnthropicClient(t, mux)

	_, err := exchange(context.Background(), client, "sess_gone", "q")
	if err == nil {
		t.Fatal("err = nil, want error")
	}
	if !isSessionUnusable(err) {
		t.Errorf("isSessionUnusable(%v) = false, want true", err)
	}
}

func TestExchangeFallsBackToPolling(t *testing.T) {
	mux := http.NewServeMux()
	// ストリームはイベントを流さず即切断 → ポーリングにフォールバックさせる
	mux.Handle("GET /v1/sessions/sess_1/events/stream", newSSEHandler())
	mux.HandleFunc("POST /v1/sessions/sess_1/events", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "application/json")
		fmt.Fprint(w, `{"data":[{"type":"user.message","id":"sevt_user","processed_at":null,"content":[{"type":"text","text":"q"}]}]}`)
	})
	mux.HandleFunc("GET /v1/sessions/sess_1", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "application/json")
		fmt.Fprint(w, `{"type":"session","id":"sess_1","status":"idle"}`)
	})
	mux.HandleFunc("GET /v1/sessions/sess_1/events", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "application/json")
		fmt.Fprint(w, `{"data":[
			{"type":"agent.message","id":"sevt_old","processed_at":"2026-01-01T00:00:00Z","content":[{"type":"text","text":"過去の応答"}]},
			{"type":"user.message","id":"sevt_user","processed_at":"2026-01-01T00:01:00Z","content":[{"type":"text","text":"q"}]},
			{"type":"agent.message","id":"sevt_new","processed_at":"2026-01-01T00:02:00Z","content":[{"type":"text","text":"復元された応答"}]},
			{"type":"session.status_idle","id":"sevt_idle","processed_at":"2026-01-01T00:02:01Z","stop_reason":{"type":"end_turn"}}
		],"next_page":null}`)
	})
	client := newAnthropicClient(t, mux)

	reply, err := exchange(context.Background(), client, "sess_1", "q")
	if err != nil {
		t.Fatalf("exchange: %v", err)
	}
	if reply != "復元された応答" {
		t.Errorf("reply = %q, want polled reply without past messages", reply)
	}
}

func TestExchangeSessionError(t *testing.T) {
	mux := http.NewServeMux()
	mux.Handle("GET /v1/sessions/sess_1/events/stream", newSSEHandler(
		[2]string{"session.error", `{"type":"session.error","id":"sevt_1","processed_at":"2026-01-01T00:00:00Z","error":{"type":"unknown","message":"boom","retry_status":"not_retryable"}}`},
	))
	mux.HandleFunc("POST /v1/sessions/sess_1/events", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "application/json")
		fmt.Fprint(w, `{"events":[]}`)
	})
	client := newAnthropicClient(t, mux)

	_, err := exchange(context.Background(), client, "sess_1", "q")
	if err == nil || !strings.Contains(err.Error(), "boom") {
		t.Fatalf("err = %v, want session error containing boom", err)
	}
}
