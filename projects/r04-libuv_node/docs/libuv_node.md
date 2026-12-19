# libuv と Node.js（r04）

JavaScript の `fs.readFile`・`http.createServer` が、C++ のバインディングと libuv を通って、システムコールになるまでを辿ります。

- 版: **Node.js v22.24.0**、その中の **libuv 1.51.0**（`deps/uv`）。行番号は、この版のものです。
- 観測: 手元の `node:22-slim` から写した同じ版の node を、`lab` のコンテナで `strace` と一緒に動かした（`examples/run_observe.sh`）。

## 読む順番

```
  0 docs/libuv_node.md（この資料）
  1 examples/observe.js と run_observe.sh（観測）
  前提: p26（epoll のイベントループの自作）、p25（スレッドプール。libuv 1.48 の threadpool.c を読んだ）、
        r01 の epoll.md（カーネル側）、r03 の go_runtime.md（Go の netpoller と比べる）
```

## 1. 全体の形

```
  JavaScript（lib/*.js）         fs.readFile、http.createServer、process.nextTick
        │ internalBinding('fs') など
  C++（src/*.cc）                node_file.cc、tcp_wrap.cc、stream_wrap.cc、node_http_parser.cc
        │ uv_fs_open、uv_listen、uv_read_start …
  libuv（deps/uv/src）           イベントループ（uv_run）、epoll、スレッドプール
        │
  カーネル                        epoll_pwait、accept4、openat、read …
  ────────────────────────────────────────────────────────────────────
  V8（JS の実行）は、C++ から呼ばれる。JS の関数を呼び戻すのは MakeCallback
```

| 部品 | 言語 | 役割 |
|---|---|---|
| `lib/` | JavaScript | 公開の API。引数の確かめ、状態（ストリームなど）の管理 |
| `src/` | C++ | JS と libuv の橋渡し（バインディング）。V8 の値と C の値の変換 |
| `deps/uv` | C | OS の違いを隠すイベントループとスレッドプール（Node.js の外でも使われる） |
| `deps/llhttp` | C（生成された） | HTTP の解析器【未確認: llhttp のソースは読んでいない】 |

**ループを回す所**: `src/api/embed_helpers.cc:22` `SpinEventLoopInternal` の 41 行 `uv_run(env->event_loop(), UV_RUN_DEFAULT)`。

## 2. イベントループの 1 周（`deps/uv/src/unix/core.c:427` `uv_run`）

```
  uv_run に入る
    └ 438〜441: 最初に 1 回だけ timers（後方互換のため。コメント）
  ┌──────────────────────────────────────────────────────────────────────┐
  │ 446 pending   前の周に先送りした完了の呼び戻し（書き込みの完了など）     │
  │ 447 idle      （Node はあまり使わない）                                  │
  │ 448 prepare                                                              │
  │ 451 待つ時間を決める: 一番近いタイマーまで（無ければ無限、すぐの仕事があれば 0） │
  │ 453 poll      uv__io_poll（linux.c:1350）→ epoll_pwait（1447 行）で待つ      │
  │               準備のできた fd の呼び戻しを呼ぶ（ソケットの読み書き、accept、     │
  │               スレッドプールの完了の知らせ = uv_async の fd）                   │
  │ 456〜457 pending を最大 8 回（ループを飢えさせないため。コメント）            │
  │ 464 check     setImmediate の呼び戻し                                      │
  │ 465 closing   close の呼び戻し                                              │
  │ 467 timers    期限の来た setTimeout・setInterval                           │
  │ 468 まだ生きている handle・req があれば、次の周へ                           │
  └──────────────────────────────────────────────────────────────────────┘
  JS の呼び戻しが 1 つ終わるたびに: nextTick の列 → マイクロタスク（Promise）を空にする（5 節）
```

- **timers の位置**: libuv 1.51 は、最初の 1 回の後、timers を **poll の後**に回します（434〜437 行のコメント:「そうしないと、timers は 1 回だけ動けばよく、それは概念上のループの順を保つために poll の後で行うべき」）。Node.js の文書でよく見る「timers が 1 周の最初」の図とは並びが違いますが、周の切れ目の取り方の違いで、動く順は同じです【推測】。
- **epoll はレベルトリガー**: `linux.c:1416〜1417` で、見張る種類（`pevents`）をそのまま `epoll_ctl` に渡し、`EPOLLET` を足しません。r03 の Go の netpoller（`EPOLLET`）と違います。
- **タイマーは最小ヒープ**: `timer.c:68` `uv_timer_start` → 89 行 `heap_insert`、165 行 `uv__run_timers`。p26 と同じ形です。

## 3. `fs.readFile` の経路（完了の条件 1）

| 段 | ファイル:行 | 何をするか |
|---|---|---|
| JS | `lib/fs.js:361` `readFile` | `ReadFileContext` を作り、386 行 `binding.open(path, flags, 0o666, req)`。`req.oncomplete = readFileAfterOpen` |
| JS | `lib/fs.js:306` | 開けたら `binding.fstat(fd, false, req)`（大きさを知る） |
| JS | `lib/fs.js:309` `readFileAfterStat` | 大きさの buffer を用意し（2 GiB 未満、320 行）、336 行 `context.read()` |
| JS | `lib/internal/fs/read/context.js:85` `read` | 大きさが分かっていれば 512 KiB ずつ（`kReadFileBufferLength`、`internal/fs/utils.js:143`）、分からなければ 64 KiB ずつ。位置は −1（今の位置から） |
| C++ | `src/node_file.cc:2069` `Open` | 2093 行 `AsyncCall(…, AfterInteger, uv_fs_open, …)` |
| C++ | `src/node_file.cc:2518` `Read` | 2556 行 `AsyncCall(…, AfterInteger, uv_fs_read, …)` |
| C++ | `src/node_file-inl.h:322` | `req_wrap->Dispatch(fn, …, after)`: libuv の関数を呼ぶ |
| libuv | `deps/uv/src/unix/fs.c:2016` `uv_fs_read` | 2044 行: io_uring で出せなければ（4 節）、`POST` → `uv__work_submit`（スレッドプールへ） |
| libuv | `deps/uv/src/threadpool.c:266` `uv__work_submit` | 仕事の列に入れ、待っているスレッドを起こす。スレッドは 57 行 `worker` で `uv__fs_work` を動かす |
| libuv（スレッド） | `fs.c:510` `uv__fs_read` | 528〜530 行: 位置が負なら `read(fd, …)`、そうでなければ `pread` |
| libuv（スレッド） | `threadpool.c:129` | 終わったら `uv_async_send(&w->loop->wq_async)`: ループに知らせる（fd に書く） |
| libuv（ループ） | `threadpool.c:309` `uv__work_done` | poll の段で知らせを受け、完了の呼び戻し（`uv__fs_done` → Node の `AfterInteger`）を呼ぶ |
| C++ | `src/node_file.cc:812` `AfterInteger` → 710 行 `FSReqCallback::Resolve` | `MakeCallback(oncomplete, [null, result])`: JS の `readFileAfterOpen` などを呼ぶ |

**観測**（`run_observe.sh` の 2 節。1 MiB のファイルを `fs.readFile`）【観測】:

```
readfile: 1048576 bytes, main pid 54
[tid 61] openat(…"/tmp/…/data.bin", O_RDONLY|O_CLOEXEC) = 17
[tid 62] statx(17</tmp/…/data.bin>, "", …)
[tid 63] read(17</tmp/…/data.bin>, …)
[tid 64] read(17</tmp/…/data.bin>, …)
[tid 61] close(17</tmp/…/data.bin>) = 0
メインのスレッドの epoll の待ち: 12 回
```

- ファイルの操作は、全部メインではないスレッド（TID 61〜64 の 4 本）でした。スレッドプールの既定の 4 本（`threadpool.c:39` `default_threads[4]`）と合います。
- 1 MiB を 512 KiB ずつ、2 回の `read` で読みました。位置が −1 なので `pread` ではなく `read` です（`fs.c:528〜530`）。
- その間、メインのスレッドは `epoll_pwait` で待ち、完了の知らせを受けて JS を呼びました。

## 4. スレッドプールと io_uring

- **スレッドプール**: 既定は 4 本、`UV_THREADPOOL_SIZE` で 1〜1024 本（`threadpool.c:194` `init_threads`、30 行 `MAX_THREADPOOL_SIZE 1024`）。最初の仕事のときに作ります【推測: 遅れて作ることの行は確かめていない】。
- **ファイルの io_uring**: `linux.c:458` `uv__use_io_uring` は、SQPOLL の io_uring（ファイルの操作用）を、環境変数 `UV_USE_IO_URING` が 1 以上のときだけ使います。既定ではスレッドプールです。コメント:「SQPOLL はいろいろと不具合が多い」「古いカーネルでは SQPOLL のスレッドが CPU を 100% 使う」。
- **epoll の登録をまとめる io_uring**: SQPOLL でない io_uring（256 の大きさ、654 行 `uv__iou_init`）は、使えれば常に使います。
- 【観測】コンテナの中では、`io_uring_setup` が `EPERM` で失敗しました（`strace`）。カーネルの `io_uring_disabled` は 0 で、コンテナには seccomp のフィルターがかかっていました（`Seccomp: 2`）。【推測】Docker の既定の seccomp の設定が、io_uring を断っています。libuv は、ふつうの `epoll_ctl` で動きました（3 節の HTTP で `io_uring_enter` は 0 回）。

## 5. `process.nextTick` とマイクロタスク

| 段 | ファイル:行 | 何をするか |
|---|---|---|
| 頼む | `lib/internal/process/task_queues.js:111` `nextTick` | 142 行 `queue.push(tickObject)`、130 行 `setHasTickScheduled(true)` |
| 空にする | 同 71 行 `processTicksAndRejections` | nextTick の列を全部動かし、103 行 `runMicrotasks()`（V8 の Promise の列）。104 行: どちらかが空でなくなっている限り繰り返す |
| 呼ぶ時点 | （C++ の `MakeCallback` の後など） | JS の呼び戻しが 1 つ終わり、C++ に戻る所で、nextTick とマイクロタスクを空にする【推測: `InternalCallbackScope` の行は確かめていない】 |
| タイマーの中 | `lib/internal/timers.js:526` `listOnTimeout` | 547 行 `runNextTicks()`: 1 つのタイマーの呼び戻しごとに空にする |

**観測**（`run_observe.sh` の 1 節。同じ場所で 4 種類の「後で」を頼む。3 回）【観測】:

| 頼んだ場所 | 1 回目 | 2 回目 | 3 回目 |
|---|---|---|---|
| main の中 | nextTick → Promise → **setImmediate → setTimeout** | nextTick → Promise → **setTimeout → setImmediate** | 2 回目と同じ |
| `fs.readFile` の完了の中 | nextTick → Promise → setImmediate → setTimeout | 同じ | 同じ |

- **nextTick は Promise より先**: nextTick の列を全部動かしてから、マイクロタスクを動かすため（`processTicksAndRejections`）。
- **main の中の setTimeout と setImmediate は、実行ごとに変わる**: ループに入った最初の timers（`core.c:438〜441`）の時点で 1 ms が過ぎていれば setTimeout が先、過ぎていなければ check の段の setImmediate が先です【推測】。Node.js の文書も、この順は決まらないと書いています【未確認: 文書は読んでいない】。
- **I/O の完了の中では、setImmediate が必ず先**: 完了の呼び戻しは poll の段で動くので、次は check の段（setImmediate）、その後が timers です（2 節の図）。

## 6. `http.createServer` の経路（完了の条件 2）

**待ち受け**:

| 段 | ファイル:行 | 何をするか |
|---|---|---|
| JS | `lib/_http_server.js:558` `Server` | `net.Server` を継承。'connection' に `connectionListener`（691 行）をつなぐ |
| JS | `lib/net.js:1889` `setupListenHandle` | 1831 行 `createServerHandle` → 1860 行 `new TCP(TCPConstants.SERVER)`（C++ の `TCPWrap`）。1932 行 `this._handle.onconnection = onconnection`、1938 行 `this._handle.listen(backlog)` |
| C++ | `src/tcp_wrap.cc:281` `TCPWrap::Listen` | 288 行 `uv_listen(…, OnConnection)` |
| libuv | `deps/uv/src/unix/tcp.c:421` `uv__tcp_listen` | 440 行 `listen(fd, backlog)`、448 行 `uv__io_start(…, POLLIN)`（epoll に登録） |

**接続を受け付ける**:

| 段 | ファイル:行 | 何をするか |
|---|---|---|
| libuv | `deps/uv/src/unix/stream.c:508` `uv__server_io` | poll の段で、listen の fd が読めると呼ばれる。519 行 `uv__accept`（`accept4`）、528 行 `connection_cb` |
| C++ | `src/connection_wrap.cc:33` `OnConnection` | 新しい `TCPWrap` を作って 63 行 `uv_accept`、73 行で JS の `onconnection` を呼ぶ |
| JS | `lib/net.js:2236` `onconnection` | `Socket` を作り、2303 行 `self.emit('connection', socket)` |
| JS | `lib/_http_server.js:697` `connectionListenerInternal` | 711 行 HTTP の解析器を借り、780 行 `parser.consume(socket._handle)` |

**データを読む**:

| 段 | ファイル:行 | 何をするか |
|---|---|---|
| C++ | `src/stream_wrap.cc:203` `ReadStart` | 204 行 `uv_read_start` |
| libuv | `stream.c:1189` `uv__stream_io` → 1025 行 `uv__read` | 1064 行 `read(fd, …)` |
| C++ | `stream_wrap.cc:255` `OnUvRead` | 読めた buffer を、ストリームの聞き手（listener）に渡す |
| C++ | `src/node_http_parser.cc:723` `Consume` | 729 行 `stream->PushStreamListener(this)`: **解析器を、ソケットの聞き手として直接つなぐ** |
| C++ | `node_http_parser.cc:775` `OnStreamRead` | 796 行 `Execute` → 838 行 `llhttp_execute`。見出しが揃うと JS の呼び戻し |
| JS | `lib/_http_server.js:1080` `parserOnIncoming` | 1187 行 `server.emit('request', req, res)` |

- `parser.consume` のおかげで、受け取ったバイトは JS の `'data'` イベントを通らず、C++ の中で解析されます（780 行の上のコメント:「data・readable の聞き手が付いたら consume をやめる」）。

**観測**（`run_observe.sh` の 3 節）【観測】:

```
http: status 200, main pid 78
[main] socket(AF_INET, SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK, IPPROTO_IP) = 18
[main] bind(18, {… sin_port=htons(0), sin_addr=inet_addr("127.0.0.1")}, 16) = 0
[main] listen(18, 511)                   = 0
[main] socket(AF_INET, SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK, IPPROTO_IP) = 19
[main] connect(19, {… 127.0.0.1 …}, 16) = -1 EINPROGRESS
[main] accept4(18, NULL, NULL, SOCK_CLOEXEC|SOCK_NONBLOCK) = 20
epoll_ctl: 16 回、io_uring_enter: 0 回、メインのスレッドの epoll の待ち: 6 回
メイン以外のスレッドのネットワークのシステムコール: 0 行
```

- ネットワークは、全部メインのスレッドで、ノンブロッキング（`SOCK_NONBLOCK`）の fd と epoll で扱います。スレッドプールは使いません（3 節のファイルと違う）。
- `listen` の backlog は 511（Node の既定【推測: 行は確かめていない】）。

## 7. 背圧

`lib/internal/streams/writable.js:548` `writeOrBuffer`:

- 576 行 `const ret = state.length < state.highWaterMark || state.length === 0;`: たまった量が `highWaterMark` 以上なら、`write()` は false を返す。
- 579 行 `kNeedDrain` の印を付け、たまった分が書き終わったら 705 行 `emit('drain')`。
- **約束**: false が返ったら、書く側は `'drain'` まで書くのを止める。守らないと、Node の中に際限なくたまる（`write()` は断らない）。

**観測**（`run_observe.sh` の 4 節。受け側が読まないソケットに、16 KiB ずつ書き続ける）【観測】:

```
backpressure: writableHighWaterMark=65536 write() returned false after 165 calls (2703360 bytes handed to write), writableLength=65536
```

- v22 のソケットの `highWaterMark` は 64 KiB でした。
- 約 2.6 MB は、カーネル（送り側の送信の buffer と、受け側の受信の buffer）が受け取りました。それが埋まった後、Node の中に 64 KiB たまった時点で `write()` が false を返しました。
- p26 の自作は、64 KiB で読むのを止め、16 KiB で再開しました（読む側の背圧）。Node は、書く側に false を返して止めさせます（書く側の背圧）。

## 8. p26 の自作のループとの差

| 項目 | p26（自作、C） | libuv 1.51.0 | 差の理由 |
|---|---|---|---|
| 待ち方 | epoll、レベルトリガー | epoll、レベルトリガー（`linux.c:1416〜1417`） | 同じ |
| タイマー | 最小ヒープ | 最小ヒープ（`timer.c:89`） | 同じ |
| 段 | fd とタイマーだけ | pending・idle・prepare・poll・check・closing・timers | `setImmediate`（check）や close の呼び戻しの順を約束するため |
| ファイル | 扱わない（epoll はふつうのファイルを待てない） | スレッドプールで、ブロックする読み書きを肩代わり | ふつうのファイルは、epoll では常に「準備できた」になり、ノンブロッキングにできない【簡略化】 |
| スレッド | 1 本 | ループは 1 本＋スレッドプール 4 本（＋ Node の内部のスレッド） | |
| 完了の知らせ | — | `uv_async_send`（fd に書いて、ループを起こす） | 別のスレッドから、ループを安全に起こすため |
| シグナル | signalfd | （このファイルでは読んでいない） | |
| 背圧 | 読む側を止める（64 KiB／16 KiB） | 書く側に false を返す（`highWaterMark`） | ストリームの API の約束 |
| io_uring | なし | 使えれば、epoll の登録をまとめる。ファイルは環境変数で | カーネルの版と安全性（seccomp）の差に対応 |

## 9. なぜこの形か・トレードオフ

- **ファイルはスレッドプール**: Linux のふつうのファイルは、epoll でノンブロッキングに扱えません。スレッドで肩代わりすると、ループは止まりません。代わりに、スレッドの数（既定 4 本）が上限になり、遅いディスクや DNS の解決（`getaddrinfo` もプールを使う【推測】）が詰まると、ほかのファイルの操作も待たされます。
- **ネットワークはループ**: ソケットはノンブロッキングにできるので、1 本のスレッドで多数を扱えます（p26 と同じ）。
- **nextTick とマイクロタスクを、呼び戻しごとに空にする**: 「今の処理のすぐ後」を約束できます。代わりに、nextTick を足し続けると、ループの次の段に進めず、I/O が飢えます。
- **io_uring を慎重に使う**: 速さの見込みはあるが、カーネルの版ごとの不具合や、コンテナの seccomp で断られることがあります（観測）。そのため、ファイルの用途は既定で切り、使えないときは epoll に戻ります。

## 確かめていないこと

- v22 と、今の Active LTS の v26（libuv 1.52.1）の差。
- スレッドプールのスレッドを、最初の仕事のときに作ること（`uv_once` で `init_threads` を呼ぶ行）。
- JS の呼び戻しの後に nextTick とマイクロタスクを空にする C++ の行（`InternalCallbackScope`）。
- `listen` の backlog 511 の出どころ。
- Docker の既定の seccomp の設定に、io_uring を断る規則があること（strace で `EPERM` を見ただけ）。
- llhttp の中身。
- Node の内部のスレッドが、それぞれ epoll を作る理由（strace で、メイン以外の 2 つのスレッドの `epoll_create1` を見た）。

## 参考

- Node.js v22.24.0: `lib/fs.js`、`lib/internal/fs/read/context.js`、`lib/internal/fs/utils.js`、`lib/net.js`、`lib/_http_server.js`、`lib/internal/process/task_queues.js`、`lib/internal/timers.js`、`lib/internal/streams/writable.js`、`src/node_file.cc`・`node_file-inl.h`、`src/tcp_wrap.cc`、`src/connection_wrap.cc`、`src/stream_wrap.cc`、`src/node_http_parser.cc`、`src/api/embed_helpers.cc`
- libuv 1.51.0: `src/unix/core.c`、`src/unix/linux.c`、`src/unix/fs.c`、`src/unix/tcp.c`、`src/unix/stream.c`、`src/threadpool.c`、`src/timer.c`
