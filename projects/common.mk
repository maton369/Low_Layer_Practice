# projects/ の課題の共通設定。各課題の Makefile から include する。
# フラグは AGENTS.md §4 の C の規約と同じ。テストは ASan・UBSan 付きでビルドする。
CC      ?= cc
STD     := -std=c17
WARN    := -Wall -Wextra -Wpedantic -Werror
SAN     := -fsanitize=address,undefined,float-cast-overflow -fno-omit-frame-pointer
CFLAGS  := $(STD) $(WARN) -g -O1
COMMON  := $(dir $(lastword $(MAKEFILE_LIST)))common
# ASan のリーク検出（LeakSanitizer）を有効にし、リークもテストの失敗にする。
export ASAN_OPTIONS := detect_leaks=1:abort_on_error=0
