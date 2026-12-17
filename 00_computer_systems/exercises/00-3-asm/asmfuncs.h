// 00-3 Build: AArch64 アセンブリで書いた関数（asmfuncs.S）の契約。
// どちらも AAPCS64（Arm の 64 ビット手続き呼び出し規約）に従い、C から普通の関数として呼べる。
#ifndef ASMFUNCS_H
#define ASMFUNCS_H

#include <stddef.h>
#include <stdint.h>

// p[0] + ... + p[n-1] を 2^64 を法として返す（符号なしなので折り返しは定義済み）。
// 事前条件: n > 0 なら p は n 要素を読める。n == 0 なら p を読まない。
// leaf 関数: 他の関数を呼ばないので、スタックを使わない。
uint64_t sum_u64(const uint64_t *p, size_t n);

// f(p[0]) + ... + f(p[n-1]) を 2^64 を法として返す。f は p の順に 1 回ずつ呼ぶ。
// 非 leaf 関数: f を呼ぶので、戻り先（x30）と、呼び出しをまたいで使う値を callee-saved
// レジスタ（x19〜x22）に保存する。f は AAPCS64 に従う任意の関数でよい（printf のように
// sp の 16 バイト境界を前提とする関数を呼んでも壊れない）。
uint64_t map_sum(const uint64_t *p, size_t n, uint64_t (*f)(uint64_t));

#endif
