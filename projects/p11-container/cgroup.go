// 読む順番 3/4
//
//	前に読む: run.go
//	次に読む: init.go
//	このファイルが使う: os（cgroup v2 のファイルを読み書きする）
//	このファイルを使う: run.go
//
// cgroup v2 で、コンテナのプロセスの上限を決める。cgroup v2 は「ファイルシステムの形をした設定」で、
// ディレクトリを作ると cgroup が 1 つでき、その中のファイルに書くと上限が決まる【仕様（Linux の cgroup-v2.rst）】。
//
//	/sys/fs/cgroup/                 （この Docker のコンテナの cgroup。cgroup namespace で、ここが根に見える）
//	├── host/                       （tests/cgroup_setup.sh が、もともといたプロセスを移した葉）
//	└── ctr-1234/                   （ctr run が作る。1234 は ctr の PID）
//	    ├── memory.max   ← "33554432"（32 MiB）
//	    ├── cpu.max      ← "50000 100000"（100 ms ごとに 50 ms まで = 0.5 CPU）
//	    ├── pids.max     ← "8"
//	    ├── cgroup.procs → コンテナのプロセスの PID（clone のときにカーネルが入れる）
//	    ├── memory.events → "oom_kill 1" など（上限で殺した回数）
//	    └── pids.events   → "max 3"（上限で fork を断った回数）
package main

import (
	"bufio"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
)

const cgroupRoot = "/sys/fs/cgroup"

// limits は ctr run の引数から決まる上限。0 は「付けない」。
type limits struct {
	memoryMiB int64
	cpus      float64
	pids      int64
}

// cpuMax は --cpus の値を cpu.max に書く文字列にする。
// cpu.max は「期間（period）ごとに、何マイクロ秒まで CPU を使ってよいか（quota）」で、"quota period" と書く。
//
//	例: 0.5 → "50000 100000"（100 ms ごとに 50 ms）
//	    2   → "200000 100000"（100 ms ごとに 200 ms = CPU 2 つぶん）
func cpuMax(cpus float64) string {
	const period = 100000 // 100 ms（cpu.max の既定の期間と同じ）
	quota := int64(cpus * period)
	if quota < 1000 {
		quota = 1000 // 1 ms より短い quota は受け付けられない【仕様（cgroup-v2.rst の cpu.max の最小値）】
	}
	return fmt.Sprintf("%d %d", quota, period)
}

// createCgroup は ctr-<pid> の cgroup を作り、上限を書き込み、そのディレクトリのパスを返す。
// 親の cgroup で memory・cpu・pids のコントローラーが有効になっていなければ、書き込みに失敗する
// （tests/cgroup_setup.sh で有効にしておく。cgroup v2 の「プロセスのいる cgroup の下には配れない」規則のため）。
//
//	例: limits{memoryMiB: 32, cpus: 0.5, pids: 8}、ctr の PID 1234
//	    → mkdir /sys/fs/cgroup/ctr-1234、memory.max = 33554432、cpu.max = "50000 100000"、pids.max = 8
func createCgroup(l limits) (string, error) {
	dir := filepath.Join(cgroupRoot, fmt.Sprintf("ctr-%d", os.Getpid()))
	if err := os.Mkdir(dir, 0o755); err != nil {
		return "", fmt.Errorf("create cgroup: %w", err)
	}
	writes := map[string]string{}
	if l.memoryMiB > 0 {
		writes["memory.max"] = strconv.FormatInt(l.memoryMiB*1024*1024, 10)
		// スワップに逃がさず、上限で必ず OOM にする（このコンテナの VM にスワップがあると、上限を超えた分が
		// スワップに出て、殺されずに遅くなるだけのことがある【推測】）。ファイルがなければ（スワップなし）飛ばす。
		if _, err := os.Stat(filepath.Join(dir, "memory.swap.max")); err == nil {
			writes["memory.swap.max"] = "0"
		}
	}
	if l.cpus > 0 {
		writes["cpu.max"] = cpuMax(l.cpus)
	}
	if l.pids > 0 {
		writes["pids.max"] = strconv.FormatInt(l.pids, 10)
	}
	for name, value := range writes {
		if err := os.WriteFile(filepath.Join(dir, name), []byte(value), 0o644); err != nil {
			os.Remove(dir)
			return "", fmt.Errorf("write %s: %w（親の cgroup.subtree_control で有効になっているか）", name, err)
		}
	}
	return dir, nil
}

// readEvent は memory.events・pids.events のような "名前 数" の行のファイルから、name の数を読む。なければ 0。
//
//	例: memory.events の中身 "low 0\nhigh 0\nmax 12\noom 1\noom_kill 1\n"、name "oom_kill" → 1
func readEvent(dir, file, name string) int64 {
	f, err := os.Open(filepath.Join(dir, file))
	if err != nil {
		return 0
	}
	defer f.Close()
	scanner := bufio.NewScanner(f)
	for scanner.Scan() {
		fields := strings.Fields(scanner.Text())
		if len(fields) == 2 && fields[0] == name {
			value, _ := strconv.ParseInt(fields[1], 10, 64)
			return value
		}
	}
	return 0
}

// removeCgroup は cgroup を消す。中にプロセスが残っていると消せない（EBUSY）。コンテナの PID 1 が終わると、
// カーネルが同じ PID namespace の残りのプロセスを全部殺すので、ctr run が子を待ち終えた後なら空になっている。
func removeCgroup(dir string) error {
	return os.Remove(dir)
}
