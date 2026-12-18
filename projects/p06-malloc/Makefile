# p06-malloc。make → libft_malloc.so、make test → LD_PRELOAD でテスト、make validate → テスト自体の確認。
# 注意: 共有ライブラリにはサニタイザを付けない。ASan は自身が malloc を差し替えるので両立せず、
# UBSan も実行時ライブラリが malloc を呼ぶので、自作の malloc の初期化と絡む恐れがある。
include ../common.mk

NAME   := libft_malloc.so
SRCS   := $(wildcard src/*.c) ../p01-libft/src/mem.c
INC    := -Iinclude -I../p01-libft/include
SOFLAGS := -shared -fPIC -pthread -fvisibility=hidden

.PHONY: all test validate clean
all: $(NAME)

$(NAME): $(SRCS) include/ft_malloc.h src/alloc_int.h
	$(CC) $(CFLAGS) $(SOFLAGS) $(INC) -o $@ $(SRCS)

build/test_malloc: tests/test_malloc.c
	@mkdir -p build
	$(CC) $(CFLAGS) -pthread -o $@ $< -ldl

test: $(NAME) build/test_malloc
	tests/run_tests.sh $(NAME) build/test_malloc

# 1) スターターではテストが失敗する。2) glibc の malloc のまま（shim）で、汎用の検査が通る。
validate: build/test_malloc
	$(CC) $(CFLAGS) $(SOFLAGS) $(INC) -o build/v_starter.so tests/reference/starter/malloc.c
	@if tests/run_tests.sh build/v_starter.so build/test_malloc > build/v_starter.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi
	$(CC) $(CFLAGS) -shared -fPIC -o build/v_ref.so tests/reference/glibc_shim.c
	MALLOC_TEST_REFERENCE=1 tests/run_tests.sh build/v_ref.so build/test_malloc > build/v_ref.log 2>&1 && echo "validate: glibc の malloc で汎用の検査が通る: OK" || { cat build/v_ref.log; echo "validate: NG"; exit 1; }

clean:
	rm -rf build $(NAME)
