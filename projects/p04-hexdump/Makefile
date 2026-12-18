# p04-hexdump。make → ft_hexdump、make test → hexdump -C との比較、make validate → テスト自体の確認。
include ../common.mk

NAME     := ft_hexdump
SRCS     := $(wildcard src/*.c)
LIBFT    := ../p01-libft
PRINTF   := ../p02-ft_printf
INC      := -I$(LIBFT)/include -I$(PRINTF)/include
# p01・p02 のソースを一緒にビルドする（使わなければリンクされても害はない）。
DEPSRC   := $(wildcard $(LIBFT)/src/*.c) $(wildcard $(PRINTF)/src/*.c)

.PHONY: all test validate clean
all: $(NAME)

$(NAME): $(SRCS)
	$(CC) $(CFLAGS) $(INC) -o $@ $(SRCS) $(DEPSRC)

test:
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o build/$(NAME) $(SRCS) $(DEPSRC)
	tests/run_tests.sh build/$(NAME)

validate:
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o build/v_starter tests/reference/starter/main.c
	@if tests/run_tests.sh build/v_starter > build/v_starter.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi
	tests/run_tests.sh tests/reference/hexdump_ref.sh > build/v_ref.log 2>&1 && echo "validate: 参照（システムの hexdump -C）でテストがすべて通る: OK" || { cat build/v_ref.log; echo "validate: NG"; exit 1; }

clean:
	rm -rf build $(NAME)
