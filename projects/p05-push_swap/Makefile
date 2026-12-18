# p05-push_swap。make → push_swap、make test → checker で検証、make validate → テスト自体の確認。
include ../common.mk

NAME   := push_swap
SRCS   := $(wildcard src/*.c)
LIBFT  := ../p01-libft
PRINTF := ../p02-ft_printf
INC    := -I$(LIBFT)/include -I$(PRINTF)/include
DEPSRC := $(wildcard $(LIBFT)/src/*.c) $(wildcard $(PRINTF)/src/*.c)

.PHONY: all test validate clean
all: $(NAME)

$(NAME): $(SRCS)
	$(CC) $(CFLAGS) $(INC) -o $@ $(SRCS) $(DEPSRC)

build/checker: tests/checker.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -o $@ $<

# 操作の数の計測があるので、テストする push_swap は最適化して（ASan・UBSan 付きで）ビルドする。
test: build/checker
	$(CC) $(CFLAGS) $(SAN) -O2 $(INC) -o build/$(NAME) $(SRCS) $(DEPSRC)
	tests/run_tests.sh build/$(NAME) build/checker

# 参照の実装（並べ替えの解答）は用意しない。checker 自体の確認と、スターターで失敗することだけを確かめる。
validate: build/checker
	$(CC) $(CFLAGS) $(SAN) -o build/v_starter tests/reference/starter/main.c
	@tests/run_tests.sh build/v_starter build/checker > build/v.log 2>&1; st=$$?; \
	  if grep -q "FAIL checker" build/v.log; then cat build/v.log; echo "validate: NG（checker の確認が失敗）"; exit 1; fi; \
	  if [ $$st -eq 0 ]; then echo "validate: NG（スターターでテストが通った）"; exit 1; fi; \
	  echo "validate: checker の確認が通り、スターターではテストが失敗する: OK"

clean:
	rm -rf build $(NAME)
