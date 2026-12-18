# p26-event_loop: イベントループ

元のカリキュラムのモジュール 03 を、projects の形（仕様 → 前提の資料 → 解答を読む）に移した課題（2026-12-18 の学習者の指示。`projects/README.md`）。

**状態: 解答あり**（入門: `docs/loop_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開する（エージェントが書く、各行のコメント付き）。

## 目的

epoll で多数のソケットを 1 つのスレッドで扱う。ノンブロッキング I/O、タイマー（最小ヒープ）、書き込みの待ち合わせ、背圧を持つ小さなイベントループを作り、p12-webserv の土台にする。

## 前提と言語

- 前提: p25（背圧）、p23（シグナルを fd で受ける）、02-1
- 言語: C（C の標準ライブラリと Linux の epoll・signalfd・accept4）

## 仕様

`include/event_loop.h` の約束（変更しない）: `loop_create`・`loop_watch`（読み・書きの見張り、0 で一時停止）・`loop_unwatch`・`loop_add_timer`・`loop_cancel_timer`・`loop_run`・`loop_stop`・`loop_now`・`loop_destroy`。

`echo_server <port> [idle_ms]`（ループの上に作る）:

- 受け取ったバイトをそのまま送り返す。1 つのスレッドで全部の接続を扱う
- 起動したら `listening <port>` を書く（port 0 ならカーネルが選んだ番号）
- 送り返す待ちが 64 KiB 以上なら読むのを止め、16 KiB 未満で再開する（背圧）
- 書きは、送り残しがあるときだけ見張る
- idle_ms（既定 10000）何も来ない接続は閉じる
- SIGTERM・SIGINT で全部を片付けて 0 で終わる（signalfd）

## 完了条件

- `make test` がすべて通る
- 下の問いに答えられる

## テスト

`tests/run_tests.sh`:

- ループの単体テスト（`tests/test_loop.c`、10 項目）: タイマーの順番と精度、同じ時刻は足した順、取り消し、delay 0 の足し直し、足し続けるタイマーがあっても fd の知らせが届く、pipe の読み書き、レベルトリガ、events 0 なら HUP でも呼ばれない、loop_stop、unwatch の誤り
- エコーサーバー（`tests/clients.py`）: 短いもの・1 MiB、1 万の同時接続、スレッドは 1 つのまま、遅い相手がいてもほかはすぐ返る、詰まっている間も CPU を使わない、遅い相手は全部は送れない（背圧）、何も来ない間 CPU を使わない、idle で閉じる、SIGTERM で片付けて 0（ASan のリーク検出）

`make validate` はスターターで失敗することを、`tests/mutants.sh` は解答にわざと誤りを入れた 4 つの版がそれぞれ失敗することを確かめる。

## 説明できるか

1. ノンブロッキングのソケットで read が EAGAIN を返すのはどんなときか
2. レベルトリガとエッジトリガで、読み残しがあるときの動作はどう違うか（`docs/loop_basics.md` 3 節の観測）
3. 書きの見張りを、いつも付けておくと何が起きるか
4. サーバーが読むのを止めると、なぜ相手の送信が止まるのか（背圧が TCP を通って伝わる）
5. コールバックの中で sleep や重い計算をすると、何が起きるか
6. 1 回の epoll_wait の知らせを処理する間に、fd が閉じられて番号が使い直されると、何が困るか。どう防ぐか

## 発展

- エッジトリガで書き直す（EAGAIN まで読み切る・書き切る）
- タイマーの取り消しを O(log n) にする（ヒープの中の位置を覚える）、またはタイマーホイールにする
- 書き込みを writev でまとめる

## 参考

- man: `epoll(7)`、`epoll_ctl(2)`、`accept4(2)`、`signalfd(2)`
- Redis 7.2.4 の `src/ae.c`・`src/ae_epoll.c`
