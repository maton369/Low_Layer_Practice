#!/usr/bin/env bash
# システムコールの番号 → 名前の表（C の配列）を、この環境のカーネルのヘッダから作る。
# 使い方: tools/gen_syscall_names.sh > build/syscall_names.h
#
# 手で書かない理由: 番号はアーキテクチャごとに違う（aarch64 は asm-generic の番号。x86-64 とは別）。
# ヘッダから作れば、写し間違いがなく、カーネルの版が変わっても作り直せる。
#
# cc -E -dM は、プリプロセッサが見た全部のマクロの定義を書き出す。aarch64 では
#   #define __NR_openat 56
#   #define __NR_newfstatat __NR3264_fstatat     ← 別名（64 ビットの名前）
#   #define __NR3264_fstatat 79
# のように出るので、別名を 2 回目の読みで数に直す。
set -eu
printf '#include <asm/unistd.h>\n' | ${CC:-cc} -E -dM - | awk '
  $1 == "#define" && $2 ~ /^__NR(3264)?_/ { value[$2] = $3; names[n++] = $2 }
  END {
    print "// tools/gen_syscall_names.sh が作ったファイル（手で直さない）"
    print "static const char *const syscall_names[] = {"
    for (i = 0; i < n; i++) {
      name = names[i]
      if (name !~ /^__NR_/ || name == "__NR_syscalls") continue
      v = value[name]
      if (v in value) v = value[v]            # __NR3264_xxx の別名を数に直す
      if (v !~ /^[0-9]+$/) continue
      print "  [" v "] = \"" substr(name, 6) "\","
    }
    print "};"
  }'
