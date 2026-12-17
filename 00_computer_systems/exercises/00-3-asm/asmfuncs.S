// 00-3 Build: AArch64 アセンブリの関数。契約は asmfuncs.h。
// 拡張子が大文字の .S なので、アセンブルの前に C プリプロセッサを通る（#ifdef が使える）。
//
// AAPCS64 の要点（このファイルで守るもの）:
//   引数 x0〜x7、戻り値 x0。x0〜x18 は呼ばれた側が壊してよい（caller-saved）。
//   x19〜x28 と x29（フレームポインタ）は、壊すなら保存して戻す（callee-saved）。
//   x30（LR）は bl / blr が戻り先を書き込むので、関数を呼ぶ関数は保存する。
//   sp は常に 16 バイト境界。

    .text

// uint64_t sum_u64(const uint64_t *p, size_t n)
//   x0 = p（読みながら進める）、x1 = n（残りの個数）、x2 = 合計
    .global sum_u64
    .type   sum_u64, %function
    .p2align 2
sum_u64:
    mov     x2, xzr
    cbz     x1, 2f              // n == 0 なら p を読まずに 0 を返す
1:  ldr     x3, [x0], #8        // x3 = *p; p += 8（ポストインデックス）
    add     x2, x2, x3          // 64 ビットで折り返す
    subs    x1, x1, #1
    b.ne    1b
2:  mov     x0, x2
    ret
    .size   sum_u64, . - sum_u64

// uint64_t map_sum(const uint64_t *p, size_t n, uint64_t (*f)(uint64_t))
//   f を呼ぶと x0〜x18 が壊れうるので、呼び出しをまたいで使う値は callee-saved に置く:
//   x19 = p、x20 = 残りの個数、x21 = f、x22 = 合計
//
//   フレーム（48 バイト、16 の倍数）:
//     [sp+0]  x29（呼び出し元のフレームポインタ）  [sp+8]  x30（戻り先）
//     [sp+16] x19                                   [sp+24] x20
//     [sp+32] x21                                   [sp+40] x22
//   先頭に [x29, x30] を置き x29 = sp とするのは、gdb やプロファイラがフレームの連鎖
//   （x29 が前の x29 を指す連結リスト）をたどれるようにするため。gcc の出力と同じ形。
    .global map_sum
    .type   map_sum, %function
    .p2align 2
map_sum:
    stp     x29, x30, [sp, #-48]!   // sp -= 48 してから保存（プレインデックス）
    mov     x29, sp
#ifndef BROKEN_NO_SAVE
    stp     x19, x20, [sp, #16]
    stp     x21, x22, [sp, #32]
#endif
    mov     x19, x0
    mov     x20, x1
    mov     x21, x2
    mov     x22, xzr
    cbz     x20, 2f
1:  ldr     x0, [x19], #8           // 第 1 引数 = *p; p += 8
    blr     x21                     // x30 = 次の命令のアドレス、f へ分岐
    add     x22, x22, x0            // 戻り値は x0
    subs    x20, x20, #1
    b.ne    1b
2:  mov     x0, x22
#ifndef BROKEN_NO_SAVE
    ldp     x21, x22, [sp, #32]
    ldp     x19, x20, [sp, #16]
#endif
    ldp     x29, x30, [sp], #48     // 読み戻してから sp += 48（ポストインデックス）
    ret                             // x30 へ分岐
    .size   map_sum, . - map_sum

// 実行可能スタックを要求しないことをリンカに示す（ないとリンカが警告し、スタックが実行可能になる）。
    .section .note.GNU-stack, "", %progbits
