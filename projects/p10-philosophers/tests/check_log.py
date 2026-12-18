#!/usr/bin/env python3
"""philo の出力のログを読み、守るべき性質を確かめる。

使い方: check_log.py <人数> <死ぬまでの ms> <ログ> [--expect-death | --expect-no-death] [--must-eat N]

確かめること（どれか 1 つでも破れたら、理由を書いて 1 で終わる）:
  1. 時刻が減らない
  2. 食べる前に、フォークを 2 本取っている（1 人なら食べない）
  3. 隣どうしが同時に食べていない（同じフォークを 2 人が使っていない）
  4. "died" は多くても 1 回で、その後に行がない
  5. 死の表示の遅れ: 最後に食べ始めた時刻（なければ 0）から time_to_die 以上、time_to_die + 10 以下
  6. --expect-death なら死ぬ、--expect-no-death なら死なない。--must-eat N なら全員が N 回以上食べた
"""
import sys


def fail(message):
    print(f"NG: {message}")
    sys.exit(1)


def main():
    count, time_to_die, path = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
    options = sys.argv[4:]
    must_eat = int(options[options.index("--must-eat") + 1]) if "--must-eat" in options else None
    held = [0] * (count + 1)       # 哲学者ごとの、持っているフォークの本数
    eating = set()                  # 今食べている哲学者
    last_eat = [0] * (count + 1)    # 最後に食べ始めた時刻
    meals = [0] * (count + 1)
    previous = 0
    died = None
    lines = open(path).read().splitlines()
    for number, line in enumerate(lines, 1):
        parts = line.split(" ", 2)
        if len(parts) != 3:
            fail(f"{number} 行目の形が違う: {line!r}")
        stamp, who, what = int(parts[0]), int(parts[1]), parts[2]
        if died is not None:
            fail(f"died の後に行がある: {line!r}")
        if stamp < previous:
            fail(f"{number} 行目で時刻が減った: {previous} → {stamp}")
        previous = stamp
        if not 1 <= who <= count:
            fail(f"番号が範囲外: {line!r}")
        if what == "has taken a fork":
            held[who] += 1
            if held[who] > 2:
                fail(f"{who} が 3 本目を取った（{number} 行目）")
        elif what == "is eating":
            if held[who] != 2:
                fail(f"{who} がフォーク {held[who]} 本で食べ始めた（{number} 行目）")
            left, right = (who - 2) % count + 1, who % count + 1
            for neighbor in (left, right):
                if neighbor != who and neighbor in eating:
                    fail(f"{who} と隣の {neighbor} が同時に食べている（{number} 行目、{stamp} ms）")
            eating.add(who)
            last_eat[who] = stamp
        elif what == "is sleeping":
            if who not in eating:
                fail(f"{who} が食べずに眠った（{number} 行目）")
            eating.discard(who)
            held[who] = 0
            meals[who] += 1
        elif what == "is thinking":
            pass
        elif what == "died":
            died = (stamp, who)
        else:
            fail(f"知らない状態: {line!r}")
    if died is not None:
        stamp, who = died
        delay = stamp - last_eat[who]
        if not time_to_die <= delay <= time_to_die + 10:
            fail(f"{who} の死の表示: 最後に食べ始めてから {delay} ms（{time_to_die}〜{time_to_die + 10} のはず）")
    if "--expect-death" in options and died is None:
        fail("死ぬはずなのに、誰も死ななかった")
    if "--expect-no-death" in options and died is not None:
        fail(f"死なないはずなのに、{died[1]} が {died[0]} ms に死んだ")
    if must_eat is not None and died is None:
        hungry = [i for i in range(1, count + 1) if meals[i] < must_eat]
        if hungry:
            fail(f"{must_eat} 回食べていない人がいる: {hungry}")
    summary = f"{len(lines)} 行" + (f"、{died[1]} が {died[0]} ms に死亡（食べ始めから {died[0] - last_eat[died[1]]} ms）" if died else "、死亡なし")
    print(f"OK: {summary}")


main()
