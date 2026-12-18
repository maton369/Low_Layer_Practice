# p27-go_workers。make test → go vet・go test -race、make validate → テスト自体の確認。
.PHONY: test validate clean
test:
	go vet ./...
	go test -race -count=1 -timeout 120s .

# スターターを一時的なモジュールに写して、テストが失敗することを確かめる
validate:
	@rm -rf build/v && mkdir -p build/v && cp go.mod workers_test.go build/v/ && cp tests/reference/starter/workers.go build/v/
	@if (cd build/v && go test -count=1 -timeout 60s . > ../v.log 2>&1); then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	rm -rf build
