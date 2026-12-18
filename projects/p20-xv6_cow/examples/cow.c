// 読む順番: 前 docs/cow_basics.md の 3 節 → このファイル → 次 run_observe.sh（これをビルドして動かす）
// 使う: fork、getrusage（自分のページフォルトの回数）、/proc/vmstat の pgreuse（カーネル全体で「写さずに書けるように戻した」回数）
//
// Linux の fork もコピーオンライト。64 MB を書いておいてから fork し、子と親が書いたときのフォルトの回数を数える。
//   子が書く   → 親と共有しているので、ページごとに写す（xv6 の cowfault の例 1）
//   親が書く   → 子はもう終わっていて自分だけが使うので、写さずに書けるように戻す（例 2。pgreuse が増える）
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static long
minor_faults(void)
{
	struct rusage usage;
	getrusage(RUSAGE_SELF, &usage);
	return usage.ru_minflt;
}

// /proc/vmstat の name の値（カーネル全体の数。ほかのプロセスの分も入る）。
static long
vmstat(const char *name)
{
	FILE *file = fopen("/proc/vmstat", "r");
	char key[64];
	long value, found = -1;
	while (file != NULL && fscanf(file, "%63s %ld", key, &value) == 2)
		if (strcmp(key, name) == 0)
			found = value;
	if (file != NULL)
		fclose(file);
	return found;
}

static double
now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

int
main(void)
{
	const long page_size = sysconf(_SC_PAGESIZE);
	const long npages = 16384;  // 64 MB
	const size_t bytes = (size_t)npages * (size_t)page_size;
	char *area = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (area == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	// 2 MB のページ（THP）を使うと、1 回のフォルトで 512 ページ分を写すので、数が 4 KB のページの話と合わなくなる（p18）。
	madvise(area, bytes, MADV_NOHUGEPAGE);
	double memset_start = now_ms();
	memset(area, 1, bytes);
	printf("64 MB（%ld ページ）を書いた（%.1f ms。最初の書き込みなので、ページの確保とフォルトを含む）後に fork する\n",
	       npages, now_ms() - memset_start);
	// stdout がパイプのときはバッファされる。fork の前に出しておかないと、子にも同じ中身が写って 2 回出る。
	fflush(stdout);

	double start = now_ms();
	pid_t pid = fork();
	double fork_ms = now_ms() - start;
	if (pid < 0) {
		perror("fork");
		return 1;
	}
	if (pid == 0) {
		long before = minor_faults();
		volatile long sum = 0;
		for (long i = 0; i < npages; i++)
			sum += area[i * page_size];
		long after_read = minor_faults();
		double write_start = now_ms();
		for (long i = 0; i < npages; i++)
			area[i * page_size] = 2;
		double write_ms = now_ms() - write_start;
		printf("子:  全ページを読む  フォルト %ld 回\n", after_read - before);
		printf("子:  全ページに書く  フォルト %ld 回、%.1f ms（写す）\n", minor_faults() - after_read, write_ms);
		// _exit は stdio のバッファを出さずに終わるので、先に出す。
		fflush(stdout);
		_exit(0);
	}
	waitpid(pid, NULL, 0);
	printf("親:  fork にかかった時間 %.2f ms（中身は写さず、ページテーブルだけを写す）\n", fork_ms);

	long reuse_before = vmstat("pgreuse");
	long before = minor_faults();
	double write_start = now_ms();
	for (long i = 0; i < npages; i++)
		area[i * page_size] = 3;
	double write_ms = now_ms() - write_start;
	printf("親:  子の終了後に全ページに書く  フォルト %ld 回、%.1f ms、pgreuse +%ld（写さずに戻した）\n",
	       minor_faults() - before, write_ms, vmstat("pgreuse") - reuse_before);

	before = minor_faults();
	for (long i = 0; i < npages; i++)
		area[i * page_size] = 4;
	printf("親:  もう一度書く  フォルト %ld 回（もう書けるページなので、フォルトしない）\n", minor_faults() - before);
	return 0;
}
