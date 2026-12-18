"""p12-webserv のサーバーのテスト（tests/run_tests.sh から呼ばれる）。

使い方: clients.py <ポート 1> <ポート 2> <サーバーの pid> <作業用のサイトのディレクトリ>
応答は、自前の小さな読み手（read_response）で読む。http.client は、壊れた要求や、パイプラインを送れないため。
"""
import hashlib
import http.client
import os
import socket
import sys
import threading
import time

P1, P2, PID, SITE = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
passed = failed = 0


def check(name, cond, detail=""):
    global passed, failed
    if cond:
        passed += 1
        print(f"  OK   {name}")
    else:
        failed += 1
        print(f"  FAIL {name} {detail}")


class Reader:
    """1 つの接続から、応答を 1 つずつ読む（Content-Length で区切る）。"""

    def __init__(self, sock):
        self.sock = sock
        self.buf = b""

    def _fill(self):
        data = self.sock.recv(65536)
        if not data:
            raise EOFError
        self.buf += data

    def read_response(self):
        while b"\r\n\r\n" not in self.buf:
            self._fill()
        head, self.buf = self.buf.split(b"\r\n\r\n", 1)
        lines = head.decode("latin-1").split("\r\n")
        status = int(lines[0].split(" ")[1])
        headers = {}
        for line in lines[1:]:
            name, value = line.split(":", 1)
            headers[name.strip().lower()] = value.strip()
        length = int(headers.get("content-length", "0"))
        while len(self.buf) < length:
            self._fill()
        body, self.buf = self.buf[:length], self.buf[length:]
        return status, headers, body

    def closed(self, timeout=3.0):
        """相手が閉じたか（timeout 秒以内に recv が b"" を返すか）"""
        self.sock.settimeout(timeout)
        try:
            while True:
                data = self.sock.recv(65536)
                if not data:
                    return True
                self.buf += data
        except (socket.timeout, ConnectionResetError):
            return False


def connect(port=P1, timeout=10.0):
    s = socket.create_connection(("127.0.0.1", port), timeout=timeout)
    return s, Reader(s)


def request(raw, port=P1):
    """要求を 1 つ送り、応答を 1 つ読む"""
    s, r = connect(port)
    try:
        s.sendall(raw)
        return r.read_response()
    finally:
        s.close()


def get(path, host="a.test", port=P1, extra=""):
    return request(f"GET {path} HTTP/1.1\r\nHost: {host}\r\n{extra}\r\n".encode(), port)


def error_and_close(raw):
    """誤りの要求: 状態と、応答の後で閉じたか"""
    s, r = connect()
    try:
        s.sendall(raw)
        status, headers, _ = r.read_response()
        return status, headers.get("connection") == "close" and r.closed()
    finally:
        s.close()


def children_of(pid):
    kids = []
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open(f"/proc/{entry}/stat") as f:
                fields = f.read().rsplit(")", 1)[1].split()
            if int(fields[1]) == pid:
                kids.append(int(entry))
        except OSError:
            pass
    return kids


def threads_of(pid):
    with open(f"/proc/{pid}/status") as f:
        for line in f:
            if line.startswith("Threads:"):
                return int(line.split()[1])
    return -1


print("--- 静的なファイル・ディレクトリ・仮想ホスト")
st, h, body = get("/")
check("GET / → index.html、Content-Type", st == 200 and body == b"<html><body>site a</body></html>\n" and h.get("content-type") == "text/html")
st, h, body = get("/nope")
check("ないもの → 404 と error_page の中身", st == 404 and b"custom 404" in body)
st, h, _ = get("/files")
check("ディレクトリで末尾に / がない → 301 Location /files/", st == 301 and h.get("location") == "/files/")
st, h, body = get("/files/")
check("autoindex: 名前の < > を逃がす", st == 200 and b"&lt;b&gt;.txt" in body and b"<b>.txt" not in body and b'href="a.txt"' in body)
st, _, body = get("/../secret.txt")
st2, _, body2 = get("/%2e%2e/secret.txt")
check("root の外（.. と %2e%2e）→ 400、中身を返さない", st == 400 and st2 == 400 and b"SECRET" not in body + body2)
st, _, body = get("/", host="b.test")
check("Host b.test → もう 1 つの server", st == 200 and b"site b" in body)
st, _, body = get("/", host="unknown.test")
check("知らない Host → そのポートの最初の server", st == 200 and b"site a" in body)
st, _, body = get("/hello.txt", port=P2)
check("もう 1 つのポート", st == 200 and body == b"hello\n")
st, h, _ = get("/old/x")
check("return 301", st == 301 and h.get("location") == "/new/")

print("--- メソッド")
st, h, _ = request(b"DELETE /hello.txt HTTP/1.1\r\nHost: a.test\r\n\r\n")
check("許していないメソッド → 405 と Allow", st == 405 and h.get("allow") == "GET")
st, _, _ = request(b"FOO / HTTP/1.1\r\nHost: a.test\r\n\r\n")
check("知らないメソッド → 501", st == 501)

print("--- 壊れた要求（応答の後で閉じる）")
cases = [
    ("要求の行の形が違う → 400", b"GARBAGE\r\n\r\n", 400),
    ("HTTP/2.0 → 505", b"GET / HTTP/2.0\r\nHost: a\r\n\r\n", 505),
    ("Host がない → 400", b"GET / HTTP/1.1\r\n\r\n", 400),
    ("長い URI → 414", b"GET /" + b"a" * 9000 + b" HTTP/1.1\r\nHost: a\r\n\r\n", 414),
    ("大きいヘッダ → 431", b"GET / HTTP/1.1\r\nHost: a\r\nX: " + b"v" * 17000 + b"\r\n\r\n", 431),
    ("Content-Length と chunked の両方 → 400", b"POST /upload/x HTTP/1.1\r\nHost: a\r\nContent-Length: 3\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n", 400),
]
for name, raw, want in cases:
    st, closed = error_and_close(raw)
    check(name, st == want and closed, f"(状態 {st}、閉じた {closed})")

print("--- アップロードと削除")
st, h, _ = request(b"POST /upload/note.txt HTTP/1.1\r\nHost: a.test\r\nContent-Length: 11\r\n\r\nhello world")
st2, _, body = get("/upload/note.txt")
check("POST（Content-Length）→ 201 Location、GET で同じ中身", st == 201 and h.get("location") == "/upload/note.txt" and st2 == 200 and body == b"hello world")
st, _, _ = request(b"POST /upload/chunk.txt HTTP/1.1\r\nHost: a.test\r\nTransfer-Encoding: chunked\r\n\r\n4\r\nWiki\r\n5\r\npedia\r\n0\r\n\r\n")
st2, _, body = get("/upload/chunk.txt")
check("POST（chunked）→ 201、つないだ中身", st == 201 and body == b"Wikipedia")
st, closed = error_and_close(b"POST /upload/big.txt HTTP/1.1\r\nHost: a.test\r\nContent-Length: 70000\r\n\r\n")
check("上限（64 KiB）を超える本文 → 413、本文を待たずに返して閉じる", st == 413 and closed)
st, _, _ = request(b"DELETE /upload/note.txt HTTP/1.1\r\nHost: a.test\r\n\r\n")
st2, _, _ = get("/upload/note.txt")
check("DELETE → 204、その後 GET は 404", st == 204 and st2 == 404 and not os.path.exists(f"{SITE}/uploads/note.txt"))

print("--- 接続の使い回し")
conn = http.client.HTTPConnection("127.0.0.1", P1, timeout=5)
conn.request("GET", "/hello.txt", headers={"Host": "a.test"})
first = conn.getresponse().read()
local1 = conn.sock.getsockname()
conn.request("GET", "/", headers={"Host": "a.test"})
second = conn.getresponse().read()
check("Keep-Alive: 1 つの接続で 2 つの要求", first == b"hello\n" and b"site a" in second and conn.sock.getsockname() == local1)
conn.close()
s, r = connect(timeout=3.0)
s.sendall(b"GET /hello.txt HTTP/1.1\r\nHost: a.test\r\n\r\nGET / HTTP/1.1\r\nHost: a.test\r\n\r\nGET /nope HTTP/1.1\r\nHost: a.test\r\n\r\n")
got = []
try:
    for _ in range(3):
        got.append(r.read_response()[0])
except (EOFError, OSError):
    pass  # 応答が足りない（後ろの要求を捨てた、など）
check("パイプライン: 1 回で送った 3 つに、順番どおりに応答", got == [200, 200, 404], str(got))
s.close()
s, r = connect()
s.sendall(b"GET /hello.txt HTTP/1.1\r\nHost: a.test\r\nConnection: close\r\n\r\n")
st, h, _ = r.read_response()
check("Connection: close → 応答の後で閉じる", st == 200 and h.get("connection") == "close" and r.closed())
s.close()
s, r = connect()
t0 = time.monotonic()
closed = r.closed(timeout=5)
check("何も送らない接続は、期限（2 秒）で黙って閉じる", closed and 1.5 < time.monotonic() - t0 < 4.0 and r.buf == b"", f"{time.monotonic() - t0:.2f} 秒")
s.close()

print("--- CGI")
st, _, body = get("/cgi-bin/echo.py?x=1")
check("GET: 環境変数を渡し、スクリプトのディレクトリで動かす",
      st == 200 and b"REQUEST_METHOD=GET" in body and b"QUERY_STRING=x=1" in body and b"GATEWAY_INTERFACE=CGI/1.1" in body and b"CWD=cgi-bin" in body,
      repr(body[:200]))
st, _, body = request(b"POST /cgi-bin/echo.py HTTP/1.1\r\nHost: a.test\r\nContent-Length: 7\r\n\r\npayload")
check("POST: 本文を標準入力に渡す", st == 200 and b"BODY=payload" in body and b"CONTENT_LENGTH=7" in body)
st, _, body = get("/cgi-bin/status.py")
check("Status ヘッダ → 応答の状態", st == 404 and b"no such thing" in body)
st, _, _ = get("/cgi-bin/bad.py")
check("ヘッダの終わりがない → 502", st == 502)
st, _, body = get("/cgi-bin/big.py")
check("1 MiB の出力", st == 200 and body == b"x" * (1024 * 1024))
t0 = time.monotonic()
st, _, _ = get("/cgi-bin/loop.py")
elapsed = time.monotonic() - t0
time.sleep(0.5)
check("終わらない CGI → 期限で 504、子は残らない", st == 504 and 1.5 < elapsed < 5 and children_of(PID) == [], f"{elapsed:.2f} 秒、子 {children_of(PID)}")

print("--- 遅い相手と多くの相手")
with open(f"{SITE}/www/big.bin", "rb") as f:
    big_hash = hashlib.sha256(f.read()).hexdigest()
st, _, body = get("/big.bin")
check("8 MiB のファイル", st == 200 and hashlib.sha256(body).hexdigest() == big_hash)

# 受け取りの遅い相手: 8 MiB を要求して、少しずつしか読まない。その間もほかの相手はすぐ応答を受け取る
slow, _ = connect()
slow.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
slow.sendall(b"GET /big.bin HTTP/1.1\r\nHost: a.test\r\n\r\n")
slow.recv(4096)
time.sleep(0.3)
t0 = time.monotonic()
st, _, _ = get("/hello.txt")
check("8 MiB を遅い相手に送っている間も、ほかの相手は 0.5 秒以内", st == 200 and time.monotonic() - t0 < 0.5, f"{time.monotonic() - t0:.3f} 秒")
with open(f"/proc/{PID}/status") as f:
    rss_kib = next(int(l.split()[1]) for l in f if l.startswith("VmRSS:"))
slow.close()

# slowloris 型: 要求の途中から、1 バイトずつ 0.25 秒おきに送り続ける
s, r = connect()
s.sendall(b"GET / HTTP/1.1\r\nX-Slow: ")
result = {}


def drip():
    t0 = time.monotonic()
    try:
        while time.monotonic() - t0 < 6:
            s.sendall(b"a")
            time.sleep(0.25)
    except OSError:
        pass


dripper = threading.Thread(target=drip)
dripper.start()
time.sleep(0.5)
t0 = time.monotonic()
st, _, _ = get("/hello.txt")
other_ms = time.monotonic() - t0
t1 = time.monotonic()
try:
    st408, h408, _ = r.read_response()
except (EOFError, ConnectionResetError):
    st408, h408 = None, {}
waited = time.monotonic() - t1 + 0.5
dripper.join()
s.close()
check("slowloris 型がいても、ほかの相手は 0.5 秒以内", st == 200 and other_ms < 0.5, f"{other_ms:.3f} 秒")
check("slowloris 型は、送り続けても期限（2 秒）で 408 と close", st408 == 408 and h408.get("connection") == "close" and waited < 3.5,
      f"(状態 {st408}、{waited:.2f} 秒)")

# 200 の同時接続
socks = []
for _ in range(200):
    c, rd = connect()
    socks.append((c, rd))
for c, _ in socks:
    c.sendall(b"GET /hello.txt HTTP/1.1\r\nHost: a.test\r\n\r\n")
ok = 0
for c, rd in socks:
    try:
        if rd.read_response()[2] == b"hello\n":
            ok += 1
    except (EOFError, OSError):
        pass
threads = threads_of(PID)
for c, _ in socks:
    c.close()
check("200 の同時接続に全部応答、スレッドは 1 つのまま", ok == 200 and threads == 1, f"(応答 {ok}、スレッド {threads})")
print(f"  （観測: 遅い相手に 8 MiB を送っている途中の RSS {rss_kib} KiB）")

print(f"p12-webserv server: {passed}/{passed + failed} cases passed")
sys.exit(0 if failed == 0 else 1)
