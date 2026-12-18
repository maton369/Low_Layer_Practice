#!/usr/bin/env bash
# lab-priv コンテナの中で、cgroup v2 のコントローラーを子の cgroup に配れるようにする（up）、元に戻す（down）。
# 使い方: tests/cgroup_setup.sh up|down（root で）
#
# なぜ要るか: Docker は /sys/fs/cgroup を読むだけでマウントする。また cgroup v2 には「プロセスがいる cgroup は、
# 子の cgroup にコントローラーを配れない」という規則がある（根を除く）【仕様（cgroup-v2.rst の no internal process）】。
# コンテナの cgroup（cgroup namespace で根に見えるが、本当の根ではない）にはこのシェルたちがいるので、
# まず全員を葉の host/ に移してから、memory・cpu・pids を配る。Docker の中で Docker を動かすときと同じ手順。
set -u
root=/sys/fs/cgroup
case ${1:-} in
up)
  # remount,bind: このマウント 1 つの「読むだけ」の印だけを変える。bind を付けない remount は、cgroup2 の
  # ファイルシステム全体（Docker の VM で 1 つ）の設定を変えようとする【観測（down で remount,ro が
  # "mount point is busy" で失敗した）【推測（理由）】】
  mount -o remount,bind,rw "$root" || exit 1
  mkdir -p "$root/host"
  # 移せないもの（すでに終わったプロセス）は飛ばす
  for pid in $(cat "$root/cgroup.procs"); do echo "$pid" > "$root/host/cgroup.procs" 2> /dev/null; done
  echo "+memory +cpu +pids" > "$root/cgroup.subtree_control" || exit 1
  ;;
down)
  # 残った ctr-* を消し、コントローラーを外し、プロセスを根に戻し、host/ を消し、読むだけに戻す
  for dir in "$root"/ctr-*; do [ -d "$dir" ] && rmdir "$dir"; done
  echo "-memory -cpu -pids" > "$root/cgroup.subtree_control" 2> /dev/null
  if [ -d "$root/host" ]; then
    for pid in $(cat "$root/host/cgroup.procs"); do echo "$pid" > "$root/cgroup.procs" 2> /dev/null; done
    rmdir "$root/host"
  fi
  mount -o remount,bind,ro "$root"
  ;;
*) echo "usage: $0 up|down" >&2; exit 2 ;;
esac
