# p08-minitalk。make → server・client、make test → 送受信のテスト、make validate → テスト自体の確認。
include ../common.mk

LIBFT  := ../p01-libft
PRINTF := ../p02-ft_printf
INC    := -I$(LIBFT)/include -I$(PRINTF)/include -Isrc
DEPSRC := $(wildcard $(LIBFT)/src/*.c) $(wildcard $(PRINTF)/src/*.c)
# server.c と client.c 以外の src/*.c は、両方で使う共通の部分としてリンクする。
COMMON_SRC := $(filter-out src/server.c src/client.c,$(wildcard src/*.c))

.PHONY: all test validate clean
all: server client

server: src/server.c $(COMMON_SRC)
	$(CC) $(CFLAGS) $(INC) -o $@ $^ $(DEPSRC)
client: src/client.c $(COMMON_SRC)
	$(CC) $(CFLAGS) $(INC) -o $@ $^ $(DEPSRC)

test:
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o build/server src/server.c $(COMMON_SRC) $(DEPSRC)
	$(CC) $(CFLAGS) $(SAN) $(INC) -o build/client src/client.c $(COMMON_SRC) $(DEPSRC)
	tests/run_tests.sh build/server build/client

# 参照の実装（解答）は用意しない。スターターで失敗することだけを確かめる。
validate:
	@mkdir -p build
	$(CC) $(CFLAGS) -o build/v_server tests/reference/starter/server.c
	$(CC) $(CFLAGS) -o build/v_client tests/reference/starter/client.c
	@if tests/run_tests.sh build/v_server build/v_client > build/v.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	rm -rf build server client
