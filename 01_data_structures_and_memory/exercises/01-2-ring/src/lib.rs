//! 01-2 Build: 固定長のリングバッファ（FIFO キュー）。設計は `01_data_structures_and_memory/DESIGN.md` の 01-2。
//!
//! 満杯のときは伸ばさずに `push_back` が値を返す（上限のあるキュー）。上限を超えた分をどう扱うか
//! （待つ・捨てる・エラーにする）は呼び出し元が決める。03 の Backpressure の前提。

/// 不変条件:
/// - `slots.len()` は 2 のべき乗（`mask == slots.len() - 1`）
/// - `len <= slots.len()`、`head < slots.len()`
/// - 論理位置 i（0 ≤ i < len）の要素は `slots[(head + i) & mask]` にあり `Some`。それ以外の枠は `None`
pub struct RingBuffer<T> {
    slots: Box<[Option<T>]>,
    head: usize,
    len: usize,
    mask: usize,
}

impl<T> RingBuffer<T> {
    /// 容量を capacity 以上の最小の 2 のべき乗にする。capacity == 0 なら panic。
    /// 2 のべき乗にすると、添字の折り返しが `& mask` の 1 命令で済む（剰余の除算より速い）。
    pub fn with_capacity(capacity: usize) -> Self {
        assert!(capacity > 0, "capacity must be positive");
        let cap = capacity.next_power_of_two();
        let slots: Box<[Option<T>]> = (0..cap).map(|_| None).collect();
        RingBuffer {
            slots,
            head: 0,
            len: 0,
            mask: cap - 1,
        }
    }

    pub fn capacity(&self) -> usize {
        self.slots.len()
    }

    pub fn len(&self) -> usize {
        self.len
    }

    pub fn is_empty(&self) -> bool {
        self.len == 0
    }

    pub fn is_full(&self) -> bool {
        self.len == self.slots.len()
    }

    /// 末尾に追加する。満杯なら値をそのまま `Err` で返す（値を失わない）。
    pub fn push_back(&mut self, value: T) -> Result<(), T> {
        if self.is_full() {
            return Err(value);
        }
        let tail = (self.head + self.len) & self.mask;
        self.slots[tail] = Some(value);
        self.len += 1;
        Ok(())
    }

    /// 先頭を取り出す。`take` で枠を `None` に戻すので、取り出した値への参照はバッファに残らない
    /// （Go の slice のキューで起きた保持の問題を、表現の段階で防ぐ。`01-2_walkthrough.md` §3）。
    pub fn pop_front(&mut self) -> Option<T> {
        if self.is_empty() {
            return None;
        }
        let v = self.slots[self.head].take();
        self.head = (self.head + 1) & self.mask;
        self.len -= 1;
        debug_assert!(v.is_some(), "invariant: slot within len must be Some");
        v
    }

    pub fn front(&self) -> Option<&T> {
        if self.is_empty() {
            None
        } else {
            self.slots[self.head].as_ref()
        }
    }
}
