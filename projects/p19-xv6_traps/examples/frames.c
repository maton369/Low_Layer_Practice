// 読む順番: 前 docs/traps_basics.md の 2 節 → このファイル → 次 alarm.c
// 使う: __builtin_frame_address（GCC。今の関数のフレームポインタ = arm64 の x29）、backtrace（glibc の execinfo.h）
//
// arm64 の Linux で、フレームポインタの鎖をたどる。xv6（RISC-V）とは置き場所が違う:
//   RISC-V（xv6）  fp は箱の上端。fp−8 に戻り先、fp−16 に呼び出し元の fp
//   arm64          fp は「フレームレコード」（16 バイト）を指す。fp+0 に呼び出し元の fp、fp+8 に戻り先（lr）【環境（AAPCS64）】
#define _GNU_SOURCE
#include <execinfo.h>
#include <stdint.h>
#include <stdio.h>

struct frame_record {
	struct frame_record *caller_fp;  // fp+0
	void *return_address;            // fp+8
};

// 鎖をたどって戻り先を表示する。main の呼び出し元（libc の中）まで行くと、そこから先は fp が 0 になって止まる。
static void __attribute__((noinline))
walk(void)
{
	struct frame_record *fp = __builtin_frame_address(0);
	for (int depth = 0; fp != NULL && depth < 8; depth++) {
		printf("  fp %p  戻り先 %p\n", (void *)fp, fp->return_address);
		fp = fp->caller_fp;
	}
	// 比べるため、glibc の backtrace（フレームポインタではなく、.eh_frame の巻き戻しの表を使う【推測】）でも取る。
	void *addresses[8];
	int count = backtrace(addresses, 8);
	printf("  glibc の backtrace:");
	for (int i = 0; i < count; i++)
		printf(" %p", addresses[i]);
	printf("\n");
}

static void __attribute__((noinline)) c(void) { walk(); }
static void __attribute__((noinline)) b(void) { c(); }
static void __attribute__((noinline)) a(void) { b(); }

int
main(void)
{
	// 関数の番地は、ISO C では void * に変換できない（-Wpedantic）。uintptr_t を通す【環境（この ABI では同じ 64 ビットの番地）】。
	printf("関数の番地: main 0x%lx  a 0x%lx  b 0x%lx  c 0x%lx  walk 0x%lx\n", (unsigned long)(uintptr_t)main,
	       (unsigned long)(uintptr_t)a, (unsigned long)(uintptr_t)b, (unsigned long)(uintptr_t)c, (unsigned long)(uintptr_t)walk);
	a();
	return 0;
}
