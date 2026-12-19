# スケジューラ（EEVDF）（r01）

CPU が空いたとき、Linux が次にどのタスクを動かすかを辿ります。行番号は Linux v7.3 です。xv6 の `scheduler()` は、プロセスの表を順に見て、最初に見つかった RUNNABLE を動かすだけでした（p17〜p24）。

## 1. 経路

| 段 | ファイル:行 | 関数 | 何をするか |
|---|---|---|---|
| 1 | `kernel/sched/core.c:7366` | `schedule()` | 眠るとき（`epoll.md` の `schedule_hrtimeout_range` など）や、時間を使い切ったときに呼ばれる |
| 2 | `core.c:7111` | `__schedule()` | 7199 行 `pick_next_task`、7284 行 `context_switch` |
| 3 | `core.c:6152` | `__pick_next_task()` | 6170〜6173 行: 待っているのがふつうのタスク（fair クラス）だけなら、`pick_task_fair` を直接呼ぶ（近道）。そうでなければ、優先度の高いクラス（stop・deadline・rt）から順に聞く |
| 4 | `kernel/sched/fair.c:10278` | `pick_task_fair()` | 10291 行で今のタスクの時間を数え直し、10294 行 `pick_next_entity` |
| 5 | `fair.c:6742` | `pick_next_entity()` | 6747 行 `pick_eevdf` |
| 6 | `fair.c:1187` | `pick_eevdf()` | **資格があり（eligible）、締め切り（deadline）が一番早いタスク**を選ぶ（下の 3 節） |
| 7 | `core.c:5474` | `context_switch()` | 5512 行 `switch_mm_irqs_off`（アドレス空間を切り替える。カーネルのスレッドへは切り替えない）、5533 行 `switch_to` |
| 8 | `arch/arm64/kernel/entry.S:817` | `cpu_switch_to` | レジスタを保存・復元して、別のタスクのスタックに移る（xv6 の `swtch`） |

## 2. EEVDF の考え方

EEVDF（Earliest Eligible Virtual Deadline First）は、各タスクに 2 つの値を持たせます【簡略化】。

- **仮想時間（vruntime）**: 実際に使った CPU の時間を、重みで割ったもの。`fair.c:2250` `curr->vruntime += calc_delta_fair(delta_exec, curr)`。重みが大きい（nice が小さい）ほど、ゆっくり進みます。
- **締め切り（deadline）**: `fair.c:1305` `se->deadline = se->vruntime + calc_delta_fair(se->slice, se)`。コメント「EEVDF: vd_i = ve_i + r_i / w_i」。今の仮想時間に、1 回分の持ち時間（slice、既定は `sysctl_sched_base_slice`）を重みで割ったものを足します。

**資格（eligible）**: タスクの vruntime が、待っている全タスクの**重み付きの平均の仮想時間**（V）以下であること（`fair.c:922` `vruntime_eligible`、949 行 `avg >= key * load`）。「平均より CPU を使いすぎていない」タスクだけが選ばれます。

**選び方**: 資格のあるタスクのうち、締め切りが一番早いもの。

**重み**（`core.c:10673` `sched_prio_to_weight[]`）: nice 0 = 1024、nice 5 = 335（10678〜10679 行）。nice が 1 違うと、約 1.25 倍違います。

## 3. pick_eevdf の中

**木の形**: 待っているタスクは、**締め切りの順**の赤黒木に並びます（`fair.c:558` `entity_before` は `a->deadline < b->deadline`。1087 行で、この順で木に入れる）。各節は、その下の部分木の**最小の vruntime**（`min_vruntime`）も持ちます（拡張した木、augmented tree）。

```
                       [締め切り 50, 部分木の最小 vruntime 10]
                      /                                      \
     [締め切り 30, 最小 vruntime 25]                 [締め切り 70, 最小 vruntime 10]
     /                                                /
  [締め切り 20, vruntime 25]                   [締め切り 60, vruntime 10]

  平均の仮想時間 V = 20 のとき:
    締め切り 20 のタスクは vruntime 25 > 20 → 資格なし
    左の部分木（最小 vruntime 25）には資格のあるタスクが無い → 右へ
    締め切り 60 のタスクは vruntime 10 ≤ 20 → 資格あり → これを選ぶ
```

（例の数字は説明のためのもの【簡略化】）

**簡略化した流れ**（`fair.c:1187〜1255`）:

```
pick_eevdf(待ち行列):
    if 待っているのが 1 つ: それを返す                         // 1198
    if 「次に動かしたい」印のタスク（buddy）に資格がある: それを返す  // 1204
    if 今のタスクに資格があり、持ち時間を守る設定: 今のタスク        // 1214
    if 一番左（締め切りが一番早い）に資格がある: それを返す        // 1218
    木を根から下りる:                                          // 1224
        if 左の部分木の最小 vruntime が V 以下（資格のあるタスクがいる）:
            左へ（左の方が締め切りが早い）                       // 1231〜1233
            続ける
        if この節に資格がある: これを選ぶ                        // 1244〜1245
        右へ                                                    // 1249
    今のタスクの方が締め切りが早ければ、今のタスク              // 1252
```

**計算量**: 木の高さ（待っているタスクの数 n に対して O(log n)）。部分木の最小 vruntime を持っているので、「この部分木に資格のあるタスクがいるか」を、下りずに判定できます。xv6 は、表を順に見ます（O(NPROC)）。

## 4. CPU・並行性

- **CPU ごとの待ち行列**（`struct rq`）: 各 CPU が自分の待ち行列を持ち、その錠で守ります。CPU の間でタスクを動かす（load balancing）のは別の処理です。
- **起こすとき**: `core.c:4274` `try_to_wake_up` が、タスクをどこかの CPU の待ち行列に入れ、`wakeup_preempt`（fair クラスでは `fair.c:10134` `wakeup_preempt_fair`）で、今動いているタスクを止めて替わるべきかを判定します。

## 5. 観測

`run_observe.sh` の 4 節（7.0.14-linuxkit）。CPU 0 だけで、回し続けるプロセスを 2 つ、nice 0 と nice 5 で 3 秒動かした【観測】:

| | CPU の時間（tick） | 割合 | 重みから計算した割合 |
|---|---|---|---|
| nice 0 | 226 | 75.3% | 1024 / 1359 = 75.3% |
| nice 5 | 74 | 24.7% | 335 / 1359 = 24.7% |

- 重みの比のとおりに、CPU が分けられました（4 回の実行で 75.2〜75.3%）。
- `pick_eevdf` と `update_deadline` は、7.0.14 でも ftrace で記録できる関数でした（`available_filter_functions` にあった）。呼ばれる回数は数えていません。

## 6. なぜこの形か・トレードオフ

- **CFS からの置き換え**: 前のスケジューラ（CFS）は、vruntime が一番小さいタスクを選びました。公平ですが、「すぐ応答したい短いタスク」の遅延を制御する方法が、場当たりの調整（ヒューリスティック）でした。EEVDF は、締め切り（持ち時間 slice に比例）で遅延の上限を表し、slice を短くしたタスクを早く動かせます【推測: CFS との比較は、カーネルの文書とコミットの説明を読んでいない】。
- **公平さの代わりに払うもの**: タスクを切り替えるたびに、木の更新と、平均の仮想時間の計算（`avg_vruntime`、749 行）が要ります。xv6 の順に見る方法より、1 回の判断は重くなります。

## 7. xv6 との対応

| xv6 | Linux v7.3 |
|---|---|
| `proc.c:429` `scheduler()`: 表を順に見て、最初の RUNNABLE | `__schedule` → `pick_task_fair` → `pick_eevdf`（重みと締め切り） |
| `proc.c:480` `sched()` → 495 行 `swtch` | `context_switch` → `cpu_switch_to` |
| `proc.c:501` `yield()`（時間の割り込みで） | 時間の割り込みで `update_curr` → 持ち時間を使い切ると再スケジュールの印（1289 行 `update_deadline` が真を返す） |
| 優先度は無い | nice → 重み（`sched_prio_to_weight`）、クラス（stop・deadline・rt・fair・idle） |

## 参考

- Linux v7.3: `kernel/sched/core.c`、`kernel/sched/fair.c`、`arch/arm64/kernel/entry.S`
- I. Stoica, H. Abdel-Wahab, "Earliest Eligible Virtual Deadline First: A Flexible and Accurate Mechanism for Proportional Share Resource Allocation"（1995）【未確認: 論文は、この環境では読んでいない】
- man `sched(7)`、`nice(2)`
