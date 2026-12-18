// 読む順番 4/5
//   前に読む: src/trace.c
//   次に読む: src/stats.c
//   このファイルが使う: process_vm_readv（Linux）、build/syscall_names.h（tools/gen_syscall_names.sh が作る）
//   このファイルを使う: src/trace.c、src/stats.c
//
// システムコール 1 つを、strace と同じ形の 1 行にする:  openat(AT_FDCWD, "/etc/passwd", O_RDONLY) = 3
//
// 引数は 64 ビットの数（x0〜x5）でしか届かない。それが整数か、文字列の番地か、フラグかは、システムコールごとに
// 決まっている（man 2 のプロトタイプ）。ここでは、よく出るものだけを表（g_signatures）に書く。表にないものは、
// 最初の 3 つを 16 進で書く【簡略化】。
//
// 文字列の引数は「子のメモリの番地」なので、そのままでは読めない（ft_strace と子は、別の番地の世界。p18）。
// process_vm_readv で、子のメモリから自分のメモリに写して読む。
#define _GNU_SOURCE
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/uio.h>

#include "ft_strace.h"
#include "syscall_names.h"

// 引数の種類（g_signatures の args の 1 文字）:
//   i 符号付きの整数      u 符号なしの整数      x 16 進          P ポインタ（0 なら NULL）
//   d ディレクトリの fd（−100 は AT_FDCWD）     p パスの文字列（全部書く）
//   b 入力のバッファ（長さは次の引数。32 バイトまで）
//   B 出力のバッファ（長さは戻り値。出口で読む。32 バイトまで）
//   f open のフラグ    m 作るときの権限（8 進。前の f に O_CREAT があるときだけ書く）
//   a 文字列の配列（execve の argv）           e 環境（execve の envp。個数だけ）
//   s シグナルの番号
// ret: 戻り値の書き方。'i' は 10 進、'x' は 16 進（番地を返すもの）。
struct signature {
  const char *name;
  const char *args;
  char ret;
};

static const struct signature g_signatures[] = {
    {"read", "iBu", 'i'},        {"write", "ibu", 'i'},        {"openat", "dpfm", 'i'},
    {"close", "i", 'i'},         {"execve", "pae", 'i'},       {"exit_group", "i", 'i'},
    {"exit", "i", 'i'},          {"getpid", "", 'i'},          {"getppid", "", 'i'},
    {"gettid", "", 'i'},         {"kill", "is", 'i'},          {"tgkill", "iis", 'i'},
    {"brk", "P", 'x'},           {"mmap", "Puxxix", 'x'},      {"munmap", "Pu", 'i'},
    {"mprotect", "Pux", 'i'},    {"newfstatat", "dpPx", 'i'},  {"fstat", "iP", 'i'},
    {"faccessat", "dpx", 'i'},   {"faccessat2", "dpxx", 'i'},  {"readlinkat", "dpBu", 'i'},
    {"unlinkat", "dpx", 'i'},    {"mkdirat", "dpm", 'i'},      {"chdir", "p", 'i'},
    {"dup", "i", 'i'},           {"dup3", "iix", 'i'},         {"pipe2", "Px", 'i'},
    {"lseek", "iix", 'i'},       {"wait4", "iPxP", 'i'},       {"clone", "xPPPP", 'i'},
    {"set_tid_address", "P", 'i'}, {"set_robust_list", "Pu", 'i'}, {"rseq", "Puxx", 'i'},
    {"prlimit64", "iiPP", 'i'},  {"getrandom", "Pux", 'i'},    {"rt_sigaction", "sPPu", 'i'},
    {"rt_sigprocmask", "xPPu", 'i'}, {"ioctl", "ixx", 'i'},    {"fcntl", "iix", 'i'},
    {"rt_sigreturn", "", 'i'},
};

#define STRING_LIMIT 32  // バッファの文字列を書く長さの上限（strace の -s の既定と同じ）

const char *syscall_name(uint64_t nr) {
  // 番号 → 名前。表にない（新しすぎる・番号が大きすぎる）ときは "syscall_<番号>"。
  //   例: 56 → "openat"、64 → "write"
  static char unknown[32];
  size_t count = sizeof syscall_names / sizeof syscall_names[0];
  if (nr < count && syscall_names[nr] != NULL) return syscall_names[nr];
  snprintf(unknown, sizeof unknown, "syscall_%" PRIu64, nr);
  return unknown;
}

static const struct signature *find_signature(const char *name) {
  for (size_t i = 0; i < sizeof g_signatures / sizeof g_signatures[0]; i++)
    if (strcmp(g_signatures[i].name, name) == 0) return &g_signatures[i];
  return NULL;
}

// 書く先の箱（1 行ぶん）。足りなければ切り詰める。
struct line {
  char *data;
  size_t cap;
  size_t length;
};

static void add(struct line *out, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void add(struct line *out, const char *format, ...) {
  if (out->length + 1 >= out->cap) return;
  va_list ap;
  va_start(ap, format);
  int n = vsnprintf(out->data + out->length, out->cap - out->length, format, ap);
  va_end(ap);
  if (n > 0) out->length += (size_t)n < out->cap - out->length ? (size_t)n : out->cap - out->length - 1;
}

static size_t read_child(pid_t pid, uint64_t addr, char *buffer, size_t length) {
  // 子のメモリの addr から length バイトを、buffer に写す。読めたバイト数を返す（途中で読めなくなったらそこまで）。
  // process_vm_readv: カーネルが、2 つのプロセスのページテーブルを引いて写す（PTRACE_PEEKDATA の 8 バイトずつより速い）。
  // ページの境目をまたぐと、後ろのページが対応していないときに全部が失敗するので、ページごとに分けて読む。
  //
  //   例: addr 0xaaaa0ff8、length 16 → 0xaaaa0ff8〜0xaaaa0fff の 8 バイト、0xaaaa1000〜 の 8 バイトの 2 回
  size_t done = 0;
  while (done < length) {
    uint64_t at = addr + done;
    size_t to_page_end = 4096 - (size_t)(at % 4096);
    size_t chunk = length - done < to_page_end ? length - done : to_page_end;
    struct iovec local = {buffer + done, chunk};
    struct iovec remote = {(void *)(uintptr_t)at, chunk};
    ssize_t got = process_vm_readv(pid, &local, 1, &remote, 1, 0);
    if (got <= 0) break;
    done += (size_t)got;
  }
  return done;
}

static void add_escaped(struct line *out, const unsigned char *bytes, size_t length) {
  // バイト列を、strace と同じ書き方の C の文字列にする。
  //   \t \n \v \f \r → そのまま 2 文字、" と \ → 前に \、32〜126 → そのまま、それ以外 → 8 進
  //   8 進は、次の文字が数字なら 3 桁、そうでなければ短く（例: "\177ELF\2\1"、"\0" の後が '1' なら "\0001"）
  //
  //   例: { 0x7f 'E' 'L' 'F' 0x02 0x01 } → "\177ELF\2\1"
  add(out, "\"");
  for (size_t i = 0; i < length; i++) {
    unsigned char c = bytes[i];
    switch (c) {
      case '\t': add(out, "\\t"); continue;
      case '\n': add(out, "\\n"); continue;
      case '\v': add(out, "\\v"); continue;
      case '\f': add(out, "\\f"); continue;
      case '\r': add(out, "\\r"); continue;
      case '"': add(out, "\\\""); continue;
      case '\\': add(out, "\\\\"); continue;
      default: break;
    }
    if (c >= 32 && c < 127) {
      add(out, "%c", c);
    } else {
      int next_is_digit = i + 1 < length && bytes[i + 1] >= '0' && bytes[i + 1] <= '7';
      add(out, next_is_digit ? "\\%03o" : "\\%o", c);
    }
  }
  add(out, "\"");
}

static void add_buffer(struct line *out, pid_t pid, uint64_t addr, int64_t length) {
  // 子のバッファを、最初の 32 バイトまで書く。それより長ければ、閉じた引用符の後に "..." を付ける（strace と同じ）。
  //   例: 100 バイトの 'a' → "aaaa…a"...（a が 32 個）
  if (length < 0) length = 0;
  size_t want = (size_t)length < STRING_LIMIT ? (size_t)length : STRING_LIMIT;
  unsigned char bytes[STRING_LIMIT];
  size_t got = read_child(pid, addr, (char *)bytes, want);
  if (got < want && want > 0) {
    add(out, "0x%" PRIx64, addr);
    return;
  }
  add_escaped(out, bytes, got);
  if ((size_t)length > STRING_LIMIT) add(out, "...");
}

static void add_path(struct line *out, pid_t pid, uint64_t addr) {
  // NUL で終わる文字列（パス）を全部書く（strace はパスを長さで切らない）。4096 バイトまで。
  if (addr == 0) {
    add(out, "NULL");
    return;
  }
  char path[4096];
  size_t length = 0;
  // 64 バイトずつ読み、NUL を探す（最初から 4096 バイト読むと、文字列の後ろの対応していないページで失敗しうる）。
  while (length < sizeof path) {
    size_t got = read_child(pid, addr + length, path + length, 64 < sizeof path - length ? 64 : sizeof path - length);
    if (got == 0) break;
    void *nul = memchr(path + length, '\0', got);
    if (nul != NULL) {
      length = (size_t)((char *)nul - path);
      add_escaped(out, (unsigned char *)path, length);
      return;
    }
    length += got;
  }
  add(out, "0x%" PRIx64, addr);
}

static void add_open_flags(struct line *out, uint64_t flags) {
  // open のフラグを名前の組み合わせで書く。読み書きの方式（下 2 ビット）は必ず 1 つ書き、残りを | でつなぐ。
  //   例: 0x80241（aarch64 の値）→ O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC
  static const struct { uint64_t bit; const char *name; } names[] = {
      {O_CREAT, "O_CREAT"},       {O_EXCL, "O_EXCL"},       {O_NOCTTY, "O_NOCTTY"},
      {O_TRUNC, "O_TRUNC"},       {O_APPEND, "O_APPEND"},   {O_NONBLOCK, "O_NONBLOCK"},
      {O_DIRECTORY, "O_DIRECTORY"}, {O_NOFOLLOW, "O_NOFOLLOW"}, {O_CLOEXEC, "O_CLOEXEC"},
  };
  uint64_t mode = flags & O_ACCMODE;
  add(out, "%s", mode == O_RDONLY ? "O_RDONLY" : mode == O_WRONLY ? "O_WRONLY" : mode == O_RDWR ? "O_RDWR" : "O_ACCMODE");
  flags &= ~(uint64_t)O_ACCMODE;
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    if (flags & names[i].bit) {
      add(out, "|%s", names[i].name);
      flags &= ~names[i].bit;
    }
  }
  if (flags != 0) add(out, "|%#" PRIx64, flags);
}

static void add_argv(struct line *out, pid_t pid, uint64_t addr) {
  // execve の argv: 子のメモリの「文字列の番地の配列」を 1 つずつ読み、["./prog", "a"] の形にする。
  add(out, "[");
  for (int i = 0; i < 32; i++) {
    uint64_t item;
    if (read_child(pid, addr + (uint64_t)i * 8, (char *)&item, 8) != 8 || item == 0) break;
    if (i > 0) add(out, ", ");
    add_path(out, pid, item);
  }
  add(out, "]");
}

static void add_env_count(struct line *out, pid_t pid, uint64_t addr) {
  // execve の envp: 中身は長いので、番地と個数だけを書く（strace の既定と同じ "0x… /* 7 vars */"）。
  int count = 0;
  uint64_t item;
  while (count < 4096 && read_child(pid, addr + (uint64_t)count * 8, (char *)&item, 8) == 8 && item != 0) count++;
  add(out, "%#" PRIx64 " /* %d vars */", addr, count);
}

void format_call(pid_t pid, uint64_t nr, const uint64_t args[6], int64_t ret, char *buffer, size_t cap) {
  // "name(引数…)" までを buffer に書く（" = 戻り値" は format_return）。ret は 'B'（出力のバッファ）の長さに使う。
  //
  // 例: nr 64（write）、args { 1, 0xaaaa0010, 6 }、子のメモリの 0xaaaa0010 に "hello\n"
  //   種類 "ibu" → i: "1"、b: 次の引数（6）の長さだけ読む → "\"hello\\n\""、u: "6"
  //   buffer = write(1, "hello\n", 6)
  struct line out = {buffer, cap, 0};
  buffer[0] = '\0';
  const char *name = syscall_name(nr);
  const struct signature *sig = find_signature(name);
  add(&out, "%s(", name);
  const char *kinds = sig != NULL ? sig->args : "xxx";
  uint64_t last_flags = 0;
  int written = 0;
  for (int i = 0; kinds[i] != '\0' && i < 6; i++) {
    uint64_t value = args[i];
    // 'm'（作るときの権限）は、前の 'f' に O_CREAT があるときだけ書く（なければ、引数ごと書かない）。
    if (kinds[i] == 'm' && !(last_flags & O_CREAT)) continue;
    if (written++ > 0) add(&out, ", ");
    switch (kinds[i]) {
      case 'i': add(&out, "%d", (int)value); break;
      case 'u': add(&out, "%" PRIu64, value); break;
      case 'x': add(&out, "%#" PRIx64, value); break;
      case 'P': value == 0 ? add(&out, "NULL") : add(&out, "%#" PRIx64, value); break;
      case 'd': (int)value == AT_FDCWD ? add(&out, "AT_FDCWD") : add(&out, "%d", (int)value); break;
      case 'p': add_path(&out, pid, value); break;
      case 'b': add_buffer(&out, pid, value, (int64_t)args[i + 1]); break;
      case 'B':
        // 出力のバッファ: 失敗（ret < 0）なら中身はないので番地だけ。
        if (ret < 0) add(&out, "%#" PRIx64, value);
        else add_buffer(&out, pid, value, ret);
        break;
      case 'f': add_open_flags(&out, value); last_flags = value; break;
      case 'm': add(&out, "%#03" PRIo64, value); break;
      case 'a': add_argv(&out, pid, value); break;
      case 'e': add_env_count(&out, pid, value); break;
      case 's': {
        const char *abbrev = sigabbrev_np((int)value);
        abbrev != NULL ? add(&out, "SIG%s", abbrev) : add(&out, "%d", (int)value);
        break;
      }
      default: break;
    }
  }
  add(&out, ")");
}

void format_return(uint64_t nr, int64_t ret, char *buffer, size_t cap) {
  // "= 戻り値" を書く。
  //   ret が −4095〜−1: エラー。"= -1 ENOENT (No such file or directory)"（libc の関数が返す −1 と errno の形）
  //   ret が INT64_MIN: 戻らない（exit_group）。"= ?"
  //   それ以外: 種類に従って 10 進か 16 進
  if (ret == INT64_MIN) {
    snprintf(buffer, cap, "= ?");
    return;
  }
  if (ret < 0 && ret >= -4095) {
    int error = (int)-ret;
    const char *errname = strerrorname_np(error);
    snprintf(buffer, cap, "= -1 %s (%s)", errname != NULL ? errname : "E?", strerror(error));
    return;
  }
  const struct signature *sig = find_signature(syscall_name(nr));
  if (sig != NULL && sig->ret == 'x')
    snprintf(buffer, cap, "= %#" PRIx64, (uint64_t)ret);
  else
    snprintf(buffer, cap, "= %" PRId64, ret);
}

void print_line(const char *call, const char *result) {
  // "name(引数…)" と "= 戻り値" をつないで書く。strace と同じく、'=' が 41 文字目に来るように空白で詰める
  // （呼び出しが 40 文字以上なら、空白 1 つ）。
  //   例: "close(3)"（8 文字）→ "close(3)" + 空白 32 個 + "= 0"
  //       【観測（tests の 1 で、strace 6.19 の出力と比べて分かった）】
  int length = (int)strlen(call);
  int pad = length < 40 ? 40 - length : 1;
  dprintf(2, "%s%*s%s\n", call, pad, "", result);
}

void print_syscall(pid_t pid, uint64_t nr, const uint64_t args[6], int64_t ret) {
  // format_call と format_return をつないで、標準エラーに 1 行書く。
  char call[8192];
  char result[128];
  format_call(pid, nr, args, ret, call, sizeof call);
  format_return(nr, ret, result, sizeof result);
  print_line(call, result);
}
