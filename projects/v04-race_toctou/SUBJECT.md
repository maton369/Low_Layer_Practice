# v04-race_toctou: 競合と TOCTOU

`docs/CURRICULUM.md` §8 の計画の、脆弱性の解析（v 系列）の課題（2026-12-19 の学習者の指示）。手順と雛形は v00（`projects/v00-vuln_method`）。

**状態: 実演あり**。エージェントが読み、学習者は資料を読む（`AGENTS.md` §2 の学習者の選択）。

## 目的

「確かめた時点」と「使う時点」の間に、別のプロセス・スレッドが状態を変える誤り（TOCTOU、競合）を、実際の 3 件の修正コミットから読む。修正の型（名前ではなく、確かめた物への参照を持ち続ける）を説明できるようにする。

## 選んだ件（2026-12-19 時点）

| 件 | 公開 | 種類 | 資料 |
|---|---|---|---|
| Linux CVE-2016-5195（Dirty COW） | 2016-10 | カーネルの中のスレッドの競合（COW と `madvise`） | `docs/cve_2016_5195_dirtycow.md` |
| moby CVE-2026-135124（docker cp） | 2026-11-24 | マウント先の経路の名前を、確かめた後に使う（CWE-367） | `docs/cve_2026_135124_docker_cp.md` |
| runc CVE-2026-151720（tmpcopyup） | 2026-12-18 | ディレクトリをたどる途中で symlink に差し替えられる（CWE-61・CWE-363） | `docs/cve_2026_151720_runc_tmpcopyup.md` |

- 12 か月以内の件: 2 件（v00 の選び方）。
- 計画の候補のうち、docker cp の CVE-2018-15664 は、同じ種類の最近の件（CVE-2026-135124）に置き換えた。runc の CVE-2019-5736・CVE-2024-21626 は、競合よりも fd の漏れ・実行ファイルの上書きの性格が強いので、v09（サンドボックスの脱出）で扱う。

## 読む順番

```
  0 docs/race_basics.md（共通の型と、3 件の比べ）
  1 docs/cve_2016_5195_dirtycow.md（r01 の COW の続き）
  2 docs/cve_2026_135124_docker_cp.md（r02 の dockerd の続き）
  3 docs/cve_2026_151720_runc_tmpcopyup.md（r02 の runc の続き）
  前提: v00 の docs/method.md、r01 の docs/fork_cow.md、r02 の docs/runc_init.md
```

## 手元の環境について【観測】

- 手元の Docker Desktop の Engine 29.9.2 は、CVE-2026-135124 の影響する版（29.10.1 より前）に入る。条件は、読み取り専用の bind mount を持つ、動いているコンテナに、`docker cp` で書き込むこと（アドバイザリの「Conditions for exploitation」）。
- 手元の runc 1.5.2 は、CVE-2026-151720 の影響する版（1.5.0-rc.1〜1.5.3）に入る。ただし、アドバイザリによると、Docker と containerd は `tmpcopyup` を使わない。

## 完了の条件（計画 §8.8）

各件で、修正の前のコードの前提・その前提が崩れた所・修正が足したもの・回帰テストが確かめることを示す。
