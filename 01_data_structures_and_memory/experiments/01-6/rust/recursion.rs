// 01-6 Step 3: 再帰で書いた深さ優先探索を、長い一本道のグラフ（0→1→2→…）に使うと何が起きるか。
// 再帰の深さはグラフの最長の経路の長さになり、スタック（メインスレッドは既定で 8 MiB）を使い切りうる。
fn dfs_recursive(adj: &[Vec<usize>], v: usize, seen: &mut [bool], count: &mut usize) {
    seen[v] = true;
    *count += 1;
    for &w in &adj[v] {
        if !seen[w] {
            dfs_recursive(adj, w, seen, count);
        }
    }
}

// 明示的なスタック（ヒープ上の Vec）を使う版。深さはヒープの大きさだけで制限される。
fn dfs_iterative(adj: &[Vec<usize>], start: usize) -> usize {
    let mut seen = vec![false; adj.len()];
    let mut stack = vec![start];
    let mut count = 0;
    while let Some(v) = stack.pop() {
        if seen[v] {
            continue;
        }
        seen[v] = true;
        count += 1;
        stack.extend(adj[v].iter().copied().filter(|&w| !seen[w]));
    }
    count
}

fn main() {
    let n: usize = std::env::args().nth(1).and_then(|s| s.parse().ok()).unwrap_or(1_000_000);
    let mode = std::env::args().nth(2).unwrap_or_default();
    let adj: Vec<Vec<usize>> = (0..n).map(|i| if i + 1 < n { vec![i + 1] } else { vec![] }).collect();
    if mode == "iterative" {
        println!("n={n} iterative: visited {}", dfs_iterative(&adj, 0));
    } else {
        let mut seen = vec![false; n];
        let mut count = 0;
        dfs_recursive(&adj, 0, &mut seen, &mut count);
        println!("n={n} recursive: visited {count}");
    }
}
