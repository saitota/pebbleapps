package slackhook

import (
	"context"
	"errors"
	"io"
	"net/http"
	"strings"
	"sync"

	"cloud.google.com/go/storage"
	"google.golang.org/api/googleapi"
)

const sessionObject = "claude-session-id"

// 認証情報の取得とTLS接続をインスタンス存続中は使い回す(clientは並行利用可)
var storageClient = sync.OnceValues(func() (*storage.Client, error) {
	return storage.NewClient(context.Background())
})

// loadSessionID はsession_idと、CAS書き込みに使うobject generationを返す。
// オブジェクト未作成ならgeneration 0
func loadSessionID(ctx context.Context, bucket string) (string, int64, error) {
	client, err := storageClient()
	if err != nil {
		return "", 0, err
	}

	r, err := client.Bucket(bucket).Object(sessionObject).NewReader(ctx)
	if errors.Is(err, storage.ErrObjectNotExist) {
		return "", 0, nil
	}
	if err != nil {
		return "", 0, err
	}
	defer r.Close()

	b, err := io.ReadAll(r)
	if err != nil {
		return "", 0, err
	}
	return strings.TrimSpace(string(b)), r.Attrs.Generation, nil
}

// saveSessionID は読み取り時のgenerationを条件に書き込む。
// 並行リクエストが先に保存していた場合はfalseを返す(last-write-winsで履歴が分裂するのを防ぐ)
func saveSessionID(ctx context.Context, bucket, sessionID string, gen int64) (bool, error) {
	client, err := storageClient()
	if err != nil {
		return false, err
	}

	obj := client.Bucket(bucket).Object(sessionObject)
	if gen == 0 {
		obj = obj.If(storage.Conditions{DoesNotExist: true})
	} else {
		obj = obj.If(storage.Conditions{GenerationMatch: gen})
	}

	w := obj.NewWriter(ctx)
	if _, err := io.WriteString(w, sessionID); err != nil {
		w.Close()
		return false, err
	}
	if err := w.Close(); err != nil {
		var gerr *googleapi.Error
		if errors.As(err, &gerr) && gerr.Code == http.StatusPreconditionFailed {
			return false, nil
		}
		return false, err
	}
	return true, nil
}
