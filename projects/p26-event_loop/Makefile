# p26-event_loop。make → echo_server、make test → ループの単体テストとエコーサーバーのテスト、make validate → テスト自体の確認。
include ../common.mk

INC := -Iinclude

.PHONY: all test validate clean
all: echo_server

echo_server: src/event_loop.c src/echo_server.c include/event_loop.h
	$(CC) $(CFLAGS) $(INC) -o $@ src/event_loop.c src/echo_server.c

build/test_loop: src/event_loop.c tests/test_loop.c include/event_loop.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o $@ src/event_loop.c tests/test_loop.c

build/echo_server: src/event_loop.c src/echo_server.c include/event_loop.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o $@ src/event_loop.c src/echo_server.c

test: build/test_loop build/echo_server
	tests/run_tests.sh build/test_loop build/echo_server

validate: build/echo_server
	$(CC) $(CFLAGS) $(INC) -o build/v_test_loop tests/reference/starter/event_loop.c tests/test_loop.c
	@if timeout 30 ./build/v_test_loop > build/v.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	rm -rf build echo_server
