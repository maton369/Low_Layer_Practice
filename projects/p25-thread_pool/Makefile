# p25-thread_pool。make test → ASan・UBSan と TSan の 2 回、make helgrind → Helgrind（任意）、make validate → テスト自体の確認。
include ../common.mk

SRC := src/thread_pool.c
INC := -Iinclude

.PHONY: all test helgrind validate clean
all: build/test_pool

build/test_pool: $(SRC) tests/test_pool.c include/thread_pool.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -pthread $(INC) -o $@ $(SRC) tests/test_pool.c

# TSan（ThreadSanitizer）: 守られていない共有の読み書きを、実行しながら見つける。ASan と一緒には使えない。
# gcc 15 の TSan ではなく clang の TSan を使う。この環境（BTI に対応した aarch64 の CPU と glibc 2.43）では、gcc の TSan が
# pthread_cond_wait を横取りして glibc の __sigsetjmp に飛ぶところで、__sigsetjmp の先頭の "bti c" で SIGILL になる
# 【観測（docs/pool_basics.md 5 節。sigsetjmp を呼ぶだけのプログラムでも同じ）】。clang の TSan では起きなかった。
build/test_pool_tsan: $(SRC) tests/test_pool.c include/thread_pool.h
	@mkdir -p build
	clang $(CFLAGS) -fsanitize=thread -pthread $(INC) -o $@ $(SRC) tests/test_pool.c

test: build/test_pool build/test_pool_tsan
	@echo "--- ASan・UBSan"
	./build/test_pool
	@echo "--- TSan（clang）"
	./build/test_pool_tsan

# Helgrind（Valgrind の道具）: ロックの使い方の誤りとデータ競合を、別の方法（命令を 1 つずつ見張る）で見つける。遅いので任意。
helgrind:
	@mkdir -p build
	$(CC) $(CFLAGS) -pthread $(INC) -o build/test_pool_plain $(SRC) tests/test_pool.c
	valgrind --tool=helgrind --error-exitcode=9 -q ./build/test_pool_plain

validate:
	@mkdir -p build
	$(CC) $(CFLAGS) -pthread $(INC) -o build/v_test tests/reference/starter/thread_pool.c tests/test_pool.c
	@if ./build/v_test > build/v.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	rm -rf build
