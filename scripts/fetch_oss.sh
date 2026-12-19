#!/usr/bin/env bash
# projects の「実物を読む」で読む OSS のファイルを labs/oss/ に取得する（labs/ は git 管理外）。
# 実行: docker compose run --rm lab bash scripts/fetch_oss.sh（musl だけはホストで取得する。下の注）
# 版はコンテナに入っているものに合わせる（glibc 2.43、util-linux 2.41.3）。musl は読みやすさのため（v1.2.5。git.musl-libc.org に接続できなかったので、musl.libc.org のリリースのアーカイブから）。
set -eu
d=/work/labs/oss

get() {  # get <保存先> <URL>
  mkdir -p "$(dirname "$1")"
  curl -fsSL "$2" -o "$1" || { echo "取得できない: $2" >&2; rm -f "$1"; }
}

# musl はコンテナから musl.libc.org に接続できなかったので、ホストで取得して読むファイルだけを取り出した（2026-12-18）:
#   curl -fsSL https://musl.libc.org/releases/musl-1.2.5.tar.gz -o musl-1.2.5.tar.gz
#   SHA-256 a9a118bbe84d8764da0ea0d28b3ab3fae8477fc7e4085d90102b8596fc7c75e4（公式の値・署名とは照合していない）
for f in libio/iogetdelim.c elf/dl-load.c malloc/malloc.c nptl/pthread_mutex_lock.c nptl/lowlevellock.c sysdeps/nptl/lowlevellock.h; do  # 後の 3 つは p10
  get "$d/glibc-2.43/$f" "https://sourceware.org/git/?p=glibc.git;a=blob_plain;f=$f;hb=glibc-2.43"
done
for f in text-utils/hexdump-display.c text-utils/hexdump.c text-utils/hexdump-parse.c; do
  get "$d/util-linux-2.41.3/$f" "https://raw.githubusercontent.com/util-linux/util-linux/v2.41.3/$f"
done
# dash 0.5.12（p07 の実物を読む）
get "$d/dash-0.5.12/src/eval.c" "https://git.kernel.org/pub/scm/utils/dash/dash.git/plain/src/eval.c?h=v0.5.12"
find "$d" -type f \( -name '*.c' -o -name '*.S' \) -exec wc -l {} +
# Linux 7.0（この環境のカーネル 7.0.14-linuxkit に近い版。p08 の実物を読む）
get "$d/linux-7.0/kernel/signal.c" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/kernel/signal.c?h=v7.0"
# dash のリポジトリ全体（p44 の履歴の調査。約 1.2 MB）
[ -d "$d/dash.git" ] || git clone -q https://git.kernel.org/pub/scm/utils/dash/dash.git "$d/dash.git"
get "$d/linux-7.0/fs/proc/task_mmu.c" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/proc/task_mmu.c?h=v7.0"  # p18 の pagemap
get "$d/linux-7.0/arch/arm64/kernel/signal.c" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/arch/arm64/kernel/signal.c?h=v7.0"  # p19 のシグナルのフレーム
get "$d/linux-7.0/mm/memory.c" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/mm/memory.c?h=v7.0"  # p20 の COW
get "$d/linux-7.0/fs/namei.c" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/namei.c?h=v7.0"  # p21 のリンクの段数
get "$d/runc-1.2.0/rootfs_linux.go" "https://raw.githubusercontent.com/opencontainers/runc/v1.2.0/libcontainer/rootfs_linux.go"  # p11（SHA-256 29bda7def737b0cc…。照合はしていない）
get "$d/libuv-1.48.0/threadpool.c" "https://raw.githubusercontent.com/libuv/libuv/v1.48.0/src/threadpool.c"  # p25（SHA-256 29e60a2409e78b8d…。照合はしていない）
for f in ae.c ae_epoll.c; do get "$d/redis-7.2.4/$f" "https://raw.githubusercontent.com/redis/redis/7.2.4/src/$f"; done  # p26
get "$d/x-sync-0.8.0/errgroup.go" "https://raw.githubusercontent.com/golang/sync/v0.8.0/errgroup/errgroup.go"  # p27
get "$d/tini-0.19.0/tini.c" "https://raw.githubusercontent.com/krallin/tini/v0.19.0/src/tini.c"  # p23（SHA-256 48b98296…bf11f。照合はしていない）
get "$d/linux-7.0/arch/arm64/kernel/ptrace.c" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/arch/arm64/kernel/ptrace.c?h=v7.0"  # p15 の x7
get "$d/linux-7.0/mm/page_alloc.c" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/mm/page_alloc.c?h=v7.0"  # p24 の pageset
get "$d/linux-7.0/arch/arm64/kernel/syscall.c" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/arch/arm64/kernel/syscall.c?h=v7.0"
# p29（TCP の受信の再組み立て・ACK の処理・再送のタイマー・番号の比べ方）
for f in net/ipv4/tcp_input.c net/ipv4/tcp_timer.c include/net/tcp.h; do
  get "$d/linux-7.0/$f" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/$f?h=v7.0"
done
# nginx 1.26.3（p12 の要求の解析と、Content-Length と Transfer-Encoding の確かめ）
for f in src/http/ngx_http_parse.c src/http/ngx_http_request.c; do
  get "$d/nginx-1.26.3/$f" "https://raw.githubusercontent.com/nginx/nginx/release-1.26.3/$f"
done
# tcpdump 4.99.6（p13 の表示の形を合わせる）
for f in print-tcp.c print-domain.c print-ip.c print-ip6.c print-udp.c print-icmp.c print-arp.c print-ether.c; do
  get "$d/tcpdump-4.99.6/$f" "https://raw.githubusercontent.com/the-tcpdump-group/tcpdump/tcpdump-4.99.6/$f"
done
# iputils 20250605（p16 の ping）
for f in ping/ping.c ping/ping_common.c ping/ping.h; do
  get "$d/iputils-20250605/$f" "https://raw.githubusercontent.com/iputils/iputils/20250605/$f"
done
# LevelDB 1.23（p30 のログの形と復旧）
for f in db/log_reader.cc db/log_writer.cc db/log_format.h doc/log_format.md; do
  get "$d/leveldb-1.23/$f" "https://raw.githubusercontent.com/google/leveldb/1.23/$f"
done
# bbolt 1.4.0（p31 の B+ 木の分割と再均衡）
for f in node.go bucket.go; do
  get "$d/bbolt-1.4.0/$f" "https://raw.githubusercontent.com/etcd-io/bbolt/v1.4.0/$f"
done
# Badger 4.5.0（p32 のトランザクションの衝突の確かめ）
get "$d/badger-4.5.0/txn.go" "https://raw.githubusercontent.com/dgraph-io/badger/v4.5.0/txn.go"
# PostgreSQL 17.11（p46 のデッドロックの検出）
for f in src/backend/storage/lmgr/deadlock.c src/backend/storage/lmgr/proc.c; do
  get "$d/postgresql-17.11/$f" "https://raw.githubusercontent.com/postgres/postgres/REL_17_11/$f"
done
# porcupine 1.0.3（p35 の線形化可能性の検査）
for f in checker.go model.go; do
  get "$d/porcupine-1.0.3/$f" "https://raw.githubusercontent.com/anishathalye/porcupine/v1.0.3/$f"
done

# etcd の raft 3.6.0（p36 の commit の決まりと食い違いの手がかり）
for f in raft.go log.go; do
  get "$d/etcd-raft-3.6.0/$f" "https://raw.githubusercontent.com/etcd-io/raft/v3.6.0/$f"
done

# etcd 3.6.0（p37 の要求ごとに待つ口と、ログに通さない読み取り）
get "$d/etcd-3.6.0/wait.go" "https://raw.githubusercontent.com/etcd-io/etcd/v3.6.0/pkg/wait/wait.go"
get "$d/etcd-3.6.0/v3_server.go" "https://raw.githubusercontent.com/etcd-io/etcd/v3.6.0/server/etcdserver/v3_server.go"

# curl のアドバイザリと、CVE-2026-111951 の修正の前のソース（v00 の実例）
get "$d/curl-advisories/vuln.json" "https://curl.se/docs/vuln.json"
get "$d/curl-advisories/CVE-2026-111951.html" "https://curl.se/docs/CVE-2026-111951.html"
for c in 631ed306872956f86617df9b5664614e8a2dee54 e78f2cfe56c39a6c32191c207aae683de0e9a042; do
  get "$d/curl-advisories/$c.patch" "https://github.com/curl/curl/commit/$c.patch"
done
for f in tool_cb_hdr.c tool_cb_wrt.c; do
  get "$d/curl-advisories/pre_$f" "https://raw.githubusercontent.com/curl/curl/f394995057d218ced00d8726763c2dcca01431db/src/$f"
done

# Linux v7.3（r01 の 4 つの経路。必要なファイルだけ）
for f in arch/arm64/kernel/entry.S arch/arm64/kernel/entry-common.c arch/arm64/kernel/syscall.c arch/arm64/mm/fault.c \
         fs/read_write.c mm/filemap.c mm/readahead.c fs/overlayfs/file.c fs/ext4/file.c fs/ext4/readpage.c \
         fs/eventpoll.c kernel/fork.c mm/mmap.c mm/memory.c kernel/sched/fair.c kernel/sched/core.c; do
  get "$d/linux-7.3/$f" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/$f?h=v7.3"
done

# Docker Engine 29.9.2・containerd v2.4.2・runc 1.5.2（r02。Docker Desktop で動いている版。部分の clone で読むファイルだけ）
sparse() {  # sparse <保存先> <リポジトリ> <タグ> <ファイル>...
  local dir=$1 repo=$2 tag=$3; shift 3
  [ -d "$dir" ] || git clone -q --depth 1 --filter=blob:none --sparse --branch "$tag" "https://github.com/$repo.git" "$dir"
  git -C "$dir" sparse-checkout set --no-cone "${@/#//}"
}
sparse "$d/runc-1.5.2" opencontainers/runc v1.5.2 create.go start.go run.go init.go main.go utils_linux.go \
  libcontainer/container_linux.go libcontainer/factory_linux.go libcontainer/init_linux.go libcontainer/nsenter/nsenter.go \
  libcontainer/nsenter/nsexec.c libcontainer/process_linux.go libcontainer/rootfs_linux.go libcontainer/seccomp/seccomp_linux.go \
  libcontainer/standard_init_linux.go
sparse "$d/containerd-2.4.2" containerd/containerd v2.4.2 cmd/containerd-shim-runc-v2/main.go \
  cmd/containerd-shim-runc-v2/manager/manager_linux.go cmd/containerd-shim-runc-v2/process/init.go \
  cmd/containerd-shim-runc-v2/runc/container.go cmd/containerd-shim-runc-v2/task/service.go core/runtime/v2/binary.go \
  core/runtime/v2/shim.go core/runtime/v2/shim_manager.go core/runtime/v2/task_manager.go pkg/shim/shim.go pkg/shim/shim_linux.go \
  plugins/services/tasks/local.go vendor/github.com/containerd/go-runc/runc.go
sparse "$d/moby-29.9.2" moby/moby docker-v29.9.2 daemon/internal/libcontainerd/remote/client.go daemon/oci_linux.go \
  daemon/server/router/container/container_routes.go daemon/start.go daemon/start_linux.go \
  vendor/github.com/containerd/containerd/v2/client/container.go vendor/github.com/containerd/containerd/v2/client/task.go

# v04（競合・TOCTOU）の一次情報: アドバイザリ（GitHub の API）と修正のコミット、修正の前の Linux mm/gup.c、v7.3 の mm/gup.c
for a in moby/moby:GHSA-vfmq-r373-x89f opencontainers/runc:GHSA-xvf6-j2xc-68w3; do
  get "$d/v04/${a#*:}.json" "https://api.github.com/repos/${a%%:*}/security-advisories/${a#*:}"
done
get "$d/v04/cve-2016-5195.json" "https://cveawg.mitre.org/api/cve/CVE-2016-5195"
for c in 19be0eaffa3ac7d8eb6784ad9bdbc7d67ed8e619 5535be3099717646781ce1540cf725965d680e7b; do
  get "$d/v04/linux-${c:0:8}.patch" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/patch/?id=$c"
done
get "$d/v04/gup-v4.8.c" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/mm/gup.c?h=v4.8"
get "$d/linux-7.3/mm/gup.c" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/mm/gup.c?h=v7.3"
for c in 9841abe410a8 e17039638ff3; do get "$d/v04/moby-$c.patch" "https://github.com/moby/moby/commit/$c.patch"; done
for c in 710aeefbd83ebf827a2fbaeead933964789da16b a6bd3b4494504227c4419728128ccf3e9eb5dce2; do
  get "$d/v04/runc-${c:0:8}.patch" "https://github.com/opencontainers/runc/commit/$c.patch"
done
git -C "$d/moby-29.9.2" sparse-checkout add /daemon/containerfs_linux.go

# v09（サンドボックスの脱出）の一次情報
for g in GHSA-xr7r-f8xq-vfvv GHSA-g2c3-j8g3-7gpw; do
  get "$d/v09/$g.json" "https://api.github.com/repos/opencontainers/runc/security-advisories/$g"
done
get "$d/v09/cve-2022-0847.json" "https://cveawg.mitre.org/api/cve/CVE-2022-0847"
for c in 9d2231c5d74e13b2a0546fee6737ee4446017903 f6dd975583bd8ce088400648fd9819e4691c8958; do
  get "$d/v09/linux-${c:0:8}.patch" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/patch/?id=$c"
done
for v in v5.16 v7.3; do for f in fs/pipe.c lib/iov_iter.c; do
  get "$d/v09/$v-$(basename $f)" "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/$f?h=$v"
done; done
for c in bc7676c5f96a 506552a88bd3455e80a9b3829568e94ec0160309 0994249a5ec4e363bfcf9af58a87a722e9a3a31b \
         fbe3eed1e568a376f371d2ced1b4ac16b7d7adde 284ba3057e428f8d6c7afcc3b0ac752e525957df \
         b6633f48a8c970433737b9be5bfe4f25d58a5aa7 683ad2ff3b01fb142ece7a8b3829de17150cf688 e9665f4d606b64bf9c4652ab2510da368bfbd951; do
  get "$d/v09/runc-${c:0:8}.patch" "https://github.com/opencontainers/runc/commit/$c.patch"
done
git -C "$d/runc-1.5.2" sparse-checkout add /libcontainer/exeseal/

# Go 1.27.5 のランタイム（r03。コンテナの GOROOT から写す。取得はしない）
mkdir -p "$d/go-1.27.5/src/runtime" "$d/go-1.27.5/src/internal/runtime"
for f in proc.go runtime2.go netpoll.go netpoll_epoll.go mgc.go mgcmark.go mgcpacer.go mbarrier.go mwbbuf.go preempt.go \
         signal_unix.go os_linux.go chan.go stack.go asm_arm64.s sys_linux_arm64.s lock_futex.go extern.go; do
  cp "$(go env GOROOT)/src/runtime/$f" "$d/go-1.27.5/src/runtime/"
done
cp -r "$(go env GOROOT)/src/internal/runtime/maps" "$d/go-1.27.5/src/internal/runtime/"
cp "$(go env GOROOT)/VERSION" "$d/go-1.27.5/"

# Node.js v22.24.0 と、その deps/uv（libuv 1.51.0）（r04。手元の node:22-slim と同じ版。読むファイルだけ）
for f in lib/fs.js lib/internal/fs/read/context.js lib/internal/fs/utils.js lib/net.js lib/_http_server.js \
         lib/internal/process/task_queues.js lib/internal/timers.js lib/internal/streams/writable.js \
         src/node_file.cc src/node_file-inl.h src/tcp_wrap.cc src/connection_wrap.cc src/stream_base.cc src/stream_wrap.cc \
         src/node_http_parser.cc src/api/embed_helpers.cc src/node_task_queue.cc \
         deps/uv/src/unix/core.c deps/uv/src/unix/linux.c deps/uv/src/threadpool.c deps/uv/src/unix/fs.c \
         deps/uv/src/unix/tcp.c deps/uv/src/unix/stream.c deps/uv/src/timer.c deps/uv/include/uv/version.h; do
  get "$d/node-22.24.0/$f" "https://raw.githubusercontent.com/nodejs/node/v22.24.0/$f"
done
# 観測に使う node の実行ファイル（ホストで。イメージは取得しない）:
#   cid=$(docker create node:22-slim); docker cp $cid:/usr/local/bin/node labs/node22/node; docker rm $cid
