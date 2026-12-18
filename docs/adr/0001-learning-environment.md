# ADR 0001: 学習環境を Docker 上の Ubuntu 26.04 にする

- 状態: 提案（2026-12-17）
- 関連: `Dockerfile`、`compose.yaml`

## 背景

- 学習者のホストは macOS（Apple Silicon, arm64）。Linux のシステムコール・`/proc`・namespace・cgroup・epoll を観測するには Linux が必要。
- 環境は Docker / Docker Compose で再現可能にし、外部クラウドは使わない（学習者の指定）。
- 大学課題の要求環境（2026-12-17 確認、出典は `docs/SOURCES.md`）:
  - Stanford CS144 Fall 2026: C++23、採点は Ubuntu 26.04 / g++ 15.2.0、CMake 3.24.2 以上
  - CMU 15-445 Fall 2026（BusTub）: C++20、推奨・採点は Ubuntu 24.04
  - MIT 6.1810 Fall 2025: RISC-V 版 QEMU 7.2+、GDB 8.3+、GCC。Ubuntu 24 以降を推奨

## 決定

- ベースイメージは `ubuntu:26.04` の 1 つにまとめる。CS144 の採点環境と一致し、BusTub（C++20）と xv6 も同じイメージで扱える見込みのため。
- 言語処理系の版を固定する: Go 1.27.5（公式 tarball、SHA-256 検証）、Rust 1.100.1（rustup）、C/C++ は Ubuntu 26.04 の GCC 15 系と Clang 21 系。
- 権限でサービスを分ける。普段は `lab`（`SYS_PTRACE`・`NET_ADMIN` のみ）、namespace・cgroup・perf の実験だけ `lab-priv`（`--profile priv` で明示的に起動）。
- 課題コードは `labs/` に clone し、`.gitignore` で除外する。各講義が解答の公開を禁止しているため。

## 代替案

| 案 | 採用しない理由 |
|---|---|
| ubuntu:24.04 | BusTub の採点環境とは一致するが、CS144 が要求する g++ 15 / C++23 を別途導入する必要がある |
| 講義ごとに別イメージ | 採点環境との一致度は上がるが、ツールの重複と保守の手間が増える。BusTub で問題が出たら 24.04 のイメージを追加する |
| Lima / UTM などのフル VM | カーネルを自由に設定でき perf も使いやすいが、Docker の指定から外れる。Docker で観測できない実験の代替手段として残す |
| `privileged: true` | 全権限を与えるとホストの Docker VM を壊す実験ができてしまう。必要なケーパビリティだけを足す |

## 制約（Docker で観測できないもの）

- Docker Desktop on macOS ではコンテナは Linux VM 上で動き、カーネルは Ubuntu のものではない。
  - `perf` の Ubuntu ラッパーはカーネル版が一致しないと動かない場合がある。動かない場合は `/usr/lib/linux-tools/*/perf` を直接使う。それでも、VM でハードウェア性能カウンタ（キャッシュミス・分岐予測ミス）が使えるかは未検証。
  - CPU キャッシュや NUMA の計測値は VM の影響を受ける。実機の値として扱わない。
  - カーネルのスケジューラ・ページキャッシュの挙動も VM のカーネル設定に依存する。
- これらが必要な実験では、ネイティブ Linux（実機、またはクラウドを使わない範囲での別マシン）での手順を各モジュールの `EXERCISES.md` に併記する。

## 検証結果（2026-12-17、Docker Desktop on macOS arm64、カーネル 7.0.14-linuxkit）

`scripts/verify-env.sh` で確認した。

| 項目 | lab | lab-priv |
|---|---|---|
| GCC 15.2 / Clang 21.1.8 / CMake 4.2.3 / Go 1.27.5 / Rust 1.100.1 | OK | OK |
| ASan・UBSan の検出（C・C++）、`go test -race` の検出 | OK | OK |
| strace、gdb、`/proc`、man 2 | OK | OK |
| xv6-riscv（mit-pdos/xv6-riscv）のビルドと QEMU での起動 | OK | — |
| `unshare`（user / pid namespace） | 不可（想定どおり） | OK |
| `perf stat` ソフトウェアイベント（task-clock） | 不可（想定どおり） | OK |
| `perf stat` ハードウェアイベント（cycles・cache-misses） | 不可 | **不可**（`cycles:u event is not supported`） |

ビルド中に分かったこと:
- Ubuntu 26.04 では RISC-V 版 QEMU が `qemu-system-misc` から `qemu-system-riscv` に分かれている。6.1810 の手順書（2025）とはパッケージ名が異なる。
- Ubuntu の公式イメージは man ページを除いた最小構成のため、`unminimize` で戻している。

結論: キャッシュミスなどのハードウェアカウンタは、この環境では計測できない。00 の CPU キャッシュの計測は、実行時間の差（hyperfine・ベンチマーク）で観測し、カウンタが必要な実験はネイティブ Linux での手順を併記する。

## 未検証

- BusTub を Ubuntu 26.04 の GCC 15 / Clang 21 でビルドできるか（05 の前に確認）。
- ~~6.1810 の課題リポジトリ（xv6-labs-2025、`git://` プロトコル）の clone と採点スクリプト~~ → 2026-12-18 に確認。clone と採点スクリプトは動く。ただし課題の Makefile のままではカーネルが起動しない（Ubuntu 26.04 のクロスコンパイラが既定で出す命令を QEMU 10.2.1 の既定の CPU が実行できない）。C とアセンブリのフラグに `-march=rv64gc` を足して解決（`02_operating_systems/README.md`、`RESULTS.md` の 02-1）。
- cgroup v2 への書き込み（コントローラの一覧が読めることだけ確認した）。
