#!/usr/bin/env bash
# コンテナの / にする最小のディレクトリを作る: dash（/bin/sh）と、それが使う共有ライブラリと、テスト用の probe（静的リンク）。
# イメージを取得しない（外部に取りに行かない）ために、このコンテナにあるものを写して作る。
# 使い方: tests/make_rootfs.sh <作る場所> <probe>
set -eu
dest=$1 probe=$2
mkdir -p "$dest"/{bin,proc,tmp,dev}
# /dev/null（文字装置 1:3）。dash は、対話でないときに & で起動したコマンドの標準入力を /dev/null にするので、ないと
# 起動に失敗する【観測（tests の 9 で "cannot open /dev/null"）】。本物のランタイム（runc）は /dev に tmpfs を
# マウントして、決まった装置（null・zero・random など）を作る。ここでは 1 つだけ作る【簡略化】
mknod -m 666 "$dest/dev/null" c 1 3
cp /usr/bin/dash "$dest/bin/sh"
# ldd が書く「=> /usr/lib/…/libc.so.6」と「/lib/ld-linux-aarch64.so.1」を、同じパスに写す（動的リンカーが探す場所。p45）
for lib in $(ldd /usr/bin/dash | grep -oE '/[^ ]+'); do
  mkdir -p "$dest$(dirname "$lib")"
  cp -L "$lib" "$dest$lib"
done
cp "$probe" "$dest/probe"
