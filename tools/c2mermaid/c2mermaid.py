#!/usr/bin/env python3
"""C のソースコメントに書いた Mermaid 図を抜き出して、Markdown にまとめる。

使い方: c2mermaid.py <入力dir> [-o 出力パス] [--per-file] [--ext .c,.h,.S] [--check] [--watch]

処理の流れ（詳細は README.md）:
  1. lex: 1 文字ずつ読む状態機械で、コメントを取り出し、コメントと文字列を空白にした「コードだけの本文」を作る
  2. clean: コメント記号（行頭の ` * `、`//`）を 1 組だけ取り除く。図の中身は共通の字下げだけを取り除く
  3. find: 整えた行から ```mermaid 〜 ```、@mermaid 〜 @endmermaid（\\mermaid も可）、
     mermaid 〜 end-mermaid（VS Code 拡張 Mermaid Islands の書き方）を探す
  4. title: コメントが閉じた後のコードから、最初の関数・構造体・マクロの名前を探す
  5. render: パスと行番号の順に並べ、目次と元のソースへの相対リンクを付けて書く

標準ライブラリだけを使う（Python 3.10 以上）。
"""
from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import textwrap
import time
from dataclasses import dataclass
from pathlib import Path

DEFAULT_EXTS = (".c", ".h")


@dataclass
class Comment:
    """ソース中のコメント 1 つ（連続した行コメントはまとめて 1 つ）。"""

    lines: list[tuple[int, str]]  # (元のソースの行番号, コメント記号を除いた行)
    end_offset: int  # コメントが閉じた直後の位置（見出しの検索の開始位置）


@dataclass
class Diagram:
    path: Path
    line: int  # 図の開始（```mermaid か @mermaid）の行番号
    title: str
    brief: str | None
    body: str


# ---------------------------------------------------------------- 1. lex


def lex(text: str) -> tuple[list[Comment], str]:
    """コメントの一覧と、コメントと文字列・文字リテラルを空白にした本文（改行は残す）を返す。

    状態: コード / ブロックコメント / 行コメント / 文字列 / 文字リテラル。
    文字列の中の `/*` や `//` は文字列の状態で読むので、コメントとして扱わない。
    """
    comments: list[Comment] = []
    masked = list(text)
    n = len(text)
    i = 0
    line = 1
    # 連続した行コメントをまとめるための作業領域
    pending_line_comments: list[tuple[int, str]] = []
    pending_end = 0
    last_line_comment_line = -10

    def blank(a: int, b: int) -> None:
        for k in range(a, b):
            if masked[k] != "\n":
                masked[k] = " "

    def flush_line_comments() -> None:
        nonlocal pending_line_comments
        if pending_line_comments:
            comments.append(Comment(pending_line_comments, pending_end))
            pending_line_comments = []

    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if c == "\n":
            line += 1
            i += 1
        elif c == "/" and nxt == "*":
            flush_line_comments()
            end = text.find("*/", i + 2)
            close = n if end < 0 else end + 2
            body = text[i + 2 : (n if end < 0 else end)]
            comments.append(Comment(clean_block(body, line), close))
            blank(i, close)
            line += text.count("\n", i, close)
            i = close
        elif c == "/" and nxt == "/":
            eol = text.find("\n", i)
            eol = n if eol < 0 else eol
            line_start = text.rfind("\n", 0, i) + 1
            starts_line = text[line_start:i].strip() == ""
            if starts_line:
                if line != last_line_comment_line + 1:
                    flush_line_comments()
                pending_line_comments.append((line, clean_line_comment(text[i + 2 : eol])))
                pending_end = eol
                last_line_comment_line = line
            else:
                # コードの後ろの行コメントは図の対象にしない。行コメントのまとまりもここで切れる
                flush_line_comments()
            blank(i, eol)
            i = eol
        elif c in "\"'":
            flush_line_comments()
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            close = min(j + 1, n)
            blank(i + 1, close - 1 if j < n and text[j] == c else close)
            i = close
        else:
            if not c.isspace():
                flush_line_comments()
            i += 1
    flush_line_comments()
    return comments, "".join(masked)


# ---------------------------------------------------------------- 2. clean

_BLOCK_PREFIX = re.compile(r"^[ \t]*\*(?!/) ?")


def clean_block(body: str, first_line: int) -> list[tuple[int, str]]:
    """`/* ... */` の中身の各行から、行頭の ` * ` を 1 組だけ取り除く。

    1 行目は `/**`・`/*!` の `*`・`!` を取り除く。`*` のない行は字下げを残す（後で共通の字下げだけを除く）。
    """
    out = []
    for k, raw in enumerate(body.split("\n")):
        if k == 0:
            s = re.sub(r"^[*!]+", "", raw)
            s = s[1:] if s.startswith(" ") else s
        else:
            s = _BLOCK_PREFIX.sub("", raw, count=1)
        out.append((first_line + k, s.rstrip()))
    return out


def clean_line_comment(after_slashes: str) -> str:
    """`//` の後ろの文字列から、`///`・`//!` の 3 文字目と、続く空白 1 つを取り除く。"""
    s = after_slashes
    if s[:1] in ("/", "!"):
        s = s[1:]
    if s.startswith(" "):
        s = s[1:]
    return s.rstrip()


# ---------------------------------------------------------------- 3. find

_FENCE_OPEN = re.compile(r"^\s*```\s*mermaid\s*$")
_FENCE_CLOSE = re.compile(r"^\s*```\s*$")
_DOXY_OPEN = re.compile(r"^\s*[@\\]mermaid\b")
_DOXY_CLOSE = re.compile(r"^\s*[@\\]endmermaid\b")
# VS Code 拡張 Mermaid Islands（primenumber/vscode-mermaid-islands 0.2.0）の書き方: `// mermaid` 〜 `// end-mermaid`。
# 拡張の正規表現は `//\s*mermaid\s*\n` で、行の途中の `// mermaid` にも反応するが、ここでは行全体がマーカーの行だけを取る。
_ISLAND_OPEN = re.compile(r"^\s*mermaid\s*$")
_ISLAND_CLOSE = re.compile(r"^\s*end-mermaid\b")
_BRIEF = re.compile(r"^\s*[@\\]brief\s+(.*)$")
_COMMAND = re.compile(r"^\s*[@\\]\w+")


def find_brief(lines: list[tuple[int, str]]) -> str | None:
    """`@brief` の文章（空行・次のコマンド・図の開始まで続く行を空白でつなぐ）。"""
    for k, (_, s) in enumerate(lines):
        m = _BRIEF.match(s)
        if not m:
            continue
        parts = [m.group(1).strip()]
        for _, cont in lines[k + 1 :]:
            if not cont.strip() or _COMMAND.match(cont) or _FENCE_OPEN.match(cont) or _ISLAND_OPEN.match(cont):
                break
            parts.append(cont.strip())
        return " ".join(p for p in parts if p)
    return None


def find_blocks(lines: list[tuple[int, str]], where: str) -> tuple[list[tuple[int, str]], list[str]]:
    """図の (開始行, 中身) の一覧と、閉じていないブロックの警告を返す。"""
    blocks: list[tuple[int, str]] = []
    warnings: list[str] = []
    k = 0
    while k < len(lines):
        lineno, s = lines[k]
        close = (
            _FENCE_CLOSE if _FENCE_OPEN.match(s)
            else _DOXY_CLOSE if _DOXY_OPEN.match(s)
            else _ISLAND_CLOSE if _ISLAND_OPEN.match(s)
            else None
        )
        if close is None:
            k += 1
            continue
        end = next((j for j in range(k + 1, len(lines)) if close.match(lines[j][1])), None)
        if end is None:
            warnings.append(f"{where}:{lineno}: 閉じていない mermaid ブロックを読み飛ばしました")
            break  # 同じコメントの残りは、閉じていないブロックの中身とみなす
        body = textwrap.dedent("\n".join(t for _, t in lines[k + 1 : end])).strip("\n")
        blocks.append((lineno, body))
        k = end + 1
    return blocks, warnings


# ---------------------------------------------------------------- 4. title

_IDENT = r"[A-Za-z_]\w*"


def find_title(code: str) -> str | None:
    """コメントの直後のコード（コメント・文字列を空白にしたもの）から、関数・構造体・マクロの名前を探す。"""
    pos = 0
    while True:
        m = re.compile(r"\S").search(code, pos)
        if not m:
            return None
        pos = m.start()
        if code[pos] == "#":  # プリプロセッサの行: #define なら名前、それ以外は読み飛ばす
            eol = code.find("\n", pos)
            directive = code[pos : (len(code) if eol < 0 else eol)]
            d = re.match(rf"#\s*define\s+({_IDENT})", directive)
            if d:
                return d.group(1)
            if eol < 0:
                return None
            pos = eol + 1
            continue
        break
    stop = re.compile(r"[;{]").search(code, pos)
    if not stop:
        return None
    head = code[pos : stop.start()]
    if re.match(r"\s*typedef\b", head) and code[stop.start()] == "{":
        # typedef struct { ... } 名前;  → 対応する } の後ろの名前
        depth, k = 0, stop.start()
        while k < len(code):
            depth += {"{": 1, "}": -1}.get(code[k], 0)
            if depth == 0:
                break
            k += 1
        after = re.match(rf"\s*({_IDENT})\s*;", code[k + 1 :])
        return after.group(1) if after else None
    fn = re.search(rf"({_IDENT})\s*\(", head)
    if fn and not re.match(r"\s*typedef\b", head):
        return fn.group(1)
    tag = re.search(rf"\b(?:struct|union|enum)\s+({_IDENT})", head)
    if tag:
        return tag.group(1)
    td = re.match(rf"\s*typedef\b.*?({_IDENT})\s*$", head, re.S)
    if td:
        return td.group(1)
    return None


def find_diagrams(path: Path, text: str, display: str | None = None) -> tuple[list[Diagram], list[str]]:
    """1 つのファイルの図と警告。display は警告とタイトルの代わりに使う表示名（省略時は path）。"""
    where = display or str(path)
    comments, code = lex(text)
    diagrams: list[Diagram] = []
    warnings: list[str] = []
    for cm in comments:
        blocks, ws = find_blocks(cm.lines, where)
        warnings += ws
        if not blocks:
            continue
        brief = find_brief(cm.lines)
        title = find_title(code[cm.end_offset :])
        for lineno, body in blocks:
            diagrams.append(Diagram(path, lineno, title or f"{Path(where).name}:{lineno}", brief, body))
    return diagrams, warnings


# ---------------------------------------------------------------- 5. render


def collect(root: Path, exts: tuple[str, ...]) -> list[Path]:
    """root の下の対象の拡張子のファイルを、パスの順に返す（. で始まるディレクトリは見ない）。"""
    files = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(d for d in dirnames if not d.startswith("."))
        files += [Path(dirpath) / f for f in sorted(filenames) if os.path.splitext(f)[1] in exts]
    return sorted(files, key=lambda p: p.relative_to(root).as_posix())


def slug(text: str, used: dict[str, int]) -> str:
    """GitHub の見出しのアンカーと同じ規則（小文字、英数字・_・- と非 ASCII 以外を除く、空白は -、重複は -1 …）。"""
    s = "".join(ch for ch in text.lower() if ch.isalnum() or ch in " -_" or ord(ch) > 127).replace(" ", "-")
    n = used.get(s, 0)
    used[s] = n + 1
    return s if n == 0 else f"{s}-{n}"


def render(diagrams: list[Diagram], root: Path, out_file: Path, files_scanned: int, exts: tuple[str, ...]) -> str:
    """Markdown の本文を返す。diagrams はパスと行番号の順に並べ直す（出力を毎回同じにするため）。"""
    diagrams = sorted(diagrams, key=lambda d: (d.path.relative_to(root).as_posix(), d.line))
    lines = ["# Mermaid 図の一覧", "", "<!-- c2mermaid.py で生成。直接編集しない -->", ""]
    if not diagrams:
        lines += [f"図は見つかりませんでした（対象: `{root.as_posix()}` の {', '.join(exts)}、{files_scanned} ファイル）。", ""]
        return "\n".join(lines)
    used: dict[str, int] = {}
    by_file: dict[str, list[Diagram]] = {}
    for d in diagrams:
        by_file.setdefault(d.path.relative_to(root).as_posix(), []).append(d)
    anchors = {}
    for rel, ds in by_file.items():
        anchors[rel] = slug(rel, used)
        for d in ds:
            anchors[(rel, d.line)] = slug(f"{d.title} (L{d.line})", used)
    lines += ["## 目次", ""]
    for rel, ds in by_file.items():
        lines.append(f"- [{rel}](#{anchors[rel]})")
        lines += [f"  - [{d.title} (L{d.line})](#{anchors[(rel, d.line)]})" for d in ds]
    lines.append("")
    for rel, ds in by_file.items():
        lines += [f"## {rel}", ""]
        for d in ds:
            link = os.path.relpath(d.path, out_file.parent).replace(os.sep, "/")
            lines += [f"### {d.title} (L{d.line})", "", f"[{rel}#L{d.line}]({link}#L{d.line})", ""]
            if d.brief:
                lines += [d.brief, ""]
            lines += ["```mermaid", d.body, "```", ""]
    return "\n".join(lines)


def scan(root: Path, exts: tuple[str, ...]) -> tuple[list[Diagram], list[str], int]:
    files = collect(root, exts)
    diagrams, warnings = [], []
    for f in files:
        ds, ws = find_diagrams(f, f.read_text(encoding="utf-8", errors="replace"), f.relative_to(root).as_posix())
        diagrams += ds
        warnings += ws
    return diagrams, warnings, len(files)


def write_outputs(root: Path, out: Path, per_file: bool, exts: tuple[str, ...]) -> list[Diagram]:
    diagrams, warnings, nfiles = scan(root, exts)
    for w in warnings:
        print(f"warning: {w}", file=sys.stderr)
    if per_file:
        by_path: dict[Path, list[Diagram]] = {}
        for d in diagrams:
            by_path.setdefault(d.path, []).append(d)
        for path, ds in by_path.items():
            target = out / (path.relative_to(root).as_posix() + ".md")
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(render(ds, root, target, 1, exts), encoding="utf-8")
        if not diagrams:
            out.mkdir(parents=True, exist_ok=True)
            (out / "README.md").write_text(render([], root, out / "README.md", nfiles, exts), encoding="utf-8")
    else:
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(render(diagrams, root, out, nfiles, exts), encoding="utf-8")
    print(f"{len(diagrams)} diagrams from {nfiles} files -> {out}", file=sys.stderr)
    return diagrams


def check(diagrams: list[Diagram], root: Path) -> int:
    """mmdc（mermaid-cli）で各図の構文を確かめる。なければ警告だけ出して 0 を返す。"""
    mmdc = shutil.which("mmdc")
    if not mmdc:
        print("warning: mmdc（mermaid-cli）が見つからないので --check を飛ばしました", file=sys.stderr)
        return 0
    errors = 0
    with tempfile.TemporaryDirectory() as tmp:
        for k, d in enumerate(diagrams):
            src = Path(tmp) / f"d{k}.mmd"
            src.write_text(d.body, encoding="utf-8")
            r = subprocess.run([mmdc, "-q", "-i", str(src), "-o", str(src.with_suffix(".svg"))], capture_output=True, text=True)
            if r.returncode != 0:
                errors += 1
                msg = (r.stderr.strip().splitlines() or ["(詳細なし)"])[0]
                print(f"error: {d.path.relative_to(root).as_posix()}:{d.line}: mermaid の構文エラー: {msg}", file=sys.stderr)
    return 1 if errors else 0


def snapshot(root: Path, exts: tuple[str, ...]) -> dict[str, tuple[int, int]]:
    return {f.as_posix(): (f.stat().st_mtime_ns, f.stat().st_size) for f in collect(root, exts)}


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="C のソースコメントの Mermaid 図を Markdown にまとめる")
    ap.add_argument("input", type=Path, help="走査する入力ディレクトリ（再帰的）")
    ap.add_argument("-o", "--output", type=Path, help="出力パス（既定: docs/diagrams.md、--per-file なら docs/diagrams/）")
    ap.add_argument("--per-file", action="store_true", help="ソースファイルごとに .md を作る")
    ap.add_argument("--ext", default=",".join(DEFAULT_EXTS), help="対象の拡張子（カンマ区切り。既定: .c,.h）")
    ap.add_argument("--check", action="store_true", help="mmdc があれば各図の構文を確かめる")
    ap.add_argument("--watch", action="store_true", help="ファイルが変わるたびに作り直す（ポーリング）")
    ap.add_argument("--interval", type=float, default=1.0, help="--watch のポーリングの間隔（秒）")
    args = ap.parse_args(argv)

    root = args.input.resolve()
    if not root.is_dir():
        print(f"error: {args.input} はディレクトリではありません", file=sys.stderr)
        return 2
    exts = tuple(e if e.startswith(".") else "." + e for e in (x.strip() for x in args.ext.split(",")) if e)
    out = (args.output or Path("docs/diagrams" if args.per_file else "docs/diagrams.md")).resolve()

    diagrams = write_outputs(root, out, args.per_file, exts)
    status = check(diagrams, root) if args.check else 0
    if not args.watch:
        return status
    last = snapshot(root, exts)
    print(f"watching {root}（Ctrl-C で終了）", file=sys.stderr)
    try:
        while True:
            time.sleep(args.interval)
            now = snapshot(root, exts)
            if now != last:
                last = now
                diagrams = write_outputs(root, out, args.per_file, exts)
                if args.check:
                    check(diagrams, root)
    except KeyboardInterrupt:
        return status


if __name__ == "__main__":
    sys.exit(main())
