// 読む順番: 前 frames.c → このファイル → 次 run_observe.sh
// 使う: sigaction（SA_SIGINFO で、割り込まれた時点のレジスタ = ucontext を受け取る）、setitimer（ITIMER_PROF = CPU 時間で数える時計）
//
// xv6 の sigalarm に近いことを Linux でする。違い: Linux は、割り込まれた時点のレジスタを、カーネルの中（xv6 の
// alarm_saved）ではなく、ユーザーのスタックに積んだ「シグナルのフレーム」に保存し、ハンドラーが戻ると
// 戻り先（lr）に置かれた sigtramp が rt_sigreturn を呼んで、それを読み戻す（docs 5 節）。
#define _GNU_SOURCE
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <ucontext.h>

// ハンドラーの中では printf を呼ばない（async-signal-safe でない）。値を取っておき、main で表示する。
static volatile sig_atomic_t calls;
static volatile uintptr_t interrupted_pc, interrupted_sp, handler_sp, handler_lr;

static void
on_alarm(int signo, siginfo_t *info, void *context)
{
	(void)signo;
	(void)info;
	ucontext_t *uc = context;
	if (calls == 0) {
		interrupted_pc = uc->uc_mcontext.pc;            // 割り込まれた命令の番地（xv6 の alarm_saved.epc）
		interrupted_sp = uc->uc_mcontext.sp;            // 割り込まれた時点の sp
		handler_sp = (uintptr_t)__builtin_frame_address(0);
		handler_lr = (uintptr_t)__builtin_return_address(0);  // ハンドラーが戻る先（sigtramp）
	}
	calls++;
}

static void __attribute__((noinline))
spin(void)
{
	for (volatile unsigned long i = 0; calls < 5; i++)
		;
}

int
main(void)
{
	struct sigaction action = {0};
	action.sa_sigaction = on_alarm;
	action.sa_flags = SA_SIGINFO;
	sigemptyset(&action.sa_mask);
	sigaction(SIGPROF, &action, NULL);

	// 10 ms の CPU 時間ごとに SIGPROF（xv6 の sigalarm(n, handler) の n tick にあたる）。
	struct itimerval timer = {.it_interval = {0, 10000}, .it_value = {0, 10000}};
	setitimer(ITIMER_PROF, &timer, NULL);
	spin();
	timer = (struct itimerval){0};
	setitimer(ITIMER_PROF, &timer, NULL);

	printf("ハンドラーの呼び出し: %d 回\n", (int)calls);
	printf("spin の番地 0x%lx、割り込まれた pc 0x%lx\n", (unsigned long)(uintptr_t)spin, (unsigned long)interrupted_pc);
	printf("割り込まれた sp 0x%lx、ハンドラーの fp 0x%lx（差 %lu バイト = シグナルのフレーム）\n",
	       (unsigned long)interrupted_sp, (unsigned long)handler_sp,
	       (unsigned long)(interrupted_sp - handler_sp));
	printf("ハンドラーの戻り先（lr） 0x%lx\n", (unsigned long)handler_lr);

	// 戻り先がどの領域にあるかを見る。vdso（カーネルがどのプロセスにも対応させる小さなコードのページ）の中のはず。
	FILE *maps = fopen("/proc/self/maps", "r");
	char line[256];
	while (maps != NULL && fgets(line, sizeof line, maps) != NULL)
		if (strstr(line, "[vdso]") != NULL)
			printf("このプロセスの vdso: %s", line);
	if (maps != NULL)
		fclose(maps);
	return 0;
}
