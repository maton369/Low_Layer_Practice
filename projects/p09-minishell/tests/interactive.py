#!/usr/bin/env python3
"""p09-minishell の対話のテスト。擬似端末（pty）の上で minishell を動かし、キーを送って、出力と $? を確かめる。

端末で Ctrl-C を押すと、カーネルの端末の層（line discipline）が SIGINT を、端末の前面のプロセスグループに送る。
pty の親の側に 0x03 を書くと、同じことが起きる。
使い方: python3 tests/interactive.py <minishell>
"""
import os
import pty
import select
import sys
import time

shell = sys.argv[1]
pid, master = pty.fork()
if pid == 0:
    os.execve(shell, [shell], {"PATH": "/usr/bin:/bin", "HOME": "/tmp"})

transcript = b""


def read_until(marker, seconds=5.0):
    """marker が出てくるまで読む。出てこなければ失敗。"""
    global transcript
    deadline = time.time() + seconds
    while marker not in transcript:
        left = deadline - time.time()
        if left <= 0:
            raise SystemExit(f"timeout waiting for {marker!r}; got {transcript[-300:]!r}")
        ready, _, _ = select.select([master], [], [], left)
        if ready:
            try:
                transcript += os.read(master, 4096)
            except OSError:
                break


def send(data):
    os.write(master, data)


def expect_status(value):
    """echo $? の結果が value であることを確かめる。"""
    global transcript
    transcript = b""
    send(b"echo status=$?\n")
    read_until(f"status={value}\r\n".encode())
    read_until(b"minishell$ ")


read_until(b"minishell$ ")
# 1. プロンプトで Ctrl-C: 打ちかけの行を捨て、新しいプロンプト。$? は 130
send(b"echo half")
send(b"\x03")
read_until(b"minishell$ ", 3)
expect_status(130)
# 2. 子（sleep）が動いているときの Ctrl-C: 子だけが終わり、シェルは残る。$? は 130
send(b"sleep 5\n")
time.sleep(0.3)
started = time.time()
send(b"\x03")
read_until(b"minishell$ ")
if time.time() - started > 2:
    raise SystemExit("sleep was not interrupted")
expect_status(130)
# 3. プロンプトで Ctrl-\: 何も起きない（シェルは SIGQUIT を無視する）。$? は、直前の確認の echo が成功したので 0
send(b"\x1c")
expect_status(0)
# 4. 子が動いているときの Ctrl-\: 子が SIGQUIT で終わる。$? は 131
send(b"sleep 5\n")
time.sleep(0.3)
send(b"\x1c")
read_until(b"minishell$ ")
expect_status(131)
# 5. Ctrl-D（空の行で）: シェルが終わる。終了コードは最後の $?（0。直前の echo が成功）
send(b"\x04")
_, status = os.waitpid(pid, 0)
if not os.WIFEXITED(status) or os.WEXITSTATUS(status) != 0:
    raise SystemExit(f"unexpected exit status {status}")
print("Ctrl-C 2 回・Ctrl-\\ 2 回・Ctrl-D: OK")
