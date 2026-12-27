# pebble-index01-slackhook

A Cloud Run function that takes voice note webhooks from the Pebble Index 01 smart ring and posts the transcription to a Slack channel. What you say with a double-click and hold is also sent to Claude as a question, and the answer is posted to the same channel.

Everything you say to the ring reaches Slack as a log, without an LLM deciding where it should go.

## How it works

```
Pebble Index 01 (speech)
  → Webhook from the Pebble app (multipart/form-data)
  → Cloud Run functions gen2 (this function: checks and converts)
  ├ Single-click and hold → Slack Incoming Webhook → your channel
  └ Double-click and hold → posted to Slack as a question → responds 200
                          → sent to Claude Managed Agents in the background
                          → answer posted to Slack
```

- The Pebble app sends `transcription`, `recordedAt` (Unix milliseconds) and `client` as multipart. The `X-Index-Trigger` header says which gesture was used (`single-click-hold` or `double-click-hold`).
- For authentication, the Pebble app sends `X-Auth` as a custom header, and the function compares it with a token from Secret Manager.
- Payloads without a `transcription` (audio only) get a 200 and are ignored. Forwarding audio is not supported.

### Claude

- The agent runs `claude-sonnet-5` with the `agent_toolset_20260401` toolset (web_search, web_fetch, bash and file operations).
- The system prompt in `cmd/setup/main.go` asks for answers in Japanese. Change it before running `task claude:setup` if you want another language.
- Anthropic's Managed Agents session keeps the conversation history. The session ID is stored in a single GCS object, `claude-session-id`, and later requests continue the same session.
- Claude is used only when `ANTHROPIC_API_KEY`, `AGENT_ID`, `ENVIRONMENT_ID` and `SESSION_STATE_BUCKET` are all set. Otherwise a double-click is only posted to Slack.

### Telling messages apart in Slack

| Type | Appearance |
|---|---|
| Single-click and hold | Context label `note` and the text (blocks, no color) |
| Double-click and hold (question) | Context label `user`, attachment color `#1d9bd1` |
| Claude's answer | Context label `agent`, attachment color `#2eb67d` |
| Claude failed | Context label `agent`, attachment color `#e01e5a` |

Long answers are split at about 2,900 characters and posted one second apart, labeled like `agent (1/3)`.

## Setup

1. Create a project in the Google Cloud console and link a billing account.
2. Create a Slack app, turn on Incoming Webhooks, and issue a webhook URL for your channel.
3. Create `.env`.

   ```sh
   cp .env.example .env
   # Set GCP_PROJECT_ID, SLACK_WEBHOOK_URL, AUTH_TOKEN (a long random string),
   # ANTHROPIC_API_KEY and SESSION_STATE_BUCKET (a globally unique bucket name)
   ```

4. Create the Claude agent and environment.

   ```sh
   set -a && source .env && set +a
   task claude:setup
   # Put the AGENT_ID and ENVIRONMENT_ID it prints into .env
   ```

5. Set up Google Cloud and deploy.

   ```sh
   task setup:production
   task deploy
   ```

6. Set up the webhook in the Pebble app.
   - URL: the value `task url` prints
   - Header: `X-Auth: <AUTH_TOKEN from .env>`
   - Payload: Transcription only
   - Trigger: Both

## Tasks

| Task | What it does |
|---|---|
| `task test` | Lint and unit tests |
| `task dev` | Starts a local server (:8080) |
| `task test:local` | Sends a Pebble-style multipart request to the local server |
| `task test:local:double` | The same as a double-click (forwarded to Claude) |
| `task claude:setup` | Creates the Managed Agents agent and environment and prints their IDs |
| `task gcs:setup` | Creates the bucket for the session ID and grants access (idempotent) |
| `task setup:production` | Switches gcloud's project, enables APIs, creates secrets and the bucket, and grants access (idempotent) |
| `task deploy` | Tests, deploys, waits, sets the CPU mode and prints the URL |
| `task test:remote` | Sends a test to production (this really posts to Slack) |
| `task secret:update` | Updates the secrets with the values in `.env` |
| `task logs` | Shows the function's logs |

## Notes

- Slack Incoming Webhooks allow one message per second, which is plenty for voice notes.
- Slack's free plan keeps 90 days of history. Archive messages elsewhere if you need them longer.
- The webhook fires after the Pebble app finishes transcribing, so the app still creates its own note as usual.
- If the stored session has ended, a new one is created and the conversation history starts over.
- The Pebble app times out after 2 minutes and doesn't retry on its own; failed notes are resent with the next recording. So the function responds 200 right away and waits for Claude in the background.
- That background work needs CPU after the response is returned, so `task deploy` sets `--no-cpu-throttling` on the Cloud Run service.
