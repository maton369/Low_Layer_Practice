# 観測のプログラムの確かめ（../../Makefile から呼ばれる）
.PHONY: check
check:
	test -z "$$(gofmt -l .)"
	go vet .
	go build -o /dev/null .
