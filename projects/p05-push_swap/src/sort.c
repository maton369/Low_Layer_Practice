// 読む順番 6/7（全体の順番と依存は docs/push_swap_basics.md の「読む順番」）
//   前に読む: src/sort_small.c
//   次に読む: src/main.c
//   このファイルが使う: src/ops.c（do_op・do_op_times）、src/stack.c（stack_at）、src/sort_small.c
//   このファイルを使う: src/main.c（4 個以上のとき）
//
// 4 個以上を並べる。3 段階（docs の 4 節）:
//   1. 順位で 3 つに分けながら、a から b へ移す（a に 3 個残す）
//   2. a の 3 個を sort_small で並べる
//   3. b の要素を 1 つずつ a の正しい位置へ戻す。毎回「回す回数が一番少ない要素」を選ぶ（貪欲法）
//   4. a の最小を一番上まで回す
//
// 例（行ごとのコメントで使う）: 順位 5 2 0 4 1 3（上から）、n = 6
#include "push_swap.h"

static void push_partitioned(t_ps *ps, int n) {
  // 段階 1。順位 < 2n/3 の要素を b へ移し、そのうち < n/3 のものは b の下へ回す（rb）。
  // 結果として b の上の方に「中くらい」、下の方に「小さい」がまとまり、段階 3 で戻すときの回転が減る。
  // 2n/3 以上の「大きい」要素は a に残すために ra で後ろへ回す。最後に a が 3 個を超えていれば、残りも b へ。
  //
  //   n = 6 → lo = 2、hi = 4（実際に動かした出力と同じ流れ。docs の 5 節）
  //   a 上から 5 2 0 4 1 3、b 空
  //   上 5   大（5 >= 4）→ ra       a: 2 0 4 1 3 5
  //   上 2   中（2 <= 2 < 4）→ pb   a: 0 4 1 3 5     b: 2
  //   上 0   小（0 < 2）→ pb、rb    a: 4 1 3 5       b: 0 2 → rb → 2 0
  //   上 4   大 → ra                a: 1 3 5 4
  //   上 1   小 → pb、rb            a: 3 5 4         b: 1 2 0 → rb → 2 0 1
  //   a が 3 個になったので止まる（3 は「中」だが a に残る）
  int lo = n / 3;
  int hi = 2 * n / 3;
  for (int k = 0; k < n && ps->a.size > 3; k++) {
    int top = stack_at(&ps->a, 0);
    if (top < hi) {
      do_op(ps, PB);
      if (top < lo) do_op(ps, RB);
    } else {
      do_op(ps, RA);
    }
  }
  while (ps->a.size > 3) do_op(ps, PB);
}

static size_t target_index(const t_stack *a, int value) {
  // value を a に戻すとき、a の上に来ているべき要素の位置。
  // a は「回した昇順」（例: 4 5 1 2 3 のように、どこかで切って回したもの）を保っているので、
  // value より大きい要素のうち最小のもの（の上に value を置く）。value が a のどれよりも大きければ、a の最小の要素の上。
  //
  //   例: a = 4 5（上から）、value = 3 → 3 より大きい最小は 4（位置 0）
  //       a = 2 4 5、value = 3 → 4（位置 1）
  size_t best = a->size;
  size_t min_pos = 0;
  for (size_t i = 0; i < a->size; i++) {
    int v = stack_at(a, i);
    if (v > value && (best == a->size || v < stack_at(a, best))) best = i;
    if (v < stack_at(a, min_pos)) min_pos = i;
  }
  return best == a->size ? min_pos : best;
}

typedef struct s_move {
  size_t cost;   // 回す回数の合計（pa は含まない）
  size_t b_pos;  // b の何番目の要素を戻すか
  size_t a_pos;  // a の何番目を一番上にするか
} t_move;

static size_t max_size(size_t x, size_t y) { return x > y ? x : y; }

static size_t move_cost(size_t a_pos, size_t a_size, size_t b_pos, size_t b_size) {
  // a の a_pos 番目と b の b_pos 番目を、両方とも一番上に持ってくる回す回数の最少。4 通りを比べる。
  //   両方 上へ（ra・rb）       max(ra, rb)    同じ向きの分は rr 1 回で 2 つ回せる
  //   両方 下から（rra・rrb）   max(rra, rrb)  同じく rrr
  //   a は上へ・b は下から       ra + rrb
  //   a は下から・b は上へ       rra + rb
  //
  //   例: a_size 5・a_pos 1、b_size 4・b_pos 3 → ra 1・rra 4、rb 3・rrb 1
  //       max(1,3) = 3、max(4,1) = 4、1 + 1 = 2、4 + 3 = 7 → 2（ra 1 回と rrb 1 回）
  size_t ra = a_pos, rra = (a_size - a_pos) % a_size;
  size_t rb = b_pos, rrb = (b_size - b_pos) % b_size;
  size_t best = max_size(ra, rb);
  if (max_size(rra, rrb) < best) best = max_size(rra, rrb);
  if (ra + rrb < best) best = ra + rrb;
  if (rra + rb < best) best = rra + rb;
  return best;
}

static void apply_move(t_ps *ps, t_move m) {
  // move_cost と同じ 4 通りを同じ順に比べ、最少のものを実際に行う（move_cost と順を揃えないと回数がずれる）。
  size_t a_size = ps->a.size, b_size = ps->b.size;
  size_t ra = m.a_pos, rra = (a_size - m.a_pos) % a_size;
  size_t rb = m.b_pos, rrb = (b_size - m.b_pos) % b_size;
  if (max_size(ra, rb) == m.cost) {
    // 同じ向き（上へ）の分は rr でまとめ、残りを片方だけ回す。
    //   ra 1・rb 3 → rr 1 回、rb 2 回
    size_t both = ra < rb ? ra : rb;
    do_op_times(ps, RR, both);
    do_op_times(ps, RA, ra - both);
    do_op_times(ps, RB, rb - both);
  } else if (max_size(rra, rrb) == m.cost) {
    size_t both = rra < rrb ? rra : rrb;
    do_op_times(ps, RRR, both);
    do_op_times(ps, RRA, rra - both);
    do_op_times(ps, RRB, rrb - both);
  } else if (ra + rrb == m.cost) {
    do_op_times(ps, RA, ra);
    do_op_times(ps, RRB, rrb);
  } else {
    do_op_times(ps, RRA, rra);
    do_op_times(ps, RB, rb);
  }
  // 両方とも一番上に来たので、b の一番上を a の一番上へ。
  do_op(ps, PA);
}

static void insert_back(t_ps *ps) {
  // 段階 3。b が空になるまで、回す回数が一番少ない要素を 1 つ選んで a へ戻す。
  // 毎回 b の全要素について a の位置を探すので、1 回が O(n²)、全体で O(n³)（n = 500 でも 1 秒かからない）。
  while (ps->b.size > 0) {
    t_move best = {(size_t)-1, 0, 0};
    for (size_t j = 0; j < ps->b.size; j++) {
      size_t a_pos = target_index(&ps->a, stack_at(&ps->b, j));
      size_t cost = move_cost(a_pos, ps->a.size, j, ps->b.size);
      // 同じ回数なら、上の方の要素（先に見つけたもの）を選ぶ（< で比べる）。
      if (cost < best.cost) best = (t_move){cost, j, a_pos};
    }
    apply_move(ps, best);
  }
}

void sort_large(t_ps *ps) {
  // 全体の流れ。n は要素の数（= 最大の順位 + 1）。
  int n = (int)ps->a.size;

  // 段階 1・2。
  push_partitioned(ps, n);
  sort_small(ps);

  // 段階 3。
  insert_back(ps);

  // 段階 4。a は回した昇順になっているので、順位 0 の位置を探し、近い向きに回して一番上にする。
  //   例: a = 4 5 0 1 2 3、0 は位置 2 → 上から ra 2 回（下からなら rra 4 回）
  size_t zero = 0;
  while (stack_at(&ps->a, zero) != 0) zero++;
  if (zero <= ps->a.size - zero)
    do_op_times(ps, RA, zero);
  else
    do_op_times(ps, RRA, ps->a.size - zero);
}
