// RingBuffer のテスト。参照実装は std::collections::VecDeque。
use ring::RingBuffer;
use std::collections::VecDeque;
use std::rc::Rc;

#[test]
fn capacity_rounds_up_to_power_of_two() {
    assert_eq!(RingBuffer::<u8>::with_capacity(1).capacity(), 1);
    assert_eq!(RingBuffer::<u8>::with_capacity(3).capacity(), 4);
    assert_eq!(RingBuffer::<u8>::with_capacity(8).capacity(), 8);
    assert_eq!(RingBuffer::<u8>::with_capacity(1000).capacity(), 1024);
}

#[test]
#[should_panic(expected = "capacity must be positive")]
fn zero_capacity_panics() {
    let _ = RingBuffer::<u8>::with_capacity(0);
}

#[test]
fn fifo_order_and_wraparound() {
    let mut r = RingBuffer::with_capacity(4);
    assert!(r.is_empty());
    for round in 0..10 {
        // 毎回 3 個入れて 3 個出す: head と tail が配列の端を何度もまたぐ
        for i in 0..3 {
            r.push_back(round * 10 + i).unwrap();
        }
        assert_eq!(r.len(), 3);
        for i in 0..3 {
            assert_eq!(r.pop_front(), Some(round * 10 + i));
        }
    }
    assert_eq!(r.pop_front(), None);
}

#[test]
fn full_buffer_rejects_and_returns_value() {
    let mut r = RingBuffer::with_capacity(2);
    r.push_back("a").unwrap();
    r.push_back("b").unwrap();
    assert!(r.is_full());
    assert_eq!(r.push_back("c"), Err("c")); // 値を失わずに呼び出し元へ返す
    assert_eq!(r.pop_front(), Some("a"));
    r.push_back("c").unwrap();
    assert_eq!(r.pop_front(), Some("b"));
    assert_eq!(r.pop_front(), Some("c"));
}

#[test]
fn popped_values_are_not_retained() {
    // 取り出した値への参照がバッファに残らないこと（Investigate と同じ問題を防ぐ）。
    let item = Rc::new(42);
    let mut r = RingBuffer::with_capacity(4);
    r.push_back(Rc::clone(&item)).unwrap();
    assert_eq!(Rc::strong_count(&item), 2);
    let out = r.pop_front().unwrap();
    drop(out);
    assert_eq!(Rc::strong_count(&item), 1);
    // バッファを捨てると、残っている値も解放される。
    r.push_back(Rc::clone(&item)).unwrap();
    drop(r);
    assert_eq!(Rc::strong_count(&item), 1);
}

#[test]
fn matches_vecdeque_on_random_operations() {
    let mut seed: u64 = 0x9E37_79B9_7F4A_7C15;
    let mut next = || {
        seed ^= seed << 13;
        seed ^= seed >> 7;
        seed ^= seed << 17;
        seed
    };
    let mut r = RingBuffer::with_capacity(16);
    let mut model: VecDeque<u64> = VecDeque::new();
    for _ in 0..100_000 {
        let x = next();
        if x % 3 != 0 {
            let res = r.push_back(x);
            if model.len() < 16 {
                assert_eq!(res, Ok(()));
                model.push_back(x);
            } else {
                assert_eq!(res, Err(x));
            }
        } else {
            assert_eq!(r.pop_front(), model.pop_front());
        }
        assert_eq!(r.len(), model.len());
        assert_eq!(r.front(), model.front());
    }
}
