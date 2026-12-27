// Managed AgentsのEnvironmentとAgentを作成し、.envに設定するIDを表示する。
// 一度だけ実行する想定。Environment名が重複すると409になるため再実行時は既存IDを使う。
package main

import (
	"context"
	"fmt"
	"log"
	"os"

	"github.com/anthropics/anthropic-sdk-go"
)

const (
	environmentName = "pebble-index01-slackhook"
	agentName       = "pebble-index01-assistant"
	model           = "claude-sonnet-5"
	systemPrompt    = `あなたはスマートリングの音声メモ経由で届く質問に答えるアシスタント。
回答はSlackチャンネルに投稿される。日本語で簡潔に答える。
最新情報が必要な質問にはweb_searchで確認してから答える。
出力はSlackのmrkdwn形式(見出しや太字の多用は避け、短い段落と箇条書き中心)で書く。`
)

func main() {
	if os.Getenv("ANTHROPIC_API_KEY") == "" {
		log.Fatal("ANTHROPIC_API_KEY is required")
	}
	ctx := context.Background()
	client := anthropic.NewClient()

	env, err := client.Beta.Environments.New(ctx, anthropic.BetaEnvironmentNewParams{
		Name: environmentName,
		Config: anthropic.BetaEnvironmentNewParamsConfigUnion{
			OfCloud: &anthropic.BetaCloudConfigParams{
				Networking: anthropic.BetaCloudConfigParamsNetworkingUnion{
					OfUnrestricted: &anthropic.BetaUnrestrictedNetworkParam{},
				},
			},
		},
	})
	if err != nil {
		log.Fatalf("create environment: %v", err)
	}

	agent, err := client.Beta.Agents.New(ctx, anthropic.BetaAgentNewParams{
		Name:   agentName,
		Model:  anthropic.BetaManagedAgentsModelConfigParams{ID: model},
		System: anthropic.String(systemPrompt),
		Tools: []anthropic.BetaAgentNewParamsToolUnion{{
			OfAgentToolset20260401: &anthropic.BetaManagedAgentsAgentToolset20260401Params{
				Type: anthropic.BetaManagedAgentsAgentToolset20260401ParamsTypeAgentToolset20260401,
			},
		}},
	})
	if err != nil {
		log.Fatalf("create agent: %v", err)
	}

	fmt.Println("以下を.envに設定してください:")
	fmt.Printf("ENVIRONMENT_ID=%s\n", env.ID)
	fmt.Printf("AGENT_ID=%s\n", agent.ID)
}
