# p12-webserv: HTTP/1.1 サーバー

42 の webserv を参考に、独自に設計した課題です（`docs/42_MAPPING.md`）。

**状態: 解答あり**（入門: `docs/webserv_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開します（エージェントが書きます。各行にコメントを付けます）。

## 目的

次のものを、1 つのスレッドの 1 つのイベントループ（p26）の上に組み立てます。

- ノンブロッキングのソケット
- HTTP/1.1 のメッセージの解析（少しずつ届くバイトから）
- Keep-Alive とパイプライン
- タイムアウト
- CGI の子プロセスとの pipe

03 のイベントループと 04 の TCP（p29）を、実際に使うサーバーの形で結び付けます。

## 前提と言語

- 前提: p26（イベントループ。`src/event_loop.c` をそのまま使う）、p29（TCP）、p07（pipe と fork・exec）、p28（C++ の所有権）
- 言語: C++20。使えるのは、C++ の標準ライブラリと Linux のシステムコール（epoll・signalfd・accept4・pipe2・fork・execve）だけです。

## 仕様

### 起動

`webserv <設定ファイル>`

- 設定の誤りがあれば、`config: line <行>: <理由>` を標準エラーに書き、1 で終わります。
- 起動したら、設定に出てきた順に、ポートごとに `listening <port>` を標準出力に書きます。
- SIGTERM・SIGINT で、全部を片付けて 0 で終わります。

### 設定ファイル（`include/config.hpp` が約束）

```
# コメント
timeout_ms 5000;                      # 最上位。省略時 10000
server {
  listen 8080;                        # 必須。同じポートの server は、Host で選び分ける（仮想ホスト）
  server_name a.test;                 # 省略可。Host に一致する server がなければ、そのポートの最初の server
  client_max_body_size 1048576;       # 省略時 1 MiB
  error_page 404 errors/404.html;     # 何度でも書ける
  location / {                        # 接頭辞。「/」の区切りで一致し、一番長いものを選ぶ
    methods GET POST DELETE;          # 省略時 GET
    root www;                         # ファイル = root + （パスから location の接頭辞を除いた残り）
    index index.html;
    autoindex on;                     # 省略時 off
    upload_store uploads;             # POST の本文を、ここにファイルとして置く
    cgi .py /usr/bin/python3;         # この拡張子のファイルは、CGI として実行する
    return 301 /new/;                 # 転送（ほかの指示より先に効く）
  }
}
```

- ファイルの場所（root・error_page・upload_store）は、設定ファイルのあるディレクトリから見た相対の場所です。
- location の一致は、区切りの位置で判定します。たとえば `/upload` は `/upload` と `/upload/a` には一致しますが、`/uploads` には一致しません。

### 要求の解析（`include/http_parser.hpp` が約束。RFC 9112）

| 入力 | 応答 |
|---|---|
| 要求の行が 8192 バイトを超える | 414 |
| ヘッダ全体が 16384 バイトを超える | 431 |
| 要求の行の形が違う。target が `/` で始まらない | 400 |
| `HTTP/1.0`・`HTTP/1.1` 以外の版 | 505 |
| ヘッダの名前と `:` の間に空白がある。行の折り返し（obs-fold） | 400 |
| HTTP/1.1 で Host がない、または 2 つ以上ある | 400 |
| Content-Length と Transfer-Encoding が両方ある（要求の密輸を防ぐ） | 400 |
| Content-Length の値が不正、または値の違うものが 2 つ以上ある | 400 |
| `chunked` 以外の Transfer-Encoding | 501 |
| 本文が client_max_body_size を超える（chunked も含む） | 413 |

- 行の終わりは CRLF ですが、LF だけでも受け付けます（RFC 9112 2.2 が許している）。
- ヘッダの名前は、大文字・小文字を区別しません。
- chunked の拡張と trailer は読み飛ばします。

### 応答

- メソッドは GET・POST・DELETE です。
  - ほかの正しい形のメソッドは 501 を返します。
  - location が許していないメソッドは 405 を返し、`Allow` を付けます。
- パスは、%xx を戻してから、`..` の区切りを含むものを 400 にします（root の外のファイルを読ませない）。
- GET:
  - ファイルは 200 で返します。大きいファイルも、少しずつ送ります（全部をメモリに読まない）。
  - ディレクトリで、末尾に `/` がなければ 301 を返します。
  - ディレクトリに index があれば、それを返します。なければ、autoindex が on なら一覧を返し（名前は HTML の特別な文字を逃がす）、off なら 403 を返します。
  - ないものは 404、読めないものは 403 です。
- POST:
  - upload_store があれば、本文を `upload_store/<パスの最後の区切り>` に書き、201 と `Location` を返します。
  - CGI のファイルなら、CGI を実行します。
  - どちらでもなければ 403 です。
- DELETE: ファイルを消して 204 を返します。ないものは 404、ディレクトリは 403 です。
- `return` があれば、その状態と `Location` を返します。
- 誤りの応答では、error_page があればその中身を返し、なければ短い HTML を返します。
- 応答には、いつも `Content-Length` を付けます（chunked の応答は作りません）。

### 接続

- HTTP/1.1 は、既定で接続を使い続けます（Keep-Alive）。
- 次の場合は、応答を送り終えたら閉じます。応答に `Connection: close` を付けます。
  - `Connection: close` の要求
  - HTTP/1.0 の要求
  - 400・408・413・414・431・505 などで、要求の区切りが分からなくなったとき
- 1 回で届いた複数の要求（パイプライン）には、届いた順に応答します。
- 要求を待つ時間が timeout_ms を超えたら、次のようにします。
  - 要求の途中まで届いていれば、408 を返して閉じます（slowloris 型の相手を切る）。
  - 何も届いていなければ、黙って閉じます。
- すべてのソケットと pipe はノンブロッキングで、1 つの epoll で見張ります。1 つの相手が遅くても、ほかの相手は待たされません。
- 普通のファイルの読み書きは、その場で行います。普通のファイルは epoll で見張れないためです（docs 5 節）。

### CGI（RFC 3875 の一部）

- `<インタープリター> <スクリプト>` を、スクリプトのあるディレクトリで実行します。
- 渡す環境変数は次のとおりです。
  - `REQUEST_METHOD`・`QUERY_STRING`・`CONTENT_LENGTH`・`CONTENT_TYPE`
  - `SCRIPT_NAME`・`SCRIPT_FILENAME`・`PATH_INFO`（空）
  - `SERVER_PROTOCOL`・`SERVER_NAME`・`SERVER_PORT`・`GATEWAY_INTERFACE=CGI/1.1`・`REMOTE_ADDR`
  - `HTTP_<ヘッダ名>`
- 本文は標準入力に渡し、標準出力を読みます。
  - pipe も、イベントループで見張ります。
  - 子の出力の頭（空行まで）のうち、`Status:` は応答の状態になり、それ以外はヘッダとして渡します。
  - 空行がない出力は 502 にします。
- timeout_ms を超えたら、子を SIGKILL して 504 を返します。
- 終わった子は、SIGCHLD（signalfd）で回収します。

## 完了条件

- `make test` がすべて通ること。
- 下の問いに答えられること。

## テスト

`tests/run_tests.sh` は、次の 2 つを動かします。

- 単体テスト（`tests/test_units.cpp`）
  - 要求の解析: 1 バイトずつ渡しても同じ結果になる、パイプラインで食べたバイト数、chunked の拡張と trailer、上の表の誤り
  - 設定: 誤りの行の番号
  - location の一致の区切り
  - パスの %xx を戻すことと、`..` の拒否
- サーバーのテスト（`tests/clients.py`）: 上の仕様の各項目
  - 1 つの接続で、パイプラインの 3 つの要求に順番どおりに応答する
  - slowloris 型の相手がいても、ほかの相手はすぐに応答を受け取り、遅い相手には 408 を返す
  - 200 の同時接続でも、スレッドは 1 つのまま
  - 8 MiB のファイルを、受け取りの遅い相手に送る間も、ほかの相手はすぐに応答を受け取る
  - CGI の無限ループは 504 になり、子が残らない
  - SIGTERM で 0 で終わり、ASan のリークの報告がない

`make validate` は、スターターでテストが失敗することを確かめます。`tests/mutants.sh` は、解答にわざと誤りを入れた版が、それぞれ失敗することを確かめます。

## 説明できるか

1. 1 つのクライアントの read が止まると、なぜ全体が止まるか。ノンブロッキングと epoll で、それをどう防ぐか
2. Keep-Alive のとき、次の要求の始まりをどう見つけるか（Content-Length と chunked）。両方があると何が危ないか（要求の密輸）
3. 大きいファイルを送るとき、なぜ全部をメモリに読まないのか。送る速さは何が決めるか（背圧）
4. CGI の子との pipe を、どうイベントループに入れるか。子が止まらないとき、どう片付けるか
5. slowloris 型の相手を、どう見分けて切るか。タイマーを、いつ付け、いつ付け直すか
6. `..` の拒否を、%xx を戻す前にすると何が起きるか

## 発展

- 応答の chunked、Range（206）、HEAD
- 大きいファイルを sendfile で送る（docs 6 節で、回数を比べた）
- ファイルの読み書きを、スレッドプール（p25）に任せる（nginx の `aio threads` と同じ考え方）
- multipart/form-data のアップロード

## 参考

- RFC 9112（HTTP/1.1 のメッセージの形）、RFC 9110（意味）、RFC 3875（CGI）
- man: `epoll(7)`、`signalfd(2)`、`pipe2(2)`、`sendfile(2)`
- nginx 1.26 の `src/http/ngx_http_parse.c`（`ngx_http_parse_chunked`）
