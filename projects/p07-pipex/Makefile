# p07-pipex。make → pipex、make test → bash と比較、make test-bonus → 発展を含む、make validate → テスト自体の確認。
include ../common.mk

NAME   := pipex
SRCS   := $(wildcard src/*.c)
LIBFT  := ../p01-libft
GNL    := ../p03-get_next_line
PRINTF := ../p02-ft_printf
INC    := -I$(LIBFT)/include -I$(GNL)/include -I$(PRINTF)/include
DEPSRC := $(wildcard $(LIBFT)/src/*.c) $(wildcard $(GNL)/src/*.c) $(wildcard $(PRINTF)/src/*.c)

.PHONY: all test test-bonus validate clean
all: $(NAME)

$(NAME): $(SRCS)
	$(CC) $(CFLAGS) $(INC) -o $@ $(SRCS) $(DEPSRC)

build/$(NAME): $(SRCS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o $@ $(SRCS) $(DEPSRC)

# ASan のリーク検出は、exec した後の子プロセスでは働かない。親（pipex 自身）のリークは検出される。
test: build/$(NAME)
	tests/run_tests.sh build/$(NAME)

test-bonus: build/$(NAME)
	tests/run_tests.sh build/$(NAME) bonus

validate:
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -o build/v_starter tests/reference/starter/main.c
	@if tests/run_tests.sh build/v_starter > build/v_starter.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi
	tests/run_tests.sh tests/reference/pipex_ref.sh bonus > build/v_ref.log 2>&1 && echo "validate: 参照（bash）でテストがすべて通る: OK" || { cat build/v_ref.log; echo "validate: NG"; exit 1; }

clean:
	rm -rf build $(NAME)
