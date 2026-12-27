package slackhook

import (
	"strings"
	"testing"
)

func TestSplitForSlack(t *testing.T) {
	tests := []struct {
		name  string
		input string
		limit int
		want  []string
	}{
		{"short", "abc", 5, []string{"abc"}},
		{"exact", "abcde", 5, []string{"abcde"}},
		{"split", "abcdef", 5, []string{"abcde", "f"}},
		{"multibyte", strings.Repeat("あ", 7), 3, []string{"あああ", "あああ", "あ"}},
	}
	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			got := splitForSlack(tt.input, tt.limit)
			if len(got) != len(tt.want) {
				t.Fatalf("chunks = %d, want %d", len(got), len(tt.want))
			}
			for i := range got {
				if got[i] != tt.want[i] {
					t.Errorf("chunk[%d] = %q, want %q", i, got[i], tt.want[i])
				}
			}
		})
	}
}

func TestSplitForSlackPreservesContent(t *testing.T) {
	input := strings.Repeat("日本語テキスト", 1000)
	chunks := splitForSlack(input, slackChunkLimit)
	if strings.Join(chunks, "") != input {
		t.Error("joined chunks != input")
	}
	for i, c := range chunks {
		if n := len([]rune(c)); n > slackChunkLimit {
			t.Errorf("chunk[%d] runes = %d, exceeds limit %d", i, n, slackChunkLimit)
		}
	}
}

func TestAttachmentPayload(t *testing.T) {
	p := attachmentPayload(colorAgent, labelAgent, "本文")
	atts, ok := p["attachments"].([]map[string]any)
	if !ok || len(atts) != 1 {
		t.Fatalf("attachments = %v", p["attachments"])
	}
	if atts[0]["color"] != colorAgent {
		t.Errorf("color = %v, want %v", atts[0]["color"], colorAgent)
	}
	if atts[0]["fallback"] != labelAgent+": 本文" {
		t.Errorf("fallback = %v", atts[0]["fallback"])
	}
	blocks := atts[0]["blocks"].([]map[string]any)
	if len(blocks) != 2 || blocks[0]["type"] != "context" || blocks[1]["type"] != "section" {
		t.Errorf("blocks = %v", blocks)
	}
}

func TestNotePayload(t *testing.T) {
	p := notePayload("メモ本文")
	if p["text"] != "メモ本文" {
		t.Errorf("text = %v, want fallback text", p["text"])
	}
	blocks, ok := p["blocks"].([]map[string]any)
	if !ok || len(blocks) != 2 {
		t.Fatalf("blocks = %v", p["blocks"])
	}
	if blocks[0]["type"] != "context" {
		t.Errorf("blocks[0] = %v, want context", blocks[0])
	}
	if _, hasAtt := p["attachments"]; hasAtt {
		t.Error("note payload should not have attachments")
	}
}
