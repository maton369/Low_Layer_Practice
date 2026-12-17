// 00-3 Step 3: 呼び出し規約とスタックフレームを観測するための関数群。
// noinline は、呼び出しが機械語に残るようにするため（-O1 以上ではインライン展開で消える）。
// NO_MAIN: x86-64 向けに -S するとき、x86-64 用の libc ヘッダがないので main と stdio を外す。
#ifndef NO_MAIN
#include <stdio.h>
#endif

// 引数 3 個: AArch64 は x0〜x2、x86-64 は rdi・rsi・rdx で渡る。
__attribute__((noinline)) long add3(long a, long b, long c) { return a + b + c; }

// 引数 10 個: レジスタ（AArch64 は x0〜x7、x86-64 は 6 個）に入らない分はスタックで渡る。
__attribute__((noinline)) long many(long a1, long a2, long a3, long a4, long a5,
                                    long a6, long a7, long a8, long a9, long a10) {
  return a1 + a2 + a3 + a4 + a5 + a6 + a7 + a8 + a9 + a10;
}

__attribute__((noinline)) long callee(long x) { return x * 3; }

// 呼び出しの後でも x を使う: x を callee-saved レジスタ（AArch64 は x19〜x28）に退避する必要がある。
// 別の関数を呼ぶので、戻り先（x30 / LR）もスタックに保存する必要がある。
__attribute__((noinline)) long caller(long x) {
  long r = callee(x);
  return r + x;
}

// 16 バイトを超える構造体の戻り値: AArch64 は x8 が指す領域に書く。x86-64 は隠れた第 1 引数（rdi）。
struct big {
  long a, b, c;
};
__attribute__((noinline)) struct big make_big(long x) {
  struct big v = {x, x + 1, x + 2};
  return v;
}

// gdb でフレームの連鎖を見るための再帰。
__attribute__((noinline)) long fact(long n) {
  if (n <= 1) return 1;
  return n * fact(n - 1);
}

#ifndef NO_MAIN
int main(void) {
  struct big b = make_big(10);
  printf("add3=%ld many=%ld caller=%ld big=%ld fact=%ld\n", add3(1, 2, 3),
         many(1, 2, 3, 4, 5, 6, 7, 8, 9, 10), caller(5), b.a + b.b + b.c, fact(4));
  return 0;
}
#endif
