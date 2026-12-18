// 読む順番 2/4
//   前に読む: src/page.rs
//   次に読む: src/btree.rs
//   このファイルが使う: src/page.rs（PAGE_SIZE）、std::fs::File（pread・pwrite）
//   このファイルを使う: src/btree.rs
//
// ページのキャッシュ（バッファプール）。ファイルのページを、決まった数の枠（frame）に置いておく。
//
//   枠 0 [ページ 7  dirty  最後に使った時刻 12]
//   枠 1 [ページ 2         最後に使った時刻 15]     表: ページ番号 → 枠の番号 {7: 0, 2: 1, 9: 2}
//   枠 2 [ページ 9  dirty  最後に使った時刻 9 ]
//
//   read(2): 表にある（当たり）→ 枠 1 の写しを返す。ディスクは読まない
//   read(5): 表にない（外れ）→ 追い出す枠を選ぶ（LRU なら、最後に使ったのが一番古い枠 2）
//            → 枠 2 は dirty なので、ページ 9 をディスクに書き戻す → ページ 5 をディスクから読んで枠 2 に置く
//
// 木の側は、ページを「写し」で受け取り、変えたら write で戻す（枠を指したまま持たない。Rust の借用で、
// 複数のページを同時に書き換えるのを簡単にするため。費用は、1 回の読み書きで 4 KiB を写すこと）。
// そのため、枠を「使用中で追い出せない」と印を付ける（pin）必要がない。1 つのスレッドで使う。
//
// 置き換えの方針:
//   Lru:   最後に使った時刻が一番古い枠を追い出す（枠ごとに時刻を持ち、全部を見て選ぶ。O(枠の数)）
//   Clock: 枠を輪に並べ、針が回る。使われた枠には印（ref）を付け、針が来たら印を消して通り過ぎる。
//          印のない枠を追い出す（LRU に近い動きを、時刻なしで安く作る。OS のページの置き換えでも使われる）

use std::collections::HashMap;
use std::fs::File;
use std::io;
use std::os::unix::fs::FileExt;

use crate::page::{PAGE_SIZE, Page, PageId};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Policy {
    Lru,
    Clock,
}

/// 数えるもの（観測とテストのため）
#[derive(Debug, Default, Clone, Copy, PartialEq, Eq)]
pub struct Stats {
    /// 木がページを読んだ回数（当たり・外れを含む）
    pub fetches: u64,
    /// ディスクから読んだ回数（外れ）
    pub reads: u64,
    /// ディスクに書いた回数（追い出し・flush）
    pub writes: u64,
}

struct Frame {
    id: PageId,
    data: Box<Page>,
    dirty: bool,
    last_used: u64,
    referenced: bool,
}

pub struct Pool {
    file: File,
    frames: Vec<Frame>,
    capacity: usize,
    table: HashMap<PageId, usize>,
    policy: Policy,
    tick: u64,
    hand: usize,
    pub stats: Stats,
}

impl Pool {
    pub fn new(file: File, capacity: usize, policy: Policy) -> Pool {
        Pool {
            file,
            frames: Vec::new(),
            capacity: capacity.max(1),
            table: HashMap::new(),
            policy,
            tick: 0,
            hand: 0,
            stats: Stats::default(),
        }
    }

    /// 枠を使ったことを記録する（LRU なら時刻、Clock なら印）
    fn touch(&mut self, idx: usize) {
        self.tick += 1;
        let tick = self.tick;
        if let Some(f) = self.frames.get_mut(idx) {
            f.last_used = tick;
            f.referenced = true;
        }
    }

    /// 追い出す枠を選ぶ
    ///   LRU の例: 時刻 [12, 15, 9] → 枠 2
    ///   Clock の例: 針 0、印 [あり, なし, あり] → 枠 0 の印を消して進む → 枠 1（印なし）を選ぶ、針は 2 へ
    fn victim(&mut self) -> usize {
        match self.policy {
            Policy::Lru => self
                .frames
                .iter()
                .enumerate()
                .min_by_key(|(_, f)| f.last_used)
                .map_or(0, |(i, _)| i),
            Policy::Clock => loop {
                let i = self.hand % self.frames.len();
                self.hand = (i + 1) % self.frames.len();
                match self.frames.get_mut(i) {
                    Some(f) if f.referenced => f.referenced = false, // 二度目の機会を与えて、通り過ぎる
                    _ => return i,
                }
            },
        }
    }

    /// id の枠を用意する（なければ追い出して空ける）。load なら、ディスクから中身を読む
    fn frame_for(&mut self, id: PageId, load: bool) -> io::Result<usize> {
        if let Some(&idx) = self.table.get(&id) {
            self.touch(idx);
            return Ok(idx);
        }
        let mut data = Box::new([0u8; PAGE_SIZE]);
        if load {
            self.stats.reads += 1;
            // ファイルの終わりより後ろ（まだ書いていない新しいページ）は 0 のまま
            let n = self
                .file
                .read_at(&mut data[..], u64::from(id) * PAGE_SIZE as u64)?;
            if n < PAGE_SIZE
                && let Some(rest) = data.get_mut(n..)
            {
                rest.fill(0);
            }
        }
        let frame = Frame {
            id,
            data,
            dirty: false,
            last_used: 0,
            referenced: false,
        };
        let idx = if self.frames.len() < self.capacity {
            self.frames.push(frame);
            self.frames.len() - 1
        } else {
            let v = self.victim();
            let old = std::mem::replace(
                self.frames
                    .get_mut(v)
                    .ok_or_else(|| io::Error::other("frame"))?,
                frame,
            );
            self.table.remove(&old.id);
            if old.dirty {
                // 変えたページは、追い出す前にディスクへ書き戻す（書き戻さないと、変更が消える）
                self.stats.writes += 1;
                self.file
                    .write_all_at(&old.data[..], u64::from(old.id) * PAGE_SIZE as u64)?;
            }
            v
        };
        self.table.insert(id, idx);
        self.touch(idx);
        Ok(idx)
    }

    /// ページの写しを返す
    pub fn read(&mut self, id: PageId) -> io::Result<Page> {
        self.stats.fetches += 1;
        let idx = self.frame_for(id, true)?;
        Ok(*self
            .frames
            .get(idx)
            .ok_or_else(|| io::Error::other("frame"))?
            .data)
    }

    /// ページを書き換える（枠に置き、dirty の印を付ける。ディスクへは、追い出すときか flush で書く）。
    /// ページ全体を書くので、ディスクから先に読む必要はない
    pub fn write(&mut self, id: PageId, page: &Page) -> io::Result<()> {
        let idx = self.frame_for(id, false)?;
        let f = self
            .frames
            .get_mut(idx)
            .ok_or_else(|| io::Error::other("frame"))?;
        *f.data = *page;
        f.dirty = true;
        Ok(())
    }

    /// dirty な枠を全部ディスクに書き、fsync する
    pub fn flush(&mut self) -> io::Result<()> {
        for f in &mut self.frames {
            if f.dirty {
                self.stats.writes += 1;
                self.file
                    .write_all_at(&f.data[..], u64::from(f.id) * PAGE_SIZE as u64)?;
                f.dirty = false;
            }
        }
        self.file.sync_all()
    }

    /// いま枠にあるページの番号（テスト用。置き換えの方針を確かめる）
    pub fn resident(&self) -> Vec<PageId> {
        let mut v: Vec<PageId> = self.table.keys().copied().collect();
        v.sort_unstable();
        v
    }
}
