// 読む順番 3/5
//   前に読む: src/record.rs
//   次に読む: src/lib.rs、src/main.rs
//   このファイルが使う: src/record.rs、std::fs（open・read・write・fsync・rename・set_len）
//   このファイルを使う: src/main.rs、tests/*.rs
//
// Bitcask 型のキーバリューストア。
//
//   ディレクトリ
//   ├─ 000001.log   古いセグメント（読むだけ）
//   ├─ 000002.log   古いセグメント
//   └─ 000003.log   いまのセグメント（末尾に追記する。max_segment を超えたら、次の番号のファイルに移る）
//
//   メモリ（keydir）: key → (セグメントの番号, 番地, 長さ)。値そのものは持たない（値はファイルから読む）
//
//   put("a", "x")  → 000003.log の末尾に [crc][1][1]["a"]["x"] を書き、keydir["a"] = (3, 番地, 14)
//   get("a")       → keydir["a"] の場所から 14 バイトを読み、CRC を確かめて "x"
//   delete("a")    → 末尾に削除の印を書き、keydir から外す（印を書かないと、開き直したときに古い put が生き返る）
//
// 書き込みは追記だけなので、ディスクに対して順番に書く（速い）。古い値はファイルに残り続けるので、ときどき
// 圧縮（compact）で、生きている値だけを新しいファイルに写し、古いファイルを消す。
//
// 開くとき（recover）: 全部のセグメントを番号の順に読み直して、keydir を作り直す。最後のセグメントの末尾が途中で
// 切れている・壊れている（書いている途中でプロセスが止まった）なら、そこから後ろを切り捨てる。

use std::collections::{BTreeMap, HashMap};
use std::fmt;
use std::fs::{self, File, OpenOptions};
use std::io::{self, Write};
use std::os::unix::fs::FileExt;
use std::path::{Path, PathBuf};

use crate::record::{self, DecodeError};

#[derive(Debug, Clone, Copy)]
pub struct Options {
    /// put・delete のたびに fdatasync するか（する: 電源が落ちても、戻った書き込みは残る。しない: 速いが、
    /// ページキャッシュにあるだけの書き込みは、電源が落ちると失われうる）
    pub sync: bool,
    /// いまのセグメントがこのバイト数を超えたら、次のファイルに移る
    pub max_segment: u64,
    /// テスト用: 圧縮を、決めた所で止める（プロセスが止まったことにする。ファイルはその時点のまま残る）
    #[doc(hidden)]
    pub crash: Option<CrashPoint>,
}

/// 圧縮のどこで止まったことにするか（テスト用）
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum CrashPoint {
    /// 一時ファイルを書いて fsync した後、rename の前
    BeforeRename,
    /// 古いセグメントを n 個消した後
    AfterDeletes(usize),
}

impl Default for Options {
    fn default() -> Self {
        Options {
            sync: true,
            max_segment: 64 << 20,
            crash: None,
        }
    }
}

#[derive(Debug)]
pub enum Error {
    Io(io::Error),
    /// 最後でないセグメントが壊れている（切り捨てると、もっと新しいセグメントとの順番が崩れるので、止まる）
    Corrupt {
        segment: u64,
        offset: u64,
        reason: DecodeError,
    },
    /// key・value が上限を超える
    TooLarge,
}

impl From<io::Error> for Error {
    fn from(e: io::Error) -> Self {
        Error::Io(e)
    }
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Error::Io(e) => write!(f, "{e}"),
            Error::Corrupt {
                segment,
                offset,
                reason,
            } => {
                write!(
                    f,
                    "segment {segment:06}.log is corrupt at offset {offset} ({reason:?})"
                )
            }
            Error::TooLarge => write!(f, "key or value too large"),
        }
    }
}

#[derive(Debug, Clone, Copy)]
struct Loc {
    segment: u64,
    offset: u64,
    len: u32,
}

/// 開いたときに分かったこと（テストと表示のため）
#[derive(Debug, Default, Clone, Copy, PartialEq, Eq)]
pub struct Recovery {
    pub records: u64,
    /// 最後のセグメントの末尾から切り捨てたバイト数（0 なら、きれいに閉じていた）
    pub truncated_bytes: u64,
}

pub struct Store {
    dir: PathBuf,
    opts: Options,
    /// 読むためのファイル（古いセグメントといまのセグメント）
    segments: BTreeMap<u64, File>,
    active: u64,
    active_len: u64,
    /// いまのセグメントに追記するためのファイル（O_APPEND。put のたびに開き直さない）
    writer: Option<File>,
    keydir: HashMap<Vec<u8>, Loc>,
    /// ファイルにあるが、もう誰も指していないバイト数（上書き・削除された値と、削除の印）
    dead_bytes: u64,
    pub recovery: Recovery,
}

fn segment_path(dir: &Path, id: u64) -> PathBuf {
    dir.join(format!("{id:06}.log"))
}

/// ディレクトリを fsync する。ファイルの作成・rename・削除は「ディレクトリの中身」の変更なので、ファイルの fsync
/// だけでは、電源が落ちたときに残る保証がない（man fsync(2) の NOTES）
fn sync_dir(dir: &Path) -> io::Result<()> {
    File::open(dir)?.sync_all()
}

impl Store {
    /// dir を開く（なければ作る）。全部のセグメントを読み直して、keydir を作る
    pub fn open(dir: impl AsRef<Path>, opts: Options) -> Result<Store, Error> {
        let dir = dir.as_ref().to_path_buf();
        fs::create_dir_all(&dir)?;
        // 番号を集める。圧縮の途中で止まった一時ファイル（*.tmp）は、まだ rename していない = 使われていないので消す
        let mut ids = Vec::new();
        for entry in fs::read_dir(&dir)? {
            let name = entry?.file_name().to_string_lossy().into_owned();
            if name.ends_with(".tmp") {
                fs::remove_file(dir.join(&name))?;
            } else if let Some(id) = name
                .strip_suffix(".log")
                .and_then(|n| n.parse::<u64>().ok())
            {
                ids.push(id);
            }
        }
        ids.sort_unstable();
        let mut store = Store {
            dir,
            opts,
            segments: BTreeMap::new(),
            active: 0,
            active_len: 0,
            writer: None,
            keydir: HashMap::new(),
            dead_bytes: 0,
            recovery: Recovery::default(),
        };
        let last = ids.last().copied();
        for &id in &ids {
            store.replay(id, Some(id) == last)?;
        }
        match last {
            Some(id) => {
                store.active = id;
                store.active_len = store
                    .segments
                    .get(&id)
                    .map_or(Ok(0), |f| f.metadata().map(|m| m.len()))?;
                store.writer = Some(
                    OpenOptions::new()
                        .append(true)
                        .open(segment_path(&store.dir, id))?,
                );
            }
            None => store.new_segment(1)?,
        }
        Ok(store)
    }

    /// セグメントを 1 つ読み直して、keydir に反映する。
    ///
    ///   例: 000003.log が [put a=1 (15 B)][put b=2 (15 B)][put a=3 の先頭 9 B]（書いている途中で止まった）
    ///   回 | 番地 | 読めたもの        | keydir
    ///   1  | 0    | put a             | a → (3, 0, 15)
    ///   2  | 15   | put b             | b → (3, 15, 15)
    ///   3  | 30   | Incomplete        | 最後のセグメントなので、30 バイト目で切り捨てる（9 B を捨てる）
    fn replay(&mut self, id: u64, is_last: bool) -> Result<(), Error> {
        let path = segment_path(&self.dir, id);
        let data = fs::read(&path)?;
        let mut off = 0usize;
        while off < data.len() {
            match record::decode(data.get(off..).unwrap_or(&[])) {
                Ok((rec, used)) => {
                    let loc = Loc {
                        segment: id,
                        offset: off as u64,
                        len: used as u32,
                    };
                    self.apply(rec.key, rec.value.is_some().then_some(loc), used as u64);
                    self.recovery.records += 1;
                    off += used;
                }
                Err(reason) => {
                    if !is_last {
                        return Err(Error::Corrupt {
                            segment: id,
                            offset: off as u64,
                            reason,
                        });
                    }
                    // 最後のセグメントの末尾: 書いている途中で止まった。ここから後ろを捨てる（LevelDB の log_reader も、
                    // ファイルの終わりで切れたレコードは「書き手が途中で死んだ」とみなし、壊れたとは知らせない）
                    let file = OpenOptions::new().write(true).open(&path)?;
                    file.set_len(off as u64)?;
                    file.sync_all()?;
                    self.recovery.truncated_bytes = (data.len() - off) as u64;
                    break;
                }
            }
        }
        self.segments.insert(id, File::open(&path)?);
        Ok(())
    }

    /// keydir を 1 レコード分すすめる。loc が None なら削除。上書き・削除で使われなくなったバイトを数える
    fn apply(&mut self, key: Vec<u8>, loc: Option<Loc>, record_len: u64) {
        let old = match loc {
            Some(l) => self.keydir.insert(key, l),
            None => {
                self.dead_bytes += record_len; // 削除の印そのものも、圧縮で消える
                self.keydir.remove(&key)
            }
        };
        if let Some(o) = old {
            self.dead_bytes += u64::from(o.len);
        }
    }

    fn new_segment(&mut self, id: u64) -> Result<(), Error> {
        let path = segment_path(&self.dir, id);
        self.writer = Some(OpenOptions::new().create(true).append(true).open(&path)?);
        sync_dir(&self.dir)?; // 新しいファイルの名前を、ディレクトリに残す
        self.segments.insert(id, File::open(&path)?);
        self.active = id;
        self.active_len = 0;
        Ok(())
    }

    /// 末尾に 1 レコードを書く。書いた場所を返す
    fn append(&mut self, bytes: &[u8]) -> Result<Loc, Error> {
        if self.active_len >= self.opts.max_segment {
            // いまのセグメントを閉じて、次へ（古いものは、もう書き足さない）
            self.new_segment(self.active + 1)?;
        }
        // O_APPEND で開いてある: どこから書くかを、カーネルがファイルの末尾に決める
        let file = self
            .writer
            .as_mut()
            .ok_or_else(|| io::Error::other("no active segment"))?;
        file.write_all(bytes)?;
        if self.opts.sync {
            // fdatasync: データと、読むのに要るメタデータ（ファイルの長さ）を、ディスクまで書かせて待つ。
            // write が返っただけでは、データはページキャッシュ（メモリ）にあるだけかもしれない
            file.sync_data()?;
        }
        let loc = Loc {
            segment: self.active,
            offset: self.active_len,
            len: bytes.len() as u32,
        };
        self.active_len += bytes.len() as u64;
        Ok(loc)
    }

    pub fn put(&mut self, key: &[u8], value: &[u8]) -> Result<(), Error> {
        let bytes = record::encode(key, Some(value)).ok_or(Error::TooLarge)?;
        let loc = self.append(&bytes)?;
        self.apply(key.to_vec(), Some(loc), bytes.len() as u64);
        Ok(())
    }

    /// 削除。なかったキーでも印を書く（ほかのセグメントに古い put があるかもしれず、ここでは確かめない）
    pub fn delete(&mut self, key: &[u8]) -> Result<(), Error> {
        let bytes = record::encode(key, None).ok_or(Error::TooLarge)?;
        self.append(&bytes)?;
        self.apply(key.to_vec(), None, bytes.len() as u64);
        Ok(())
    }

    /// 値を読む。ファイルから読んだレコードの CRC も確かめる（ディスクの上で壊れていないか）
    pub fn get(&self, key: &[u8]) -> Result<Option<Vec<u8>>, Error> {
        let Some(loc) = self.keydir.get(key) else {
            return Ok(None);
        };
        let file = self
            .segments
            .get(&loc.segment)
            .ok_or_else(|| io::Error::other("segment missing"))?;
        let mut buf = vec![0u8; loc.len as usize];
        // pread: ファイルの位置（共有のカーソル）を動かさずに、番地を指定して読む
        file.read_exact_at(&mut buf, loc.offset)?;
        match record::decode(&buf) {
            Ok((rec, _)) if rec.key == key => Ok(rec.value),
            Ok(_) => Err(Error::Corrupt {
                segment: loc.segment,
                offset: loc.offset,
                reason: DecodeError::BadCrc,
            }),
            Err(reason) => Err(Error::Corrupt {
                segment: loc.segment,
                offset: loc.offset,
                reason,
            }),
        }
    }

    pub fn len(&self) -> usize {
        self.keydir.len()
    }

    pub fn is_empty(&self) -> bool {
        self.keydir.is_empty()
    }

    /// 生きている値と、もう使われていないバイト数（圧縮するかの目安）
    pub fn dead_bytes(&self) -> u64 {
        self.dead_bytes
    }

    pub fn disk_bytes(&self) -> Result<u64, Error> {
        let mut total = 0;
        for f in self.segments.values() {
            total += f.metadata()?.len();
        }
        Ok(total)
    }

    // 圧縮: 生きている値だけを、新しいセグメントに写し、古いセグメントを消す。
    //
    // 手順（どこで止まっても、開き直したときに正しい状態になるように、順番を決めている）
    //   1. 生きている値を NNN.compact.tmp に書く（NNN = いまの番号 + 1）→ fsync
    //        ここで止まった: .tmp は開くときに消される。古いセグメントが全部残っている → 元のまま
    //   2. rename で NNN.log にする → ディレクトリを fsync（rename は 1 回の操作で、途中の状態がない【仕様（POSIX）】）
    //        ここで止まった: 古いセグメントと NNN.log の両方がある。NNN.log の番号が一番大きいので、読み直すと
    //        NNN.log の値が勝つ → 同じ状態
    //   3. 古いセグメントを、番号の小さい順に消す → ディレクトリを fsync
    //        途中で止まった: 残るのは、新しい方の古いセグメント（番号の連続した後ろの部分）だけ。消した値の削除の印は、
    //        削除より後のセグメントにあるので、必ず残っている（大きい順に消すと、削除の印が先に消え、古い put が
    //        生き返る。tests/mutants.sh で確かめる）
    //   4. 次に書くための、空の NNN+1.log を作る（NNN.log は閉じたまま、書き足さない）
    pub fn compact(&mut self) -> Result<(u64, u64), Error> {
        let before = self.disk_bytes()?;
        let new_id = self.active + 1;
        let tmp = self.dir.join(format!("{new_id:06}.compact.tmp"));
        let mut out = File::create(&tmp)?;
        let mut keys: Vec<Vec<u8>> = self.keydir.keys().cloned().collect();
        keys.sort(); // 同じ中身なら、同じファイルになるように
        let mut new_dir = HashMap::new();
        let mut off = 0u64;
        for key in keys {
            let Some(value) = self.get(&key)? else {
                continue;
            };
            let bytes = record::encode(&key, Some(&value)).ok_or(Error::TooLarge)?;
            out.write_all(&bytes)?;
            new_dir.insert(
                key,
                Loc {
                    segment: new_id,
                    offset: off,
                    len: bytes.len() as u32,
                },
            );
            off += bytes.len() as u64;
        }
        out.sync_all()?;
        drop(out);
        if self.opts.crash == Some(CrashPoint::BeforeRename) {
            return Err(Error::Io(io::Error::other("simulated crash before rename")));
        }
        let final_path = segment_path(&self.dir, new_id);
        fs::rename(&tmp, &final_path)?;
        sync_dir(&self.dir)?;
        // 古いセグメントを、番号の小さい順に消す（BTreeMap は番号の順に並ぶ）
        let old: Vec<u64> = self
            .segments
            .keys()
            .copied()
            .filter(|&id| id < new_id)
            .collect();
        for (n, id) in old.into_iter().enumerate() {
            if self.opts.crash == Some(CrashPoint::AfterDeletes(n)) {
                return Err(Error::Io(io::Error::other(
                    "simulated crash while deleting old segments",
                )));
            }
            self.segments.remove(&id);
            fs::remove_file(segment_path(&self.dir, id))?;
        }
        sync_dir(&self.dir)?;
        self.segments.insert(new_id, File::open(&final_path)?);
        self.keydir = new_dir;
        self.dead_bytes = 0;
        self.new_segment(new_id + 1)?;
        Ok((before, self.disk_bytes()?))
    }
}
