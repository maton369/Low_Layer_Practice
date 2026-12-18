# p15-strace のヒント

## 段階 1（方向）

<details><summary>全体の形</summary>

子は `ptrace(PTRACE_TRACEME)` → `raise(SIGSTOP)` → `execvp`。親は子の SIGSTOP を `waitpid` で待ち、`PTRACE_SETOPTIONS` をしてから、`PTRACE_SYSCALL` で動かす。以後は「`waitpid` で止まりを待つ → 理由を見る → 書く → `PTRACE_SYSCALL` で動かす」の繰り返し。

</details>

## 段階 2（考え方）

<details><summary>止まりの理由の見分け方</summary>

`PTRACE_O_TRACESYSGOOD` を付けると、システムコールの止まりは `WSTOPSIG(status) == (SIGTRAP | 0x80)` になる。`status >> 16` が 0 でなければ、execve・fork などのイベント。それ以外の止まりは、子にシグナルが届いたとき（次の `PTRACE_SYSCALL` の 4 つ目の引数で、そのシグナルを渡す）。

</details>

<details><summary>入口と出口</summary>

`PTRACE_GET_SYSCALL_INFO` で `struct ptrace_syscall_info` を受け取ると、`op` が入口か出口かを教えてくれる（`linux/ptrace.h`）。入口で番号と引数を取っておき、出口で戻り値と合わせて書く。

</details>

## 段階 3（具体的な手順）

<details><summary>文字列の引数</summary>

引数は子のメモリの番地。`process_vm_readv` で子のメモリから自分の箱に写して読む。ページの境目をまたぐと失敗しうるので、ページごとに分けて読む。

</details>

<details><summary>strace と 1 文字もずれないようにする</summary>

実際に両方を動かして `diff` する。`=` の位置（41 文字目）、8 進の桁数（次の文字が数字なら 3 桁）、`exit_group` の `= ?` は、比べて初めて分かる。

</details>
