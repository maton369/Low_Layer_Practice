// 読む順番: 前 docs/fs_basics.md の 4 節 → このファイル → 次 run_observe.sh（これをビルドして動かす）
// 使う: symlink・open（POSIX）。Linux がシンボリックリンクを何段までたどるかを確かめる。
//
// dir/link0 → "link1"、link1 → "link2"、…、link(n−1) → "target"（ふつうのファイル）という n 段の鎖を作り、
// open("dir/link0") が成功するかを n を変えて見る。xv6 の課題は 10 段で打ち切った（課題文の近似）。
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int
try_chain(const char *dir, int length)
{
	char path[256], next[64];
	snprintf(path, sizeof path, "%s/target", dir);
	int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
	if (fd >= 0)
		close(fd);
	for (int i = 0; i < length; i++) {
		snprintf(path, sizeof path, "%s/link%d", dir, i);
		if (i == length - 1)
			snprintf(next, sizeof next, "target");
		else
			snprintf(next, sizeof next, "link%d", i + 1);
		unlink(path);
		if (symlink(next, path) != 0) {
			perror("symlink");
			return -1;
		}
	}
	snprintf(path, sizeof path, "%s/link0", dir);
	fd = open(path, O_RDONLY);
	int saved = errno;
	if (fd >= 0) {
		close(fd);
		return 0;
	}
	return saved;
}

int
main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : "/tmp";
	int lengths[] = {10, 40, 41};
	for (unsigned k = 0; k < sizeof lengths / sizeof lengths[0]; k++) {
		int result = try_chain(dir, lengths[k]);
		printf("%2d 段の鎖: %s\n", lengths[k], result == 0 ? "開けた" : strerror(result));
	}

	// 輪: a → "b"、b → "a"
	char a[256], b[256];
	snprintf(a, sizeof a, "%s/loop_a", dir);
	snprintf(b, sizeof b, "%s/loop_b", dir);
	unlink(a);
	unlink(b);
	if (symlink("loop_b", a) != 0 || symlink("loop_a", b) != 0) {
		perror("symlink");
		return 1;
	}
	int fd = open(a, O_RDONLY);
	printf("輪（loop_a → loop_b → loop_a）: %s\n", fd >= 0 ? "開けた" : strerror(errno));
	// O_NOFOLLOW（xv6 の課題と同じ名前の印）。Linux では、最後の部分がリンクなら開かずに ELOOP を返す【仕様（open(2)）】。
	fd = open(a, O_RDONLY | O_NOFOLLOW);
	printf("O_NOFOLLOW で loop_a を開く: %s\n", fd >= 0 ? "開けた" : strerror(errno));
	return 0;
}
