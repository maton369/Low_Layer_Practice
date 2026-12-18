// 読む順番: 前 docs/pgtbl_basics.md の 4 節 → このファイル → 次 run_observe.sh（これをビルドして動かす）
// 使う: /proc/self/pagemap（Linux。各仮想ページの物理ページ番号を 8 バイトで返すファイル）、getrusage（ページフォルトの回数）
//
// p01 の buf[0] = 'A' を、ページテーブルの層から見る。xv6 の walkaddr（va → pa）を、Linux ではユーザーから
// /proc/self/pagemap で問い合わせられる。ただし物理ページ番号（PFN）は、CAP_SYS_ADMIN がないと 0 に隠される。
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>

// va のページの pagemap の項目（64 ビット）を返す。読めなければ 0。
//   ビット 63 = ページが物理メモリにある、ビット 0〜54 = PFN（隠されると 0）【仕様（Linux の Documentation/admin-guide/mm/pagemap.rst）】
//   項目の位置 = (va / ページの大きさ) × 8 バイト
static uint64_t
pagemap_entry(int pagemap_fd, void *va, long page_size)
{
	uint64_t entry = 0;
	off_t offset = (off_t)((uintptr_t)va / (uintptr_t)page_size) * 8;
	if (pread(pagemap_fd, &entry, sizeof entry, offset) != (ssize_t)sizeof entry)
		return 0;
	return entry;
}

static void
show(const char *label, int pagemap_fd, void *va, long page_size)
{
	uint64_t entry = pagemap_entry(pagemap_fd, va, page_size);
	printf("%-28s va %p  present=%d  pfn=0x%llx\n", label, va,
	       (int)(entry >> 63), (unsigned long long)(entry & ((1ULL << 55) - 1)));
}

static long
minor_faults(void)
{
	struct rusage usage;
	getrusage(RUSAGE_SELF, &usage);
	return usage.ru_minflt;
}

int
main(void)
{
	long page_size = sysconf(_SC_PAGESIZE);
	printf("ページの大きさ: %ld バイト\n", page_size);

	int pagemap_fd = open("/proc/self/pagemap", O_RDONLY);
	if (pagemap_fd < 0) {
		perror("open /proc/self/pagemap");
		return 1;
	}

	// 1. 確保しただけでは、物理ページは対応していない（present=0）。最初に書いたときに、ページフォルトで対応する。
	//    xv6 の sbrklazy → vmfault と同じ考え方（Linux は mmap の既定がこれ）。
	char *buf = mmap(NULL, (size_t)page_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (buf == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	show("1a mmap の直後", pagemap_fd, buf, page_size);
	buf[0] = 'A';
	show("1b buf[0] = 'A' の後", pagemap_fd, buf, page_size);

	// 2. 1000 ページを触ると、ページフォルトがほぼ 1000 回起きる（1 ページに 1 回）。
	const int npages = 1000;
	char *area = mmap(NULL, (size_t)npages * (size_t)page_size, PROT_READ | PROT_WRITE,
	                  MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (area == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	long before = minor_faults();
	for (int i = 0; i < npages; i++)
		area[(long)i * page_size] = 1;
	printf("2a %d ページを 1 バイトずつ書いた: マイナーページフォルト %ld 回\n", npages, minor_faults() - before);

	// 2b. 同じことを、THP を使わないでと伝えた領域でする。2a との差が、THP（2 MB を 1 回で対応させた分）による。
	char *area_small = mmap(NULL, (size_t)npages * (size_t)page_size, PROT_READ | PROT_WRITE,
	                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (area_small == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	madvise(area_small, (size_t)npages * (size_t)page_size, MADV_NOHUGEPAGE);
	before = minor_faults();
	for (int i = 0; i < npages; i++)
		area_small[(long)i * page_size] = 1;
	printf("2b 同じ（MADV_NOHUGEPAGE）: マイナーページフォルト %ld 回\n", minor_faults() - before);
	printf("   2a の領域: %p〜%p\n", (void *)area, (void *)(area + (long)npages * page_size));

	// 3. 2 MB の境界にそろえた 4 MB を、透過的ヒュージページ（THP）にしてよいと伝えてから書く。
	//    THP が使われると、2 MB に 1 回のフォルトで済み、smaps の AnonHugePages が増える（xv6 のスーパーページと同じ、
	//    1 段上の項目で 2 MB を対応させる）。使われるかは、カーネルの設定と空きメモリによる。
	const size_t huge = 2UL << 20;
	char *raw = mmap(NULL, 3 * huge, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (raw == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	char *aligned = (char *)(((uintptr_t)raw + huge - 1) & ~(uintptr_t)(huge - 1));
	madvise(aligned, 2 * huge, MADV_HUGEPAGE);
	before = minor_faults();
	memset(aligned, 1, 2 * huge);
	printf("3  2 MB の境界から 4 MB を書いた: マイナーページフォルト %ld 回（4 KB のページなら %zu 回）\n",
	       minor_faults() - before, 2 * huge / (size_t)page_size);
	printf("   この 4 MB の番地: %p\n", (void *)aligned);

	// smaps で、この領域の AnonHugePages を見るため、自分の smaps を表示してから終わる（run_observe.sh が絞り込む）。
	fflush(stdout);
	char command[64];
	snprintf(command, sizeof command, "cat /proc/%d/smaps", getpid());
	return system(command) == 0 ? 0 : 1;
}
