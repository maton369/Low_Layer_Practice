// 01-1 Step 3: Vec の push で容量がどう増えるかを観測する。
fn trace<T: Default>(name: &str, n: usize) {
    let mut v: Vec<T> = Vec::new();
    let mut prev = v.capacity();
    println!("== {name}");
    for _ in 0..n {
        v.push(T::default());
        if v.capacity() != prev {
            println!("  {:6} -> {:6}", prev, v.capacity());
            prev = v.capacity();
        }
    }
}

fn main() {
    trace::<u64>("Vec<u64>", 5000);
    trace::<u8>("Vec<u8>", 100);
}
