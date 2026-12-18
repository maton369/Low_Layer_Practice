package main

import (
	"os"
	"path/filepath"
	"testing"
)

func TestCPUMax(t *testing.T) {
	cases := map[float64]string{0.5: "50000 100000", 2: "200000 100000", 0.001: "1000 100000"}
	for cpus, want := range cases {
		if got := cpuMax(cpus); got != want {
			t.Errorf("cpuMax(%v) = %q, want %q", cpus, got, want)
		}
	}
}

func TestReadEvent(t *testing.T) {
	dir := t.TempDir()
	if err := os.WriteFile(filepath.Join(dir, "memory.events"), []byte("low 0\nhigh 0\nmax 12\noom 1\noom_kill 1\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	if got := readEvent(dir, "memory.events", "oom_kill"); got != 1 {
		t.Errorf("oom_kill = %d, want 1", got)
	}
	if got := readEvent(dir, "memory.events", "absent"); got != 0 {
		t.Errorf("absent = %d, want 0", got)
	}
	if got := readEvent(dir, "no-such-file", "max"); got != 0 {
		t.Errorf("missing file = %d, want 0", got)
	}
}
