# 共通学習環境。C / C++ / Rust / Go と、計測・デバッグ・xv6 用のツールを 1 つのイメージにまとめる。
# 選定理由は docs/adr/0001-learning-environment.md。
#
# ベースを Ubuntu 26.04 にする理由:
#   - Stanford CS144 (Fall 2026) の採点環境が Ubuntu 26.04 / g++ 15.2 で、C++23 を要求する
#   - MIT 6.1810 の RISC-V ツールチェーンは Ubuntu 24 以降を想定している
#   - CMU 15-445 BusTub の採点環境は Ubuntu 24.04 だが C++20 のため、新しい GCC/Clang でもビルドできる見込み（要検証）
FROM ubuntu:26.04

ARG DEBIAN_FRONTEND=noninteractive

# Ubuntu の公式イメージは man ページを除外した最小構成（minimized）になっている。
# man 2 / man 3 をシステムコールと libc の一次資料として使うため、以降のインストールより先に戻す。
RUN apt-get update && apt-get install -y unminimize && yes | unminimize

# --no-install-recommends を付けない: man ページや補助ツールも学習の参照先として使うため。
RUN apt-get update && apt-get install -y \
      # C / C++ ツールチェーン（Sanitizer のランタイムは gcc/clang に同梱）
      build-essential gcc g++ clang lld lldb gdb cmake ninja-build pkg-config \
      clang-format clang-tidy valgrind \
      # バイナリの観測: objdump / readelf / nm は binutils に含まれる
      binutils file \
      # OS・プロセスの観測
      strace ltrace procps psmisc lsof sysstat util-linux \
      # perf: Docker Desktop のカーネルは Ubuntu のカーネルと版が異なるため、
      # linux-tools のラッパーが動かない場合がある（docs/adr/0001 の「制約」を参照）
      linux-tools-common linux-tools-generic \
      # ネットワーク: CS144 checkpoint 0 は telnet / netcat を使う
      iproute2 iputils-ping netcat-openbsd telnet dnsutils tcpdump curl ca-certificates \
      # xv6 (MIT 6.1810): RISC-V クロスコンパイラ・QEMU・gdb-multiarch
      # 6.1810 の手順書は qemu-system-misc を挙げるが、Ubuntu 26.04 では RISC-V 版が qemu-system-riscv に分かれている
      gcc-riscv64-linux-gnu binutils-riscv64-linux-gnu qemu-system-riscv gdb-multiarch \
      # man ページ: システムコール（man 2）と libc（man 3）
      manpages-dev manpages-posix-dev \
      # 計測・その他
      hyperfine sqlite3 python3 git less vim man-db sudo \
    && rm -rf /var/lib/apt/lists/*

# Go: 公式 tarball を使う。Ubuntu の golang パッケージは版が古く、Go のメモリモデルや
# runtime の読解ではソースと版を一致させたいため。チェックサムは go.dev/dl の公開値。
ARG GO_VERSION=1.27.5
ARG TARGETARCH
RUN set -eux; \
    case "${TARGETARCH}" in \
      arm64) GO_SHA256=6646f0fca41f88090aef3ebbfc2b93a80b33c329f16f8a140302809eea0ebbdb ;; \
      amd64) GO_SHA256=174b28eaedab04ef98bf14ee72d24122d14f66fcde618c76028b61d9f88fff91 ;; \
      *) echo "unsupported arch: ${TARGETARCH}"; exit 1 ;; \
    esac; \
    curl -fsSLo /tmp/go.tgz "https://go.dev/dl/go${GO_VERSION}.linux-${TARGETARCH}.tar.gz"; \
    echo "${GO_SHA256}  /tmp/go.tgz" | sha256sum -c -; \
    tar -C /usr/local -xzf /tmp/go.tgz; \
    rm /tmp/go.tgz

# 学習者ユーザー。root で作業すると権限の挙動（ファイル権限・ポート番号・ptrace）を観測できないため。
ARG USERNAME=learner
RUN useradd -m -s /bin/bash "${USERNAME}" \
    && echo "${USERNAME} ALL=(ALL) NOPASSWD:ALL" > /etc/sudoers.d/${USERNAME}

USER ${USERNAME}
# compose.yaml の名前付きボリュームのマウント先。Docker は空のボリュームを初めて作るとき、イメージ内の同じパスの
# 所有者をコピーする。先に learner で作っておかないと root 所有になり、go install や cargo が書き込めない。
RUN mkdir -p /home/${USERNAME}/go /home/${USERNAME}/.cargo/registry
ENV PATH=/usr/local/go/bin:/home/${USERNAME}/go/bin:/home/${USERNAME}/.cargo/bin:${PATH}

# Rust: rustup で版を固定する。各演習ディレクトリでは rust-toolchain.toml で同じ版を指定する。
ARG RUST_VERSION=1.100.1
RUN curl -fsSL https://sh.rustup.rs | sh -s -- -y --profile minimal \
      --default-toolchain ${RUST_VERSION} -c rustfmt -c clippy -c rust-src

WORKDIR /work
CMD ["bash"]
