// Graph のテスト。Dijkstra は単純な Bellman-Ford（テスト内に実装）と比べる。
use graph::{Graph, TopoError};

fn rng(s: &mut u64) -> u64 {
    *s ^= *s << 13;
    *s ^= *s >> 7;
    *s ^= *s << 17;
    *s
}

fn random_graph(n: usize, m: usize, max_w: u64, seed: &mut u64) -> Vec<(usize, usize, u64)> {
    (0..m)
        .map(|_| {
            let u = rng(seed) as usize % n;
            let v = rng(seed) as usize % n;
            (u, v, rng(seed) % (max_w + 1))
        })
        .collect()
}

/// 参照実装: すべての辺を n−1 回緩和する（O(V·E)）。
fn bellman_ford(n: usize, edges: &[(usize, usize, u64)], src: usize) -> Vec<Option<u64>> {
    let mut d = vec![None; n];
    d[src] = Some(0);
    for _ in 0..n {
        for &(u, v, w) in edges {
            if let Some(du) = d[u]
                && d[v].is_none_or(|dv| du + w < dv)
            {
                d[v] = Some(du + w);
            }
        }
    }
    d
}

#[test]
fn bfs_on_small_graph() {
    // 0→1→2→3、0→2、4 はどこからも辿れない
    let g = Graph::new(5, &[(0, 1, 1), (1, 2, 1), (2, 3, 1), (0, 2, 1)]);
    assert_eq!(g.bfs(0), vec![Some(0), Some(1), Some(1), Some(2), None]);
    assert_eq!(g.bfs(3), vec![None, None, None, Some(0), None]);
}

#[test]
fn dijkstra_prefers_cheaper_longer_path() {
    // 0→2 は直接だと 10、0→1→2 だと 2 + 3 = 5
    let g = Graph::new(3, &[(0, 2, 10), (0, 1, 2), (1, 2, 3)]);
    assert_eq!(g.dijkstra(0), vec![Some(0), Some(2), Some(5)]);
}

#[test]
fn dijkstra_matches_bellman_ford_on_random_graphs() {
    let mut seed = 0x9E37_79B9_7F4A_7C15;
    for round in 0..300 {
        let n = 1 + round % 40;
        let edges = random_graph(n, n * 3, 20, &mut seed);
        let g = Graph::new(n, &edges);
        for src in [0, n / 2, n - 1] {
            assert_eq!(
                g.dijkstra(src),
                bellman_ford(n, &edges, src),
                "round {round} src {src}"
            );
        }
    }
}

#[test]
fn bfs_equals_dijkstra_with_unit_weights() {
    let mut seed = 99;
    let edges: Vec<_> = random_graph(500, 2000, 0, &mut seed)
        .into_iter()
        .map(|(u, v, _)| (u, v, 1))
        .collect();
    let g = Graph::new(500, &edges);
    let bfs: Vec<Option<u64>> = g.bfs(0).into_iter().map(|d| d.map(|x| x as u64)).collect();
    assert_eq!(bfs, g.dijkstra(0));
}

#[test]
fn topo_sort_orders_every_edge_on_a_dag() {
    let mut seed = 5;
    let n = 1000;
    // ランダムな順列 perm に対して perm[i] → perm[j]（i < j）の辺だけを作ると DAG になる
    let mut perm: Vec<usize> = (0..n).collect();
    for i in (1..n).rev() {
        perm.swap(i, rng(&mut seed) as usize % (i + 1));
    }
    let edges: Vec<_> = (0..5000)
        .filter_map(|_| {
            let (a, b) = (rng(&mut seed) as usize % n, rng(&mut seed) as usize % n);
            (a < b).then(|| (perm[a], perm[b], 1))
        })
        .collect();
    let g = Graph::new(n, &edges);
    let order = g.topo_sort().expect("DAG has a topological order");
    let mut pos = vec![0; n];
    for (i, &v) in order.iter().enumerate() {
        pos[v] = i;
    }
    assert_eq!(order.len(), n);
    for (u, v, _) in edges {
        assert!(pos[u] < pos[v], "edge {u}->{v} out of order");
    }
}

#[test]
fn topo_sort_detects_cycle_but_not_diamond() {
    // ひし形（0→1→3、0→2→3）は循環ではない（Investigate）
    let diamond = Graph::new(4, &[(0, 1, 1), (0, 2, 1), (1, 3, 1), (2, 3, 1)]);
    assert!(diamond.topo_sort().is_ok());
    // 1→2→3→1 の循環。Err は循環に関わる（取り残された）頂点を返す
    let cyclic = Graph::new(5, &[(0, 1, 1), (1, 2, 1), (2, 3, 1), (3, 1, 1), (3, 4, 1)]);
    let Err(TopoError { stuck }) = cyclic.topo_sort() else {
        panic!("cycle not detected")
    };
    assert_eq!(stuck, vec![1, 2, 3, 4]); // 4 は循環の先にあるので、これも並べられない
    // 自己ループも循環
    assert!(Graph::new(2, &[(1, 1, 1)]).topo_sort().is_err());
}

#[test]
fn empty_graph() {
    let g = Graph::new(0, &[]);
    assert_eq!(g.topo_sort(), Ok(vec![]));
}
