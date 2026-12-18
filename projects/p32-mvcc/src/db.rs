// 読む順番 2/3
//   前に読む: src/wal.rs
//   次に読む: src/lib.rs、tests/mvcc.rs
//   このファイルが使う: src/wal.rs、std::sync（RwLock・Mutex）
//   このファイルを使う: tests/*.rs、examples/observe.rs
//
// MVCC（multi-version concurrency control）のキーバリューストア。
//
//   版の表（versions）: key → 版の並び（commit の時刻の順）
//     "x" → [(ts 3, "1"), (ts 7, "2"), (ts 9, 削除)]
//
//   トランザクション T を begin した時刻 start_ts = 5 なら、T は「ts ≤ 5 の版のうち一番新しいもの」を読む → "1"
//   （その後に commit された ts 7・9 は見えない。T は、begin した瞬間の写真（スナップショット）を読み続ける）
//
//   書き込みは、commit まで T の手元（writes）に置く。ほかのトランザクションからは見えない。
//   commit で、衝突を確かめ、WAL に書いて（fsync）、新しい版を表に足す。
//
// 分離のレベル（どの衝突を確かめるか）:
//   LastWriterWins: 確かめない。後から commit した方が勝つ（ロスト更新が起きる）
//   Snapshot:       自分が書くキーに、start_ts より後の版があれば abort（先に commit した方が勝つ）。
//                   ロスト更新は防げるが、書き込みスキュー（別々のキーを書く 2 つが、互いの読みを崩す）は防げない
//   Serializable:   さらに、自分が読んだキーに、start_ts より後の版があれば abort（読んだ値が古くなっていた）。
//                   楽観的な並行制御（OCC）の後ろ向きの確かめ。範囲の読み（ファントム）は扱わない
//
// 錠（ロック）:
//   state（RwLock）: 版の表。読む人は短く読み錠、commit は版を足すときだけ短く書き錠
//   commit_lock（Mutex）: commit する人を 1 人ずつにする。WAL の fsync の間も持つ
//   → 読む人は fsync を待たない（「読みは書きを待たない」）。commit どうしは順番になる（グループコミットは発展）

use std::collections::{BTreeMap, HashMap, HashSet};
use std::io;
use std::path::{Path, PathBuf};
use std::sync::{Mutex, RwLock};

use crate::wal::{Commit, Wal};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Level {
    LastWriterWins,
    Snapshot,
    Serializable,
}

#[derive(Debug)]
pub enum Error {
    /// 衝突で abort した（もう一度やり直せば、通るかもしれない）
    Conflict {
        key: Vec<u8>,
    },
    Io(io::Error),
}

impl From<io::Error> for Error {
    fn from(e: io::Error) -> Self {
        Error::Io(e)
    }
}

#[derive(Debug, Clone, Copy)]
pub struct Options {
    /// commit のたびに WAL を fsync するか
    pub sync: bool,
}

#[derive(Debug, Clone)]
struct Version {
    ts: u64,
    value: Option<Vec<u8>>,
}

#[derive(Default)]
struct State {
    versions: HashMap<Vec<u8>, Vec<Version>>,
    /// 最後に表へ足した commit の時刻。begin はこれを start_ts にする
    last_ts: u64,
    /// 動いているトランザクションの start_ts と、その数（古い版を消してよいかの判断に使う）
    active: BTreeMap<u64, usize>,
}

impl State {
    /// key の、ts 以下で一番新しい版
    fn read_at(&self, key: &[u8], ts: u64) -> Option<&Version> {
        self.versions.get(key)?.iter().rev().find(|v| v.ts <= ts)
    }

    /// key の一番新しい版の時刻（なければ 0）
    fn latest_ts(&self, key: &[u8]) -> u64 {
        self.versions
            .get(key)
            .and_then(|vs| vs.last())
            .map_or(0, |v| v.ts)
    }
}

pub struct Db {
    state: RwLock<State>,
    commit_lock: Mutex<Wal>,
    opts: Options,
    path: PathBuf,
}

/// 開いたときに分かったこと
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Recovered {
    pub commits: usize,
    pub truncated_bytes: u64,
}

impl Db {
    /// WAL を開き、全部の commit を当て直して、版の表を作る
    pub fn open(path: impl AsRef<Path>, opts: Options) -> io::Result<(Db, Recovered)> {
        let path = path.as_ref().to_path_buf();
        let (wal, commits, truncated_bytes) = Wal::open(&path)?;
        let mut state = State::default();
        let n = commits.len();
        for c in commits {
            state.install(c);
        }
        let db = Db {
            state: RwLock::new(state),
            commit_lock: Mutex::new(wal),
            opts,
            path,
        };
        Ok((
            db,
            Recovered {
                commits: n,
                truncated_bytes,
            },
        ))
    }

    pub fn path(&self) -> &Path {
        &self.path
    }

    pub fn begin(&self, level: Level) -> Txn<'_> {
        let mut st = self.state.write().unwrap_or_else(|e| e.into_inner());
        let start_ts = st.last_ts;
        *st.active.entry(start_ts).or_insert(0) += 1;
        Txn {
            db: self,
            level,
            start_ts,
            writes: BTreeMap::new(),
            reads: HashSet::new(),
            finished: false,
        }
    }

    /// 版の数の合計（観測とテスト用）
    pub fn version_count(&self) -> usize {
        let st = self.state.read().unwrap_or_else(|e| e.into_inner());
        st.versions.values().map(Vec::len).sum()
    }

    /// 古い版を消す。動いているトランザクションの一番古い start_ts（なければ last_ts）を oldest として、
    /// 「oldest 以下で一番新しい版」より古い版は、もう誰にも読まれないので消せる。消した数を返す
    ///   例: x → [ts 3, ts 7, ts 9]、oldest 8 → ts 7 は oldest のスナップショットが読む。ts 3 は誰も読まない → 消す
    pub fn gc(&self) -> usize {
        let mut st = self.state.write().unwrap_or_else(|e| e.into_inner());
        let oldest = st.active.keys().next().copied().unwrap_or(st.last_ts);
        let mut removed = 0;
        st.versions.retain(|_, vs| {
            // oldest 以下で一番新しい版の位置
            if let Some(keep_from) = vs.iter().rposition(|v| v.ts <= oldest) {
                removed += keep_from;
                vs.drain(..keep_from);
                // 残ったのが「削除」1 つだけで、それが oldest 以下なら、キーごと消してよい
                if vs.len() == 1 && vs.first().is_some_and(|v| v.value.is_none()) {
                    removed += 1;
                    return false;
                }
            }
            true
        });
        removed
    }

    /// テスト用: 電源が落ちたことにして閉じる（fsync していない WAL の後ろを消す）
    #[doc(hidden)]
    pub fn simulate_power_loss(self) -> io::Result<()> {
        let wal = self
            .commit_lock
            .into_inner()
            .unwrap_or_else(|e| e.into_inner());
        wal.simulate_power_loss()
    }
}

impl State {
    fn install(&mut self, c: Commit) {
        for (k, v) in c.writes {
            self.versions
                .entry(k)
                .or_default()
                .push(Version { ts: c.ts, value: v });
        }
        self.last_ts = self.last_ts.max(c.ts);
    }
}

pub struct Txn<'a> {
    db: &'a Db,
    level: Level,
    start_ts: u64,
    writes: BTreeMap<Vec<u8>, Option<Vec<u8>>>,
    reads: HashSet<Vec<u8>>,
    finished: bool,
}

impl Txn<'_> {
    pub fn start_ts(&self) -> u64 {
        self.start_ts
    }

    /// 自分の書き込みがあればそれ、なければスナップショット（start_ts の時点）の値
    pub fn get(&mut self, key: &[u8]) -> Option<Vec<u8>> {
        if let Some(v) = self.writes.get(key) {
            return v.clone();
        }
        self.reads.insert(key.to_vec());
        let st = self.db.state.read().unwrap_or_else(|e| e.into_inner());
        st.read_at(key, self.start_ts).and_then(|v| v.value.clone())
    }

    pub fn put(&mut self, key: &[u8], value: &[u8]) {
        self.writes.insert(key.to_vec(), Some(value.to_vec()));
    }

    pub fn delete(&mut self, key: &[u8]) {
        self.writes.insert(key.to_vec(), None);
    }

    /// commit する。衝突なら Err(Conflict) で abort。成功なら commit の時刻
    ///
    ///   例（Snapshot）: x の版が [ts 3]。T1（start 3）と T2（start 3）が x を書く
    ///   T1 の commit: x の一番新しい版 ts 3 ≤ start 3 → 衝突なし → ts 4 で commit
    ///   T2 の commit: x の一番新しい版 ts 4 > start 3 → T2 の begin の後に、誰かが x を書いた → abort
    pub fn commit(mut self) -> Result<u64, Error> {
        self.finished = true;
        let result = self.do_commit();
        self.db.leave(self.start_ts);
        result
    }

    fn do_commit(&mut self) -> Result<u64, Error> {
        if self.writes.is_empty() {
            // 読むだけのトランザクション: スナップショットは、ある時点までの commit を全部含む一貫した状態なので、
            // その時点に並べれば直列に説明できる。確かめることはない
            return Ok(self.start_ts);
        }
        let mut wal = self
            .db
            .commit_lock
            .lock()
            .unwrap_or_else(|e| e.into_inner());
        let commit_ts = {
            let st = self.db.state.read().unwrap_or_else(|e| e.into_inner());
            if self.level != Level::LastWriterWins {
                // 書き込みの衝突: 自分が書くキーに、begin の後の版がある
                for key in self.writes.keys() {
                    if st.latest_ts(key) > self.start_ts {
                        return Err(Error::Conflict { key: key.clone() });
                    }
                }
            }
            if self.level == Level::Serializable {
                // 読みの衝突: 自分が読んだキーに、begin の後の版がある（読んだ値で決めたことが、もう古い）
                for key in &self.reads {
                    if st.latest_ts(key) > self.start_ts {
                        return Err(Error::Conflict { key: key.clone() });
                    }
                }
            }
            // commit する人は commit_lock で 1 人なので、last_ts を読んで 1 足すだけで、時刻が重ならない
            st.last_ts + 1
        };
        let commit = Commit {
            ts: commit_ts,
            writes: std::mem::take(&mut self.writes).into_iter().collect(),
        };
        // 先にログ（WAL）、ログがディスクに届いてから、表に足す（ほかから見えるようにする）
        wal.append(&commit, self.db.opts.sync)?;
        self.db
            .state
            .write()
            .unwrap_or_else(|e| e.into_inner())
            .install(commit);
        Ok(commit_ts)
    }

    /// 何もせずにやめる（書き込みは手元にしかないので、捨てるだけ）
    pub fn abort(mut self) {
        self.finished = true;
        self.db.leave(self.start_ts);
    }
}

impl Drop for Txn<'_> {
    // commit も abort もせずに捨てられたら、abort と同じ
    fn drop(&mut self) {
        if !self.finished {
            self.db.leave(self.start_ts);
        }
    }
}

impl Db {
    /// 動いているトランザクションの表から外す
    fn leave(&self, start_ts: u64) {
        let mut st = self.state.write().unwrap_or_else(|e| e.into_inner());
        if let Some(n) = st.active.get_mut(&start_ts) {
            *n -= 1;
            if *n == 0 {
                st.active.remove(&start_ts);
            }
        }
    }
}
