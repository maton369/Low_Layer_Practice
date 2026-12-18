# p16-ping。make → ft_ping、make test → 単体テストと、名前空間の中で ping と比べるテスト（root が要る: lab-priv）、
# make validate → スターターでテストが失敗することの確認。
include ../common.mk

INC  := -Iinclude
CORE := src/icmp.c src/stats.c

.PHONY: all test validate clean
all: ft_ping

ft_ping: $(CORE) src/ft_ping.c include/ping.h
	$(CC) $(CFLAGS) $(INC) -o $@ $(CORE) src/ft_ping.c

build/test_units: $(CORE) tests/test_units.c include/ping.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o $@ $(CORE) tests/test_units.c

build/ft_ping: $(CORE) src/ft_ping.c include/ping.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o $@ $(CORE) src/ft_ping.c

test: build/test_units build/ft_ping
	tests/run_tests.sh build/test_units build/ft_ping

validate:
	@mkdir -p build
	$(CC) $(CFLAGS) $(INC) -o build/v_test_units tests/reference/starter/icmp.c src/stats.c tests/test_units.c
	@if ./build/v_test_units > build/v.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; \
	 else echo "validate: スターターではテストが失敗する: OK（$$(grep -c FAIL build/v.log) 項目）"; fi

clean:
	rm -rf build ft_ping
