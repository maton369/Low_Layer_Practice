// 読む順番: 前 docs/mmap_basics.md の 3 節 → このファイル → 次 run_observe.sh（これをビルドして動かす）
// 使う: mmap・munmap（POSIX）、getrusage（自分のページフォルトの回数）
//
// xv6 の課題の mmap と、Linux の mmap の違いを見る:
//   1. 1 MB（256 ページ）を読むときのフォルトの回数（xv6 の解答はページごとに 1 回）
//   2. MAP_SHARED に書いた内容が、munmap の前に read で見えるか（xv6 の解答は munmap・exit で書き戻すまで見えない）
//   3. MAP_PRIVATE に書いた内容は、ファイルに戻らないか（両方とも戻らない）
#define _DEFAULT_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>

static long
minor_faults(void)
{
	struct rusage usage;
	getrusage(RUSAGE_SELF, &usage);
	return usage.ru_minflt;
}

static char
first_byte_of_file(const char *path)
{
	char c = '?';
	int fd = open(path, O_RDONLY);
	if (fd >= 0) {
		if (read(fd, &c, 1) != 1)
			c = '?';
		close(fd);
	}
	return c;
}

int
main(int argc, char **argv)
{
	const char *path = argc > 1 ? argv[1] : "/tmp/mmapfile.bin";
	const long page_size = sysconf(_SC_PAGESIZE);
	const long npages = 256;
	const size_t bytes = (size_t)npages * (size_t)page_size;

	// 1 MB の 'A' のファイルを作る（書いたばかりなので、ページキャッシュ = カーネルのメモリにある）。
	int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		perror("open");
		return 1;
	}
	char block[4096];
	memset(block, 'A', sizeof block);
	for (long i = 0; i < npages; i++)
		if (write(fd, block, sizeof block) != (ssize_t)sizeof block) {
			perror("write");
			return 1;
		}

	// 1. MAP_SHARED で写し、全ページを 1 バイトずつ読む。
	char *shared = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (shared == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	long before = minor_faults();
	volatile long sum = 0;
	for (long i = 0; i < npages; i++)
		sum += shared[i * page_size];
	printf("1. MAP_SHARED の %ld ページを読む: マイナーページフォルト %ld 回\n", npages, minor_faults() - before);

	// 2. MAP_SHARED に書き、munmap せずに read で見る。
	shared[0] = 'S';
	printf("2. MAP_SHARED に 'S' を書いた直後、read で見たファイルの先頭: '%c'\n", first_byte_of_file(path));

	// 3. MAP_PRIVATE に書く。
	char *private_map = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
	if (private_map == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	printf("3. MAP_PRIVATE の先頭（書く前）: '%c'（MAP_SHARED で書いた 'S' が見える）\n", private_map[0]);
	before = minor_faults();
	private_map[page_size] = 'P';
	printf("   MAP_PRIVATE の 2 ページ目に 'P' を書く: フォルト %ld 回、MAP_SHARED の同じ位置: '%c'\n",
	       minor_faults() - before, shared[page_size]);

	munmap(private_map, bytes);
	munmap(shared, bytes);
	close(fd);
	unlink(path);
	return 0;
}
