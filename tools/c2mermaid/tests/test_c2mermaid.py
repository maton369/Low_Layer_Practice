"""c2mermaid のテスト。pytest でも unittest でも動く（python3 -m unittest discover -s tests）。"""
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import c2mermaid  # noqa: E402

SAMPLES = HERE / "samples"


def diagrams_of(name):
    path = SAMPLES / name
    diagrams, warnings = c2mermaid.find_diagrams(path, path.read_text(encoding="utf-8"))
    return diagrams, warnings


# Mermaid Islands 0.2.0 の src/mermaidParser.ts（createMermaidRegex と cleanMermaidCode）を Python に写したもの。
# 拡張そのものは動かせないので、拡張が取り出す図と c2mermaid が取り出す図が同じかをこれで確かめる。
# 拡張は各行を trim し、空行を捨てる（字下げは残さない）。
ISLANDS_RE = re.compile(r"//\s*mermaid\s*\n([\s\S]*?)//\s*end-mermaid")


def islands_extract(text):
    out = []
    for m in ISLANDS_RE.finditer(text):
        lines = []
        for line in m.group(1).split("\n"):
            t = line.strip()
            if t.startswith("//"):
                t = t[2:].strip()
            if t:
                lines.append(t)
        out.append("\n".join(lines).strip())
    return out


def normalize_like_islands(body):
    return "\n".join(t for t in (line.strip() for line in body.split("\n")) if t)


class TestFormats(unittest.TestCase):
    def test_fenced_block_with_brief_and_title(self):
        ds, ws = diagrams_of("fence.c")
        self.assertEqual(ws, [])
        self.assertEqual(len(ds), 1)
        d = ds[0]
        self.assertEqual(d.title, "page_fault_handler")
        self.assertEqual(d.line, 6)  # ```mermaid の行
        self.assertEqual(d.brief, "ページフォルト処理 例外を受けて、ページの有無で分岐する。")
        self.assertEqual(d.body, "flowchart TD\n  A[例外発生] --> B{ページ存在?}\n  B -->|yes| C[復帰]")

    def test_doxygen_commands_at_and_backslash(self):
        ds, ws = diagrams_of("sub/doxygen.h")
        self.assertEqual(ws, [])
        self.assertEqual([d.title for d in ds], ["idt_entry", "IRQ_BASE"])
        self.assertEqual(ds[0].body, "sequenceDiagram\n  CPU->>IDT: 割り込み\n  IDT-->>CPU: ハンドラ")
        self.assertEqual(ds[1].body, "flowchart LR\n  X --> Y")
        self.assertIsNone(ds[0].brief)


class TestMermaidIslands(unittest.TestCase):
    """VS Code 拡張 Mermaid Islands の書き方（// mermaid 〜 // end-mermaid）。"""

    def test_island_markers(self):
        ds, ws = diagrams_of("islands.c")
        self.assertEqual(len(ds), 1)
        self.assertEqual(ds[0].title, "max")
        self.assertEqual(ds[0].line, 2)
        self.assertEqual(ds[0].brief, "Mermaid Islands（VS Code 拡張）の書き方")
        self.assertEqual(ds[0].body, "graph LR\n    A[Start] --> B{x > y}\n    B -->|Yes| C[x]")
        self.assertEqual(len(ws), 1)
        self.assertIn("islands.c:11", ws[0])

    def test_same_diagrams_as_the_extension_parser(self):
        path = SAMPLES / "islands.c"
        ours = [normalize_like_islands(d.body) for d in diagrams_of("islands.c")[0]]
        self.assertEqual(islands_extract(path.read_text(encoding="utf-8")), ours)

    def test_word_mermaid_in_prose_is_not_a_marker(self):
        text = "// この関数の mermaid の図はない\nint f(void);\n"
        ds, ws = c2mermaid.find_diagrams(Path("x.c"), text)
        self.assertEqual((ds, ws), ([], []))


class TestIndentation(unittest.TestCase):
    def test_relative_indentation_is_kept(self):
        ds, _ = diagrams_of("indent.c")
        self.assertEqual(ds[0].title, "schedule")  # 戻り値の型と名前が別の行
        self.assertEqual(
            ds[0].body,
            "flowchart TD\n  subgraph kernel\n    A --> B\n      B --> C\n  end",
        )


class TestLineComments(unittest.TestCase):
    def test_consecutive_line_comments_form_one_block(self):
        ds, ws = diagrams_of("linecomment.c")
        self.assertEqual(ws, [])
        self.assertEqual(len(ds), 1)  # コードの後ろの行コメントは対象外
        self.assertEqual(ds[0].title, "line_func")
        self.assertEqual(ds[0].brief, "行コメントの図")
        self.assertEqual(ds[0].body, "graph LR\n  P --> Q\n    Q --> R")


class TestStringLiterals(unittest.TestCase):
    def test_comment_markers_inside_strings_are_ignored(self):
        ds, ws = diagrams_of("strlit.c")
        self.assertEqual(ws, [])
        self.assertEqual(len(ds), 1)
        self.assertEqual(ds[0].body, "flowchart TD\n  real --> diagram")
        self.assertEqual(ds[0].title, "point_t")  # typedef struct { ... } 名前;


class TestUnclosed(unittest.TestCase):
    def test_unclosed_blocks_warn_and_are_skipped(self):
        ds, ws = diagrams_of("unclosed.c")
        self.assertEqual([d.title for d in ds], ["good"])
        self.assertEqual(len(ws), 2)
        self.assertIn("unclosed.c:2", ws[0])
        self.assertIn("unclosed.c:9", ws[1])


class TestTitleFallback(unittest.TestCase):
    def test_no_following_declaration_uses_file_and_line(self):
        ds, _ = diagrams_of("notitle.c")
        self.assertEqual(ds[0].title, "notitle.c:3")


class TestRender(unittest.TestCase):
    def run_cli(self, *args, cwd=None):
        return subprocess.run(
            [sys.executable, str(HERE.parent / "c2mermaid.py"), *args],
            capture_output=True, text=True, cwd=cwd,
        )

    def test_single_output_has_toc_sorted_sections_and_links(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "docs" / "diagrams.md"
            r = self.run_cli(str(SAMPLES), "-o", str(out))
            self.assertEqual(r.returncode, 0, r.stderr)
            md = out.read_text(encoding="utf-8")
            # ファイルはパスの順、図は行番号の順
            order = [md.index(f"## {p}") for p in ["fence.c", "indent.c", "islands.c", "linecomment.c", "notitle.c", "strlit.c", "sub/doxygen.h", "unclosed.c"]]
            self.assertEqual(order, sorted(order))
            self.assertIn("### page_fault_handler (L6)", md)
            self.assertIn("```mermaid\nflowchart TD\n  A[例外発生]", md)
            # 出力ファイルから元のソースへの相対リンク
            # ツールは実体のパス（resolve）で相対リンクを作る（macOS の /var は /private/var への symlink）
            rel = os.path.relpath((SAMPLES / "fence.c").resolve(), out.resolve().parent)
            self.assertIn(f"]({rel}#L6)", md)
            # 目次
            self.assertIn("- [page_fault_handler (L6)](#", md)
            # 対象外の拡張子
            self.assertNotIn("not --> scanned", md)
            # 閉じ忘れの警告は標準エラーに
            self.assertIn("unclosed.c:2", r.stderr)

    def test_output_is_deterministic(self):
        with tempfile.TemporaryDirectory() as tmp:
            a, b = Path(tmp) / "a.md", Path(tmp) / "b.md"
            self.run_cli(str(SAMPLES), "-o", str(a))
            self.run_cli(str(SAMPLES), "-o", str(b))
            self.assertEqual(a.read_text().replace("a.md", ""), b.read_text().replace("b.md", ""))

    def test_extension_option(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "d.md"
            self.run_cli(str(SAMPLES), "-o", str(out), "--ext", ".txt")
            md = out.read_text(encoding="utf-8")
            self.assertIn("not --> scanned", md)
            self.assertNotIn("page_fault_handler", md)

    def test_per_file_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            outdir = Path(tmp) / "per"
            r = self.run_cli(str(SAMPLES), "-o", str(outdir), "--per-file")
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertTrue((outdir / "fence.c.md").exists())
            self.assertTrue((outdir / "sub" / "doxygen.h.md").exists())
            md = (outdir / "sub" / "doxygen.h.md").read_text(encoding="utf-8")
            rel = os.path.relpath((SAMPLES / "sub" / "doxygen.h").resolve(), (outdir / "sub").resolve())
            self.assertIn(f"]({rel}#L", md)

    def test_no_diagrams_still_writes_a_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "src"
            src.mkdir()
            (src / "plain.c").write_text("int main(void) { return 0; }\n")
            out = Path(tmp) / "out.md"
            r = self.run_cli(str(src), "-o", str(out))
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn("図は見つかりませんでした", out.read_text(encoding="utf-8"))

    def test_check_without_mmdc_warns_and_skips(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "out.md"
            env = dict(os.environ, PATH="/nonexistent")
            r = subprocess.run([sys.executable, str(HERE.parent / "c2mermaid.py"), str(SAMPLES), "-o", str(out), "--check"],
                               capture_output=True, text=True, env=env)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn("mmdc", r.stderr)

    def test_watch_regenerates_on_change(self):
        import time
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "src"
            src.mkdir()
            f = src / "a.c"
            f.write_text("int x;\n")
            out = Path(tmp) / "out.md"
            p = subprocess.Popen([sys.executable, str(HERE.parent / "c2mermaid.py"), str(src), "-o", str(out),
                                  "--watch", "--interval", "0.1"], stderr=subprocess.DEVNULL)
            try:
                deadline = time.time() + 5
                while not out.exists() and time.time() < deadline:
                    time.sleep(0.05)
                self.assertIn("図は見つかりませんでした", out.read_text(encoding="utf-8"))
                time.sleep(0.2)
                f.write_text("/* ```mermaid\n * graph TD\n *   W --> X\n * ```\n */\nvoid watched(void);\n")
                while "watched" not in out.read_text(encoding="utf-8") and time.time() < deadline:
                    time.sleep(0.05)
                self.assertIn("### watched (L1)", out.read_text(encoding="utf-8"))
            finally:
                p.terminate()
                p.wait()


if __name__ == "__main__":
    unittest.main()
