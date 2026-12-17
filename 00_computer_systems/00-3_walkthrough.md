# 00-3 解説: アセンブリの関数、Go の内部 ABI、スタックバッファオーバーフローの調査

演習はエージェントが実演した（`AGENTS.md` §2）。設計は `DESIGN.md` の 00-3、出力は `RESULTS.md` の 00-3。

---

## 1. Build: `exercises/00-3-asm/asmfuncs.S`

### sum_u64（leaf 関数）

```asm
    mov     x2, xzr            // 合計 = 0
    cbz     x1, 2f             // n == 0 なら読まずに終わる
1:  ldr     x3, [x0], #8       // x3 = *p; p += 8
    add     x2, x2, x3
    subs    x1, x1, #1         // n -= 1、結果が 0 かをフラグに残す
    b.ne    1b
2:  mov     x0, x2             // 戻り値は x0
    ret
```

- 他の関数を呼ばないので、x30 は入口の値（戻り先）のまま。保存しなくてよい。
- 使うのは x0〜x3 だけ（caller-saved）。保存するレジスタがないので、フレームを作らない。gcc の `add3` と同じ形。

### map_sum（非 leaf 関数）

`blr x21`（関数ポインタの呼び出し）は 2 つのものを壊す。

1. **x30**: `blr` は戻り先を x30 に書き込む。保存しないと、自分の `ret` が `blr` の次の命令に戻ってしまい、ループから出られない。
2. **x0〜x18**: 呼ばれた `f` は壊してよい。p・n・f・合計をここに置くと消える。

そのため入口で x29・x30・x19〜x22 を保存し、値を x19〜x22 に移してからループに入る。

```asm
    stp     x29, x30, [sp, #-48]!
    mov     x29, sp
    stp     x19, x20, [sp, #16]
    stp     x21, x22, [sp, #32]
    ...
1:  ldr     x0, [x19], #8       // 第 1 引数
    blr     x21
    add     x22, x22, x0        // 戻り値
    ...
```

### 規約を破るとどうなるか（`-DBROKEN_NO_SAVE`）

x19〜x22 の保存と復元を省くと、`map_sum` 自体は正しい値を返す。壊れるのは **呼び出し元**。呼び出し元の `main` は、`map_sum` の後で使う値を x19 などに置いている。戻ったときに値が変わっているので、ポインタとして使った時点で不正なアドレスを読み書きして異常終了した（ASan の SEGV）。

規約違反は、違反した関数ではなく、別の関数で症状が出る。アセンブリや FFI の不具合の調査が難しい理由の 1 つ。

### レビュー（Step 6）

| 区分 | 指摘 |
|---|---|
| 改善すべき | ポインタ認証（`paciasp` / `autiasp`）と BTI（間接分岐の着地点 `bti c`）に対応していない。この環境の gcc は既定で付けないので問題は出ないが、`-mbranch-protection=standard` でビルドした C と `-z force-bti` でリンクすると、`map_sum` への間接呼び出しが例外になる。対応するなら関数の先頭に `bti c`（または `paciasp`）を置き、ELF に GNU property note を付ける |
| 任意 | `sum_u64` は 1 要素ずつ足している。`ldp` で 2 要素ずつ読み、合計を 2 本に分けると依存の連鎖が短くなり速くなりうる（00-4 以降の題材。計測していない） |
| 問題なし | n == 0 で p を読まない、sp の 16 バイト境界、保存と復元の対応、`.note.GNU-stack` |

---

## 2. Read: Go の内部 ABI（`src/cmd/compile/abi-internal.md`、Go 1.27.5）

コンテナ内の `/usr/local/go/src/cmd/compile/abi-internal.md`。Go の関数が従う ABI（ABIInternal）の仕様書。

### 要点

| 項目 | 内容（arm64） | 00-3 の実験との対応 |
|---|---|---|
| 引数と戻り値 | 整数は R0〜R15、浮動小数点は F0〜F15 | `divmod` は R0・R1 で 2 つ返す |
| callee-saved | **ない**。「There are no callee-save registers, so a call may overwrite any register that doesn't have a fixed meaning」 | `caller` は x をスタックに退避した（予測 5 の外れ） |
| 固定の意味を持つレジスタ | R28 = 現在の goroutine（`g`）、R26 = クロージャの環境、R29 = フレームポインタ、R18 は使わない（macOS などが OS 用に予約） | プロローグの `MOVD 16(g), R16` は R28 から goroutine の情報を読んでいる |
| フレーム | 入口で RSP を下げ、R30 を `0(RSP)`、R29 を `-8(RSP)` に保存する | `MOVD.W R30, -32(RSP)` → `MOVD R29, -8(RSP)` |
| 安定性 | 「This ABI is *unstable* and will change between Go versions」。アセンブリで書く関数は安定版の ABI0（スタック渡し）を使い、変換用のラッパーが間に入る | — |

### 設計判断（仕様書の Future directions「Clobber sets」）

callee-saved レジスタを持たないことで「garbage collector と register allocator が大幅に単純になるが、性能を少し犠牲にしている」と書かれている。GC はスタック上のポインタを正確に見つける必要があり、callee-saved レジスタがあると「どのフレームの値がどのレジスタに残っているか」を追う必要が出るため。改善案として、関数ごとに壊すレジスタの集合を記録する clobber sets が挙げられている（未実装）。

### C にはないプロローグ: スタック伸長の検査

```
MOVD 16(g), R16          // g.stackguard0（このゴルーチンのスタックの下限 + 余裕）
CMP  R16, RSP
BLS  ...                 // RSP <= 下限なら runtime.morestack_noctxt へ
```

goroutine のスタックは小さく始まり（数 KB）、足りなくなると runtime が大きな領域にコピーして伸ばす。そのため Go の関数は、ほぼすべて入口でこの検査を行う。C のスレッドのスタックは最初から固定の大きさ（メインスレッドは `ulimit -s` の値。多くのディストリビューションで 8MB）なので、この検査がない。`add3` のような小さな leaf 関数は、`NOFRAME` でスタックを使わないので検査も省かれる。

---

## 3. Investigate: 名前を表示するだけのプログラムが、長い入力で異常終了する

`experiments/00-3/investigate/overflow.c`、`run.sh`。

### 症状

- `./vuln bob` は正常。40 文字の `A` を渡すと exit=135（SIGBUS）で終了し、**何も表示されない**。

### 手順と観測

1. **なぜ何も表示されないか**: stdout がパイプのとき、glibc の stdio は全バッファリングになる。異常終了でバッファが書き出されずに消えた。`stdbuf -oL` で行バッファにすると、`name: AAAA…` と `handled` が表示されてから異常終了した。→ 異常終了は `copy_name` ではなく、`handle` が `puts` を終えた後。
   実務の教訓: クラッシュ直前のログは消えることがある。標準エラー出力（バッファなし）やログのフラッシュを使う。
2. **gdb で異常終了の時点を見る**: `pc = 0x0041414141414141`、x29・x30 = `0x4141414141414141`（`A` = 0x41）。戻り先が入力の文字で上書きされている。バックトレースも壊れている（`corrupt stack?`）。
3. **どのフレームが壊れたか**: 逆アセンブルと、strcpy 直後のメモリ（`x/10gx $sp`）。

```
copy_name のフレーム（sp から 48 バイト）       handle のフレーム
[sp+0]  x29  [sp+8]  x30（handle への戻り先）   [sp+48] handle の x29  [sp+56] handle の x30（main への戻り先）
[sp+16] x19  [sp+24] 未使用
[sp+32] buf[0..7]  [sp+40] buf[8..15]
```

AArch64 の gcc は `[x29, x30]` をフレームの **最も低いアドレス** に置き、ローカル変数をその上に置く。buf からあふれた書き込みは高いアドレスへ進むので、`copy_name` 自身の戻り先（buf より下）は無事で、**1 つ上の `handle` のフレームの `[x29, x30]`** を上書きする。

- `copy_name` は正しく `handle` に戻り、`handle` は `puts("handled")` を実行した（手順 1 と一致）
- `handle` の `ldp x29, x30, [sp], #16` が上書きされた値を読み、`ret` で 0x4141… へ分岐した。gdb で `handle+28`（`ret`）に止めると、x30 = 0x4141414141414141 だった

x86-64 では戻り先がローカル変数の **上**（call が積む）にあるので、同じあふれ方なら `copy_name` 自身の `ret` で壊れる。どの関数で症状が出るかは、アーキテクチャとフレームの配置で変わる（x86-64 は実行していない。CS:APP 3.10.3 の説明）。

4. **SIGSEGV ではなく SIGBUS の理由**（推測を含む）: AArch64 の命令は 4 バイト境界にある。0x…41 は 4 の倍数でないので、分岐先の境界違反（PC alignment fault）になり、Linux は SIGBUS を送る。また、x30 の上位 8 ビット（0x41）が pc では 0x00 になっている。Linux の AArch64 はユーザー空間でアドレスの上位 8 ビットを無視する設定（Top Byte Ignore）を使っている。この 2 点はカーネルのソースでは確かめていない。

### 根本原因と修正

- 原因: `strcpy` が入力の長さを検査せず、16 バイトの buf の外に書いた。
- 修正（`fixed.c`）: `strlen` で長さを測り、15 文字を超えたら拒否してエラーを返す。黙って切り詰めると、呼び出し元が別の名前として扱う恐れがあるため。40 文字は `name too long` で exit=1、15 文字は正常に表示した（ASan・UBSan 付き）。

### 再発防止: 防御は何重にあるか

| 防御 | 既定 | 何が起きたか |
|---|---|---|
| `_FORTIFY_SOURCE=3`（Ubuntu の gcc は `-O1` 以上で既定で定義） | 有効 | 大きさが分かる buf への `strcpy` が `__strcpy_chk` に置き換わり、**書き込む前に** `buffer overflow detected` で中止 |
| スタックプロテクタ（`-fstack-protector-strong`、Ubuntu の既定） | 有効 | フレームの配置が変わり、buf の上に canary（乱数）と `[x29, x30]` が置かれる。戻る前に canary を比べて `stack smashing detected` で中止 |
| AddressSanitizer | 無効（`AGENTS.md` の C フラグで有効） | 書き込みの時点で `stack-buffer-overflow`、`[32, 48) 'buf'` と位置まで報告 |
| 言語 | — | Go・Rust のスライスは境界検査で panic する |

この実験で症状を出すには、`-U_FORTIFY_SOURCE -fno-stack-protector` で既定の防御を 2 つ外す必要があった。既定の防御で止まったプログラムでも、不具合（境界を検査しない `strcpy`）は残っている。中止のメッセージを見たら、原因はコードにある。

---

## 4. Step 8: 実務の変更を読む（Go のレジスタ渡しへの移行）

- 提案: Austin Clements ほか「Proposal: Register-based Go calling convention」（2020-08-10 更新、Issue #40724）。要旨は「スタック渡しからレジスタ渡しに切り替える。予備実験では少なくとも 5〜10% のスループット改善」。背景に「引数をレジスタから読むのは、スタックから読むより約 40% 速い」とある（いずれも提案時点の見積もり）。
- Go 1.17 のリリースノート: 「Benchmarks for a representative set of Go packages and programs show performance improvements of about 5%, and a typical reduction in binary size of about 2%」。対象は linux・darwin・windows の amd64 だけ。
- Go 1.18 のリリースノート: arm64・ppc64・ppc64le と、全 OS の amd64 に広げた。「On 64-bit ARM and 64-bit PowerPC systems, benchmarking shows typical performance improvements of 10% or more」。

この Mac（arm64）の Docker で使っている Go のプロローグ・R0〜R15 での受け渡しは、この変更の結果。

ここから言えること:
- 呼び出し規約は性能に直接効く。言語の実装者は、互換性（アセンブリの関数を ABI0 のまま動かすラッパー）を保ちながら変えた。
- 移行の段階分け（amd64 の一部 OS → 他のアーキテクチャ）は、大きな変更を安全に出す実務の手順の例。

確認した資料: https://go.dev/doc/go1.17、https://go.dev/doc/go1.18、https://github.com/golang/proposal/blob/master/design/40724-register-calling.md（2026-12-17）。
