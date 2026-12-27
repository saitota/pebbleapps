package slackhook

import (
	"bytes"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"time"
)

const (
	colorUser  = "#1d9bd1"
	colorAgent = "#2eb67d"
	colorError = "#e01e5a"

	labelNote  = "note"
	labelUser  = "user"
	labelAgent = "agent"

	// Block Kitのsectionブロックは3000字上限
	slackChunkLimit = 2900
	// Incoming Webhookのレート制限は1msg/秒
	slackPostInterval = time.Second
)

func labeledBlocks(label, text string) []map[string]any {
	return []map[string]any{
		{
			"type":     "context",
			"elements": []map[string]any{{"type": "mrkdwn", "text": label}},
		},
		{
			"type": "section",
			"text": map[string]any{"type": "mrkdwn", "text": text},
		},
	}
}

// notePayload はシングルクリックのメモ。色なしでラベルだけ付ける
func notePayload(text string) map[string]any {
	return map[string]any{
		// blocksがあるときtextは通知プレビュー用フォールバックになる
		"text":   text,
		"blocks": labeledBlocks(labelNote, text),
	}
}

func attachmentPayload(color, label, text string) map[string]any {
	return map[string]any{
		"attachments": []map[string]any{{
			"color":    color,
			"fallback": label + ": " + text,
			"blocks":   labeledBlocks(label, text),
		}},
	}
}

func splitForSlack(s string, limit int) []string {
	chunks := []string{s}
	if runes := []rune(s); len(runes) > limit {
		chunks = nil
		for len(runes) > 0 {
			n := min(limit, len(runes))
			chunks = append(chunks, string(runes[:n]))
			runes = runes[n:]
		}
	}
	return chunks
}

func postClaudeReply(url, reply string) error {
	chunks := splitForSlack(reply, slackChunkLimit)
	for i, chunk := range chunks {
		label := labelAgent
		if len(chunks) > 1 {
			label = fmt.Sprintf("%s (%d/%d)", labelAgent, i+1, len(chunks))
		}
		if i > 0 {
			time.Sleep(slackPostInterval)
		}
		if err := postToSlack(url, attachmentPayload(colorAgent, label, chunk)); err != nil {
			return err
		}
	}
	return nil
}

func postToSlack(url string, payload any) error {
	body, err := json.Marshal(payload)
	if err != nil {
		return err
	}
	resp, err := http.Post(url, "application/json", bytes.NewReader(body))
	if err != nil {
		return err
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusOK {
		msg, _ := io.ReadAll(io.LimitReader(resp.Body, 256))
		return fmt.Errorf("slack returned %d: %s", resp.StatusCode, msg)
	}
	return nil
}
