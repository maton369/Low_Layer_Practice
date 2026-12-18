# p10-philosophers。make → philo、make test → ログのチェッカーと TSan、make validate → テスト自体の確認。
include ../common.mk

SRC := $(wildcard src/*.c)

.PHONY: all test validate clean
all: philo

philo: $(SRC) src/philo.h
	$(CC) $(CFLAGS) -pthread -Isrc -o $@ $(SRC)

build/philo: $(SRC) src/philo.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -pthread -Isrc -o $@ $(SRC)

# TSan（ThreadSanitizer）は ASan と一緒には使えないので、別にビルドする。
build/philo_tsan: $(SRC) src/philo.h
	@mkdir -p build
	$(CC) $(CFLAGS) -fsanitize=thread -pthread -Isrc -o $@ $(SRC)

test: build/philo build/philo_tsan
	tests/run_tests.sh build/philo build/philo_tsan

validate:
	@mkdir -p build
	$(CC) $(CFLAGS) -o build/v_philo tests/reference/starter/main.c
	@if tests/run_tests.sh build/v_philo > build/v.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	rm -rf build philo
