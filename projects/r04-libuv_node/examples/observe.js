// observe.js: Node.js と libuv の振る舞いを観測する小さなプログラム（r04）。
//
// 読む順番
//   前: docs/libuv_node.md（1 周の段、2 つの API の経路、nextTick とマイクロタスク、背圧）
//   使われる: examples/run_observe.sh（strace と一緒に、各サブコマンドを動かす）
//
// サブコマンド:
//   order         nextTick・Promise・setImmediate・setTimeout(0) の動く順（main の中と、I/O の完了の中）
//   readfile F    fs.readFile で F を 1 回読む（strace で、どのスレッドが pread するかを見る）
//   http          127.0.0.1 の空いた番号で HTTP のサーバーを立て、同じプロセスから 1 回 GET する
//   backpressure  読まない相手のソケットに書き続け、write() が false を返すまでに何バイト書けたかを見る
'use strict';
const fs = require('node:fs');
const http = require('node:http');
const net = require('node:net');

const [, , cmd, arg] = process.argv;

// order: 同じ場所で 4 種類の「後で」を頼み、動いた順を記録する。
//
//   main の中:        nextTick → Promise（マイクロタスク）→ ループへ → timers か check（どちらが先かは、
//                     ループに入った時点で 1 ms が過ぎたかで変わる【推測】）
//   I/O の完了の中:    poll の段の中にいるので、次は check（setImmediate）→ 次の周の timers（setTimeout）
function order() {
  const seen = [];
  const at = (label) => () => seen.push(label);
  setTimeout(at('main: setTimeout(0)'), 0);
  setImmediate(at('main: setImmediate'));
  Promise.resolve().then(at('main: Promise.then'));
  process.nextTick(at('main: nextTick'));

  fs.readFile(__filename, () => {
    // ここは、スレッドプールの読み込みの完了を、ループの poll の段が受け取って呼んだ所
    setTimeout(at('io: setTimeout(0)'), 0);
    setImmediate(at('io: setImmediate'));
    Promise.resolve().then(at('io: Promise.then'));
    process.nextTick(at('io: nextTick'));
    setTimeout(() => console.log(seen.join('\n')), 20);
  });
}

// readfile: 1 回だけ読む。strace の出力で、pread64 を呼んだスレッドの TID がメインの TID と違うことを見る
function readfile(file) {
  fs.readFile(file, (err, data) => {
    if (err) throw err;
    console.log(`readfile: ${data.length} bytes, main pid ${process.pid}`);
  });
}

// http: listen → 自分に GET → 応答を受け取って閉じる
function httpOnce() {
  const server = http.createServer((req, res) => {
    res.end('hello\n'); // 'request' イベント（_http_server.js の parserOnIncoming → emit('request')）
  });
  server.listen(0, '127.0.0.1', () => {
    const { port } = server.address();
    http.get({ host: '127.0.0.1', port, agent: false }, (res) => {
      res.resume();
      res.on('end', () => {
        console.log(`http: status ${res.statusCode}, main pid ${process.pid}`);
        server.close();
      });
    });
  });
}

// backpressure: 相手（受け側）が読まないので、カーネルの送信・受信の buffer が埋まった後は、
// Node のユーザー空間の buffer（writableLength）にたまる。highWaterMark を超えた write() は false を返す
function backpressure() {
  const server = net.createServer((sock) => {
    sock.pause(); // 受け側は読まない
  });
  server.listen(0, '127.0.0.1', () => {
    const client = net.connect(server.address().port, '127.0.0.1', () => {
      const chunk = Buffer.alloc(16 * 1024, 0x61);
      let written = 0;
      let calls = 0;
      const pump = () => {
        // write() が false を返すまで書く。返したら、'drain' を待つ（ここでは待たずに結果を表示して終わる）
        while (calls < 100000) {
          calls++;
          written += chunk.length;
          if (!client.write(chunk)) break;
        }
        console.log(`backpressure: writableHighWaterMark=${client.writableHighWaterMark} ` +
          `write() returned false after ${calls} calls (${written} bytes handed to write), ` +
          `writableLength=${client.writableLength}`);
        client.destroy();
        server.close();
      };
      // 1 回目の書き込みで、カーネルの buffer がどれだけ受け取るかは、ループに 1 回戻ってからでないと分からない
      setImmediate(pump);
    });
  });
}

switch (cmd) {
  case 'order': order(); break;
  case 'readfile': readfile(arg); break;
  case 'http': httpOnce(); break;
  case 'backpressure': backpressure(); break;
  default:
    console.error('usage: observe.js order|readfile FILE|http|backpressure');
    process.exit(2);
}
