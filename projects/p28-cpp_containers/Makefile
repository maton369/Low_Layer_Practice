# p28-cpp_containers。make test → ASan・UBSan 付きのテスト、make validate → テスト自体の確認。
include ../common.mk

CXX ?= c++
CXXFLAGS := -std=c++20 $(WARN) -g -O1

.PHONY: test validate clean
test: build/test_containers
	./build/test_containers

build/test_containers: tests/test_containers.cpp include/vec.hpp include/unique.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(SAN) -Iinclude -o $@ tests/test_containers.cpp

# スターターの vec.hpp を先に見つけさせる（-I の順番）
validate:
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Itests/reference/starter -Iinclude -o build/v_test tests/test_containers.cpp
	@if ./build/v_test > build/v.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	rm -rf build
