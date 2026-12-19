# v09-sandbox_escape: カーネルとサンドボックスの脱出

`docs/CURRICULUM.md` §8 の計画の、脆弱性の解析（v 系列）の課題（2026-12-19 の学習者の指示）。手順と雛形は v00（`projects/v00-vuln_method`）。

**状態: 実演あり**。エージェントが読み、学習者は資料を読む（`AGENTS.md` §2 の学習者の選択）。

## 目的

コンテナ（namespace・cgroup・seccomp）の中から、ホストのファイルや権限に届いてしまった実際の 3 件を、修正のコミットから読む。「境界の外を指す参照（fd・ページ・経路）が、境界の内側に入り込む」という共通の形を説明できるようにする。

## 選んだ件（2026-12-19 時点）

| 件 | 公開 | 境界を越えたもの | 資料 |
|---|---|---|---|
| Linux CVE-2022-0847（Dirty Pipe） | 2022-03-07 | パイプの buffer に残った古い印で、読み取り専用のファイルのページキャッシュに書ける。カーネルの誤りなので、namespace では防げない | `docs/cve_2022_0847_dirtypipe.md` |
| runc CVE-2024-21626（漏れた fd） | 2024-01-31 | runc が開いたホストの `/sys/fs/cgroup` の fd が、`runc init` に漏れる。作業ディレクトリがホストの中になる | `docs/cve_2024_21626_runc_fd_leak.md` |
| runc CVE-2026-119101（CRIU の鍵） | 2026-11-12 | 保存・復元のとき、コンテナの symlink から作った鍵で、ホストの任意のディレクトリが bind mount される | `docs/cve_2026_119101_runc_criu.md` |

- 12 か月以内の件: 1 件（v00 の選び方）。
- 計画の候補の「Chromium のサンドボックスの脱出」は、Chromium の読解（r18）の後に回す（前提が無いため）。
- v04 から回した runc CVE-2019-5736 は、14 項目では書かず、`docs/escape_basics.md` の 4 節で、r02 で見た exeseal との関係だけを確かめた。

## 読む順番

```
  0 docs/escape_basics.md（共通の型、3 件の比べ、CVE-2019-5736 と exeseal）
  1 docs/cve_2022_0847_dirtypipe.md（r01 の read.md・v04 の Dirty COW の続き）
  2 docs/cve_2024_21626_runc_fd_leak.md（r02 の runc_init.md の fd の続き）
  3 docs/cve_2026_119101_runc_criu.md
  前提: v00、v04、r01、r02
```

## 手元の環境について【観測】

- 手元の runc 1.5.2 は、CVE-2026-119101 の影響する版（1.5.3 より前）に入る。ただし、コンテナを保存して復元（checkpoint・restore）したときだけ。
- 手元の runc 1.5.2 には、CVE-2024-21626 の 4 つの守りが入っている（`docs/cve_2024_21626_runc_fd_leak.md` の 13 節）。
- 手元の VM のカーネル（7.0.14）は、Dirty Pipe の修正（v5.17-rc6）より後。

## 完了の条件（計画 §8.8）

各件で、修正の前のコードの前提・その前提が崩れた所・修正が足したもの・回帰テストが確かめることを示す。
