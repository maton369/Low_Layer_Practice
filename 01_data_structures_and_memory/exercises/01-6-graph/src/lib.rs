//! 01-6 Build: 有向グラフの BFS・トポロジカルソート・Dijkstra。設計は `01_data_structures_and_memory/DESIGN.md` の 01-6。
//!
//! 隣接リストを CSR（Compressed Sparse Row）で持つ: 全頂点の辺を 1 本の配列に、頂点の順に詰める。
//! 頂点 v の辺は `targets[offsets[v]..offsets[v + 1]]`。`Vec<Vec<usize>>` と違い、頂点ごとの割り当てがなく、
//! 探索で辺を連続して読める（01-2・00-4）。代わりに、作った後に辺を追加できない。
use std::cmp::Reverse;
use std::collections::{BinaryHeap, VecDeque};

#[derive(Debug, PartialEq)]
pub struct TopoError {
    /// どの順にも並べられなかった頂点（循環の上にあるか、循環から辿れる頂点）。昇順。
    pub stuck: Vec<usize>,
}

/// 不変条件: `offsets.len() == n + 1`、`offsets` は単調増加、`offsets[n] == targets.len() == weights.len()`、
/// `targets` の値はすべて n 未満。
pub struct Graph {
    n: usize,
    offsets: Vec<usize>,
    targets: Vec<usize>,
    weights: Vec<u64>,
}

impl Graph {
    /// 辺 (u, v, w) の列から作る。u または v が n 以上なら panic。各頂点の辺は入力の順を保つ。
    /// 作り方は計数ソート: 頂点ごとの辺の数を数え、累積和で各頂点の開始位置を決め、辺を置く。O(V + E)。
    pub fn new(n: usize, edges: &[(usize, usize, u64)]) -> Self {
        let mut offsets = vec![0usize; n + 1];
        for &(u, v, _) in edges {
            assert!(u < n && v < n, "edge ({u}, {v}) out of range for n = {n}");
            offsets[u + 1] += 1;
        }
        for i in 0..n {
            offsets[i + 1] += offsets[i];
        }
        let mut next = offsets.clone(); // 各頂点の次に書く位置
        let mut targets = vec![0; edges.len()];
        let mut weights = vec![0; edges.len()];
        for &(u, v, w) in edges {
            targets[next[u]] = v;
            weights[next[u]] = w;
            next[u] += 1;
        }
        Graph {
            n,
            offsets,
            targets,
            weights,
        }
    }

    pub fn len(&self) -> usize {
        self.n
    }

    pub fn is_empty(&self) -> bool {
        self.n == 0
    }

    /// 頂点 v の隣接頂点（重みを読まない）。CSR の連続した部分配列をそのまま返す。
    pub fn neighbors(&self, v: usize) -> &[usize] {
        &self.targets[self.offsets[v]..self.offsets[v + 1]]
    }

    fn edges(&self, v: usize) -> impl Iterator<Item = (usize, u64)> + '_ {
        let r = self.offsets[v]..self.offsets[v + 1];
        self.targets[r.clone()]
            .iter()
            .copied()
            .zip(self.weights[r].iter().copied())
    }

    /// src から各頂点への辺の本数の最小値（辿れなければ None）。キューで近い順に広げる。O(V + E)。
    pub fn bfs(&self, src: usize) -> Vec<Option<usize>> {
        let mut dist = vec![None; self.n];
        let mut q = VecDeque::new();
        dist[src] = Some(0);
        q.push_back(src);
        while let Some(v) = q.pop_front() {
            let d = dist[v].expect("queued vertices have a distance");
            for (w, _) in self.edges(v) {
                if dist[w].is_none() {
                    dist[w] = Some(d + 1);
                    q.push_back(w);
                }
            }
        }
        dist
    }

    /// src から各頂点への重みの合計の最小値。重みは非負（u64）であること。O((V + E) log V)。
    ///
    /// 二分ヒープ（01-4）から「暫定の距離が最小の頂点」を取り出して確定させる。ヒープに decrease-key がないので、
    /// 距離が縮んだら新しい組を追加し、取り出したときに古い組（確定済みの距離より大きい）を捨てる（lazy deletion）。
    /// 重みの合計が u64 を超える場合は panic する（checked_add）。
    pub fn dijkstra(&self, src: usize) -> Vec<Option<u64>> {
        let mut dist: Vec<Option<u64>> = vec![None; self.n];
        let mut heap = BinaryHeap::new();
        dist[src] = Some(0);
        heap.push(Reverse((0u64, src)));
        while let Some(Reverse((d, v))) = heap.pop() {
            if dist[v].is_some_and(|best| d > best) {
                continue; // 古い組
            }
            for (w, cost) in self.edges(v) {
                let nd = d.checked_add(cost).expect("path weight overflows u64");
                if dist[w].is_none_or(|cur| nd < cur) {
                    dist[w] = Some(nd);
                    heap.push(Reverse((nd, w)));
                }
            }
        }
        dist
    }

    /// すべての辺 u→v で u が v より前に来る順序を返す（Kahn の方法: 入次数 0 の頂点から取り除いていく）。
    /// 循環があると、循環の上の頂点の入次数は 0 にならないので、全頂点を並べられない。そのとき残った頂点を返す。
    pub fn topo_sort(&self) -> Result<Vec<usize>, TopoError> {
        let mut indeg = vec![0usize; self.n];
        for &v in &self.targets {
            indeg[v] += 1;
        }
        let mut q: VecDeque<usize> = (0..self.n).filter(|&v| indeg[v] == 0).collect();
        let mut order = Vec::with_capacity(self.n);
        while let Some(v) = q.pop_front() {
            order.push(v);
            for (w, _) in self.edges(v) {
                indeg[w] -= 1;
                if indeg[w] == 0 {
                    q.push_back(w);
                }
            }
        }
        if order.len() == self.n {
            Ok(order)
        } else {
            Err(TopoError {
                stuck: (0..self.n).filter(|&v| indeg[v] > 0).collect(),
            })
        }
    }
}
