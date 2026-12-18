# p11-container。make → ctr、make test → go vet・go test -race・コンテナのテスト（lab-priv の root で）。
#   docker compose --profile priv run --rm --user root lab-priv bash -c 'cd projects/p11-container && make test'
.PHONY: all test clean
all: ctr build/probe

ctr: $(wildcard *.go) go.mod
	go build -o $@ .

# probe はコンテナの rootfs に入れるので、共有ライブラリに頼らない静的リンクにする（CGO を使わない Go は静的になる）。
build/probe: tests/probe/main.go
	@mkdir -p build
	CGO_ENABLED=0 go build -o $@ ./tests/probe

test: ctr build/probe
	go vet ./...
	go test -race .
	tests/run_tests.sh ./ctr build/probe

clean:
	rm -rf build ctr
