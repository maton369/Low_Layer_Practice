// cow_demo.c: fork の後の書き込みで、物理ページが写される（COW）ことを、物理ページの番号（PFN）で確かめる。
//
// 読む順番
//   前: docs/fork_cow.md の 2 節（dup_mmap → copy_page_range → __copy_present_ptes で、両方を書き込み禁止にする）
//   次: examples/run_observe.sh の 3 節（このプログラムを、ftrace の do_wp_page の記録と一緒に動かす）
//   使う: /proc/self/pagemap（仮想ページ → 物理ページの対応。PFN を読むには CAP_SYS_ADMIN が要る）
//         /sys/kernel/tracing/trace_marker（ftrace の記録に、区切りの文字を書く。無ければ書かない）
//
// 【環境】観測の実行は、lab-priv のコンテナ（root、特権）の中。ふつうの利用者では PFN が 0 に見える。
//
// 例（下の表の値は、1 回の実行の例。PFN の値は毎回違う）:
//
//   時点                   親の page の PFN   子の page の PFN   起きたこと
//   ─────────────────────  ────────────────  ────────────────  ──────────────────────────────────────
//   ① 親が書いた            0x1a2b3                            ページが割り当てられた（ページフォルト）
//   ② fork の直後                              0x1a2b3           同じ物理ページを共有（両方とも書き込み禁止）
//   ③ 子が書いた                               0x4c5d6           do_wp_page → 写した（新しいページ）
//   ④ 子が終わり、親が書いた 0x1a2b3                            do_wp_page → 写さずに使い回した
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

static int marker_fd = -1;

// ftrace の記録に区切りを書く（例: "cow: child write" → trace に "tracing_mark_write: cow: child write" の行）
static void mark(const char *text)
{
    if (marker_fd >= 0) {
        // 書けなくても観測は続ける（区切りが無いだけ）。戻り値は使わない
        if (write(marker_fd, text, strlen(text)) < 0) {
            marker_fd = -1;
        }
    }
}

// 仮想アドレス addr の物理ページの番号を返す。載っていなければ 0。
//
//   pagemap は、仮想ページ 1 つにつき 8 バイトの欄の並び。
//   例: addr = 0x7f0000002000、ページの大きさ 4096 → 欄の番号 0x7f0000002（= addr / 4096）、ファイルの位置はその 8 倍
//
//   欄の 64 ビット:  bit 63 = 載っている   bits 0〜54 = PFN
//   ┌───┬────┬───────────────────────────────┐
//   │ 63│ …  │ 54 …………………………………………………… 0 │
//   │ 1 │    │ PFN（例 0x1a2b3）                │
//   └───┴────┴───────────────────────────────┘
static uint64_t pfn_of(const void *addr)
{
    long page = sysconf(_SC_PAGESIZE);
    int fd = open("/proc/self/pagemap", O_RDONLY);
    if (fd < 0) {
        perror("open pagemap");
        exit(1);
    }
    uint64_t entry = 0;
    off_t offset = (off_t)((uintptr_t)addr / (uintptr_t)page) * (off_t)sizeof entry;
    if (pread(fd, &entry, sizeof entry, offset) != (ssize_t)sizeof entry) {
        perror("pread pagemap");
        exit(1);
    }
    close(fd);
    if (!(entry >> 63)) {
        return 0; // 載っていない
    }
    return entry & ((UINT64_C(1) << 55) - 1);
}

int main(void)
{
    marker_fd = open("/sys/kernel/tracing/trace_marker", O_WRONLY);
    long page_size = sysconf(_SC_PAGESIZE);

    // 匿名の private なページを 1 枚。この時点では、まだ物理ページは無い（触ると割り当てられる）
    char *page = mmap(NULL, (size_t)page_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (page == MAP_FAILED) {
        perror("mmap");
        return 1;
    }

    // ① 書く → ページフォルト → 物理ページが割り当てられる（例 PFN 0x1a2b3）
    page[0] = 'P';
    uint64_t parent_before = pfn_of(page);
    printf("1 parent wrote        pfn=0x%llx\n", (unsigned long long)parent_before);
    fflush(stdout);

    mark("cow: fork");
    pid_t child = fork();
    if (child < 0) {
        perror("fork");
        return 1;
    }
    if (child == 0) {
        // ② 子: 親と同じ物理ページを指している（copy_page_range が表の行を写し、両方を書き込み禁止にした）
        uint64_t shared = pfn_of(page);
        printf("2 child after fork    pfn=0x%llx (%s)\n", (unsigned long long)shared,
               shared == parent_before ? "shared" : "different");
        fflush(stdout);
        // ③ 子が書く → 書き込み禁止のページへの書き込み → do_wp_page → まだ親も使っているので写す
        mark("cow: child write");
        page[0] = 'C';
        uint64_t copied = pfn_of(page);
        printf("3 child wrote         pfn=0x%llx (%s)\n", (unsigned long long)copied,
               copied == parent_before ? "same" : "copied");
        fflush(stdout);
        _exit(0);
    }

    // 子が終わるまで待つ。子の終わりで、子の参照が消え、元のページを使うのは親だけになる
    int status;
    waitpid(child, &status, 0);

    // ④ 親が書く → 親の行はまだ書き込み禁止 → do_wp_page → 使うのは自分だけなので、写さずに書き込みを許す
    mark("cow: parent write");
    page[0] = 'Q';
    uint64_t parent_after = pfn_of(page);
    printf("4 parent wrote again  pfn=0x%llx (%s)\n", (unsigned long long)parent_after,
           parent_after == parent_before ? "reused" : "copied");

    munmap(page, (size_t)page_size);
    return 0;
}
