# p47-k8s_basics: Kubernetes の資源管理（任意）（概要）

2026-12-18 の外部の評価（GPT。`docs/adr/0002-curriculum-review.md`）で「早くから入れるべき」「足りない」とされた分野を、projects の形で足した課題。**状態: 概要のみ。前提の課題を終えたときに、仕様・前提の資料・実演を作る。**

**公開の条件**: 独自の課題なので、解答・実演も公開する。

## 目的

コンテナ（p11）をまとめて動かす側の仕組みとして、Kubernetes のスケジューリング、requests と limits（cgroup）、Service、Probe、OOMKilled を、軽い構成（kind か k3d）で観測する。メモリ 16 GB の環境に収まる範囲に限る。

## 前提と言語

- 前提: p11、p38（番号ではなく `projects/README.md` の「学習の順番」に従う）
- 言語・道具: —

## 範囲（予定）

Pod・Deployment・Service、requests と limits、liveness と readiness の Probe、ローリング更新。

## 実演の計画

limits を超えたコンテナが OOMKilled になる様子、Probe の失敗で再起動される様子を観測する。

## 説明できるか（予定）

1. requests と limits は、cgroup のどの設定になるか
2. readiness の Probe が失敗すると、何が止まり、何は続くか
