# p12-webserv。make → webserv、make test → 単体テストとサーバーのテスト、make validate → テスト自体の確認。
# イベントループは p26 の src/event_loop.c を、そのまま C でコンパイルしてつなぐ。
include ../common.mk

CXX      ?= c++
CXXFLAGS := -std=c++20 $(WARN) -g -O1
LOOP     := ../p26-event_loop
INC      := -Iinclude -I$(LOOP)/include
CORE     := src/http_parser.cpp src/config.cpp src/handler.cpp
SRCS     := $(CORE) src/server.cpp src/main.cpp
HDRS     := $(wildcard include/*.hpp) $(LOOP)/include/event_loop.h

.PHONY: all test validate clean
all: webserv

webserv: $(SRCS) $(HDRS) $(LOOP)/src/event_loop.c
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(LOOP)/include -c -o build/event_loop.o $(LOOP)/src/event_loop.c
	$(CXX) $(CXXFLAGS) $(INC) -o $@ $(SRCS) build/event_loop.o

build/san/webserv: $(SRCS) $(HDRS) $(LOOP)/src/event_loop.c
	@mkdir -p build/san
	$(CC) $(CFLAGS) $(SAN) -I$(LOOP)/include -c -o build/san/event_loop.o $(LOOP)/src/event_loop.c
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ $(SRCS) build/san/event_loop.o

build/test_units: $(CORE) tests/test_units.cpp $(HDRS)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ $(CORE) tests/test_units.cpp

test: build/test_units build/san/webserv
	tests/run_tests.sh build/test_units build/san/webserv

# スターター（解析器が何もしない）では、単体テストが失敗することを確かめる
validate:
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(INC) -o build/v_test_units tests/reference/starter/http_parser.cpp src/config.cpp src/handler.cpp tests/test_units.cpp
	@if timeout 30 ./build/v_test_units > build/v.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	rm -rf build webserv
