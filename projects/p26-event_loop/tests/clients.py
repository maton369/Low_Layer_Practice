#!/usr/bin/env python3
"""echo_server のテスト用のクライアント。各テストの結果を 1 行ずつ書き、失敗があれば 1 で終わる。

使い方: clients.py <port> <server の pid> <idle 500 ms のサーバーの port>

Python の selectors（Linux では epoll）で、1 つのスレッドから多数の接続を扱う。
"""
import os
import selectors
import socket
import sys
import time

port, server_pid, idle_port = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
failures = 0


def report(ok, name):
    global failures
    print(f"  {'OK  ' if ok else 'FAIL'} {name}")
    if not ok:
        failures += 1


def connect():
    s = socket.create_connection(("127.0.0.1", port))
    return s


def echo_once(payload):
    s = connect()
    s.sendall(payload)
    s.shutdown(socket.SHUT_WR)  # 送り終えたことを伝える（サーバーは送り返し終えたら閉じる）
    got = b""
    while True:
        chunk = s.recv(65536)
        if not chunk:
            break
        got += chunk
    s.close()
    return got


def cpu_ticks():
    with open(f"/proc/{server_pid}/stat") as f:
        fields = f.read().rsplit(")", 1)[1].split()
    return int(fields[11]) + int(fields[12])  # utime + stime（clock tick。ふつう 1 tick = 10 ms）


def server_threads():
    with open(f"/proc/{server_pid}/status") as f:
        for line in f:
            if line.startswith("Threads:"):
                return int(line.split()[1])
    return -1


# 1. 1 つの接続で、短いものと 1 MiB を送り返す（1 MiB は HIGH_WATER を超えるので、背圧で読みを止め・再開する道を通る）
report(echo_once(b"hello\n") == b"hello\n", "短いメッセージを送り返す")
big = os.urandom(1 << 20)
report(echo_once(big) == big, "1 MiB を送り返す（背圧で読みを止め、再開する）")

# 2. 1 万の接続を同時に張り、全部に送って、全部から送り返しを受け取る
N = 10000
start = time.monotonic()
sel = selectors.DefaultSelector()
socks = []
for i in range(N):
    s = socket.socket()
    s.setblocking(False)
    s.connect_ex(("127.0.0.1", port))
    socks.append(s)
    sel.register(s, selectors.EVENT_WRITE, i)
expected = {i: f"client {i}\n".encode() for i in range(N)}
received = {i: b"" for i in range(N)}
sent = set()
deadline = time.monotonic() + 60
while len(received) and sum(1 for i in range(N) if received[i] == expected[i]) < N and time.monotonic() < deadline:
    for key, mask in sel.select(timeout=1):
        i = key.data
        s = key.fileobj
        if mask & selectors.EVENT_WRITE and i not in sent:
            s.send(expected[i])
            sent.add(i)
            sel.modify(s, selectors.EVENT_READ, i)
        elif mask & selectors.EVENT_READ:
            try:
                chunk = s.recv(4096)
            except (BlockingIOError, ConnectionResetError):
                continue
            received[i] += chunk
            if received[i] == expected[i]:
                sel.unregister(s)
peak_threads = server_threads()
ok = sum(1 for i in range(N) if received[i] == expected[i])
elapsed = time.monotonic() - start
report(ok == N, f"1 万の同時接続で全部送り返す（{ok}/{N}、{elapsed:.1f} 秒）")
report(peak_threads == 1, f"サーバーのスレッドは 1 つのまま（{peak_threads}）")
for s in socks:
    s.close()
sel.close()

# 3. 遅い相手（送るだけで受け取らない）がいても、ほかの接続はすぐに送り返してもらえる
slow = connect()
slow.setblocking(False)
pushed = 0
chunk = b"x" * 65536
for _ in range(200):  # 送れるだけ送る（相手の受信のバッファとサーバーの out が埋まるまで）
    try:
        pushed += slow.send(chunk)
    except BlockingIOError:
        time.sleep(0.01)
start = time.monotonic()
fast_ok = all(echo_once(f"fast {i}\n".encode()) == f"fast {i}\n".encode() for i in range(20))
fast_ms = (time.monotonic() - start) * 1000
report(fast_ok and fast_ms < 2000, f"遅い相手が {pushed // 1024} KiB 送って詰まっていても、ほかの 20 回は {fast_ms:.0f} ms で終わる")
# 詰まっている間、サーバーは CPU を使わない。読みの見張りを止めないと、レベルトリガで「読める」と知らされ続け、
# 読まずに戻る、を繰り返して CPU を回す
before = cpu_ticks()
time.sleep(1)
stalled = cpu_ticks() - before
report(stalled <= 5, f"遅い相手が詰まっている間も、サーバーは CPU を使わない（1 秒で {stalled} tick）")
# 背圧がサーバーから相手に伝わる: サーバーが読むのを止めると、カーネルの受信・送信のバッファが埋まり、相手は送れなくなる。
# 読み続ける（背圧がない）サーバーなら、用意した 200 × 64 KiB = 12.5 MiB を全部受け取って、メモリに溜める
report(pushed < 200 * 65536, f"遅い相手は、用意した 12800 KiB を全部は送れない（{pushed // 1024} KiB で止まった。背圧）")
slow.close()

# 3b. 何も来ない接続を開いたまま 1 秒待つ間、サーバーは CPU を使わない（眠っている）。書きをいつも見張ると、送信の
#     バッファに空きがある間ずっと「書ける」と知らされ、CPU を回し続ける
quiet = connect()
quiet.sendall(b"x")
quiet.recv(1)
before = cpu_ticks()
time.sleep(1)
used = cpu_ticks() - before
report(used <= 5, f"何も来ない間、サーバーは CPU を使わない（1 秒で {used} tick）")
quiet.close()

# 4. 何も送らない接続は、idle の時間（もう 1 つのサーバー。500 ms）の後に閉じられる
idle = socket.create_connection(("127.0.0.1", idle_port))
start = time.monotonic()
idle.settimeout(5)
closed = idle.recv(1) == b""
waited = (time.monotonic() - start) * 1000
report(closed and 400 <= waited <= 1500, f"何も送らない接続は {waited:.0f} ms 後に閉じられる（idle 500 ms）")
idle.close()

sys.exit(1 if failures else 0)
