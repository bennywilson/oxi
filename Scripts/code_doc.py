"""
Builds a compact, print-ready PDF of the code changes on the current branch.

Usage:  python Scripts/code_doc.py [--base main] [--full] [--out PATH] [FILE ...]

FILE is a repo path, a file name or a bare stem. A stem matches every code file with that stem.
Without FILE, the doc covers every code file that differs from the merge base, uncommitted changes included.

Layout:
- Drops #include lines.
- Moves each opening brace to the end of the line above.
- Puts a single-statement if or else body on the line of its condition, braces kept.
- Joins an else onto the closing brace above it.
- Shows a new file in full and a modified file as hunks. --full shows modified files in full.
- Picks portrait or landscape Letter by the widest line, with narrow margins.
"""

import argparse
import difflib
import html
import re
import shutil
import subprocess
import sys
import tempfile
from datetime import date
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
CODE_EXTENSIONS = (".h", ".hpp", ".inl", ".cpp", ".cs", ".usf", ".ush")
OUT_DIR = REPO / "Saved" / "CodeDocs"

TAB_WIDTH = 4
# Widest line a join may produce (columns, tab = 4)
MAX_JOINED_WIDTH = 150
# Unchanged lines shown around each hunk
CONTEXT_LINES = 6

PAGE_INCHES = (8.5, 11.0)
MARGIN_INCHES = 0.35
FONT_PT = 8.0
MIN_FONT_PT = 7.0
LINE_HEIGHT = 1.15
# Advance width of a Consolas glyph (em)
CHAR_EM = 0.5498

CPP_KEYWORDS = set("""
    alignas alignof auto bool break case catch char class const constexpr consteval const_cast continue decltype default
    delete do double dynamic_cast else enum explicit extern false float for friend goto if inline int long mutable namespace
    new noexcept nullptr operator override final private protected public return short signed sizeof static static_assert
    static_cast struct switch template this throw true try typedef typename union unsigned using virtual void volatile while
    int8 int16 int32 int64 uint8 uint16 uint32 uint64 float4 float3 float2 half
""".split())

TOKEN_RE = re.compile(r"""
    (?P<line_comment>//.*)
  | (?P<block_comment>/\*)
  | (?P<string>"(?:\\.|[^"\\])*")
  | (?P<char>'(?:\\.|[^'\\])+')
  | (?P<number>\b(?:0[xX][0-9a-fA-F]+|\d+\.?\d*(?:[eE][-+]?\d+)?)[fFuUlL]*\b)
  | (?P<ident>[A-Za-z_]\w*)
""", re.VERBOSE)
MACRO_RE = re.compile(r"^[A-Z][A-Z0-9]*(?:_[A-Z0-9]+)+$|^[A-Z]{3,}$|^U(?:PROPERTY|FUNCTION|CLASS|STRUCT|ENUM|INTERFACE)$")
BRANCH_HEAD_RE = re.compile(r"^(?:\}\s*)?(?:else\b|if\b)")


def run_git(*args, check=True):
    """Returns git's stdout for args run in the repo root."""
    result = subprocess.run(["git", *args], cwd=REPO, capture_output=True, text=True, encoding="utf-8")
    if check and result.returncode != 0:
        sys.exit(f"git {' '.join(args)} failed: {result.stderr.strip()}")
    return result.stdout


def to_lines(text):
    """Returns text split into lines without a BOM, line endings or the empty line after a final newline."""
    lines = text.lstrip("\ufeff").replace("\r\n", "\n").replace("\r", "\n").split("\n")
    return lines[:-1] if lines and lines[-1] == "" else lines


def width(text):
    """Returns the display width of text in columns (tab = 4)."""
    return len(text.expandtabs(TAB_WIDTH))


def indent_of(text):
    """Returns the leading whitespace of text."""
    return text[: len(text) - len(text.lstrip())]


def split_comment(text):
    """Returns (code, comment) where comment is a trailing // comment outside literals, or empty."""
    quote = None
    i = 0
    while i < len(text):
        c = text[i]
        if quote:
            if c == "\\":
                i += 1
            elif c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif text.startswith("//", i):
            return text[:i].rstrip(), text[i:]
        i += 1
    return text.rstrip(), ""


def drop_includes(lines):
    """Removes #include lines and the blank line a removal leaves doubled."""
    out = []
    removed = False
    for number, text in lines:
        if re.match(r"\s*#\s*include\b", text):
            removed = True
            continue
        if removed and text.strip() == "" and out and out[-1][1].strip() == "":
            continue
        removed = False
        out.append((number, text))
    return out


def join_open_braces(lines):
    """Moves a line holding only { to the end of the statement line above it."""
    out = []
    for number, text in lines:
        if text.strip() == "{" and out:
            prev_number, prev_text = out[-1]
            code, comment = split_comment(prev_text)
            if code.strip() and not code.lstrip().startswith("#") and code[-1] not in ";{},":
                out[-1] = (prev_number, f"{code} {{" + (f" {comment}" if comment else ""))
                continue
        out.append((number, text))
    return out


def is_single_statement(text):
    """Returns true when text is one complete statement with no braces or trailing comment."""
    code, comment = split_comment(text)
    stripped = code.strip()
    return (not comment and stripped.endswith(";") and "{" not in stripped and "}" not in stripped
            and not stripped.startswith(("#", "//", "/*", "*", "case ", "default")))


def branch_head_index(lines, open_index, close_indent):
    """Returns the index of the line that starts the statement ending at open_index, or -1 when it isn't an if or else."""
    head = open_index
    while head > 0 and len(indent_of(lines[head][1])) > len(close_indent) and lines[head - 1][1].strip():
        head -= 1
    if indent_of(lines[head][1]) != close_indent:
        return -1
    return head if BRANCH_HEAD_RE.match(lines[head][1].lstrip()) else -1


def collapse_single_statement_branches(lines):
    """Joins an if or else with a one-line body onto one line when it fits MAX_JOINED_WIDTH."""
    out = []
    i = 0
    while i < len(lines):
        number, text = lines[i]
        code, comment = split_comment(text)
        if i + 2 < len(lines) and not comment and code.endswith("{"):
            body = lines[i + 1][1]
            close = lines[i + 2][1]
            joined = f"{code} {body.strip()} }}"
            if (close.strip() == "}" and is_single_statement(body) and width(joined) <= MAX_JOINED_WIDTH
                    and branch_head_index(lines, i, indent_of(close)) >= 0):
                out.append((number, joined))
                i += 3
                continue
        if i + 1 < len(lines) and BRANCH_HEAD_RE.match(text.lstrip()) and not comment:
            body = lines[i + 1][1]
            balanced = code.count("(") == code.count(")")
            ends_head = code.endswith(")") or code.strip().endswith("else")
            joined = f"{code} {body.strip()}"
            if (balanced and ends_head and is_single_statement(body) and len(indent_of(body)) > len(indent_of(text))
                    and width(joined) <= MAX_JOINED_WIDTH):
                out.append((number, joined))
                i += 2
                continue
        out.append((number, text))
        i += 1
    return out


def cuddle_else(lines):
    """Joins a line starting with else onto a closing brace alone on the line above."""
    out = []
    for number, text in lines:
        if text.lstrip().startswith("else") and out and out[-1][1].strip() == "}":
            prev_number, prev_text = out[-1]
            out[-1] = (prev_number, f"{prev_text.rstrip()} {text.strip()}")
            continue
        out.append((number, text))
    return out


def compact(text):
    """Returns the compacted (original line number, text) pairs for a file's text."""
    lines = list(enumerate(to_lines(text), start=1))
    for step in (drop_includes, join_open_braces, collapse_single_statement_branches, cuddle_else):
        lines = step(lines)
    return lines


def highlight(lines):
    """Returns each line's text as syntax-highlighted HTML. Block comments carry across lines."""
    out = []
    in_block = False
    for _, text in lines:
        parts = []
        pos = 0
        if text.lstrip().startswith("#") and not in_block:
            out.append(f'<span class="pp">{html.escape(text)}</span>')
            continue
        while pos < len(text):
            if in_block:
                end = text.find("*/", pos)
                stop = len(text) if end < 0 else end + 2
                parts.append(f'<span class="cm">{html.escape(text[pos:stop])}</span>')
                in_block = end < 0
                pos = stop
                continue
            match = TOKEN_RE.search(text, pos)
            if match is None:
                parts.append(html.escape(text[pos:]))
                break
            parts.append(html.escape(text[pos:match.start()]))
            kind = match.lastgroup
            token = match.group()
            if kind == "block_comment":
                in_block = True
                pos = match.start()
                continue
            css = {"line_comment": "cm", "string": "st", "char": "st", "number": "nu"}.get(kind)
            if kind == "ident":
                css = "kw" if token in CPP_KEYWORDS else "ma" if MACRO_RE.match(token) else None
            parts.append(f'<span class="{css}">{html.escape(token)}</span>' if css else html.escape(token))
            pos = match.end()
        out.append("".join(parts))
    return out


def resolve_files(names, candidates):
    """Returns the repo paths named by names. A name is a path, a file name or a stem of candidates."""
    paths = []
    for name in names:
        as_path = Path(name)
        full = as_path if as_path.is_absolute() else REPO / as_path
        if full.is_file():
            paths.append(full.resolve().relative_to(REPO).as_posix())
            continue
        key = name.replace("\\", "/").lower()
        matches = [c for c in candidates if c.lower().endswith("/" + key) or c.lower() == key]
        if not matches and "." not in Path(key).name:
            matches = [c for c in candidates if c.lower().rsplit("/", 1)[-1].rsplit(".", 1)[0] == Path(key).name]
        if not matches:
            sys.exit(f"No file matches {name}")
        if len({c.rsplit(".", 1)[0] for c in matches}) > 1:
            sys.exit(f"{name} matches several files: " + ", ".join(matches))
        paths.extend(matches)
    return list(dict.fromkeys(paths))


def sort_key(path):
    """Orders files by folder and stem, header before source."""
    stem, _, ext = path.rpartition(".")
    rank = CODE_EXTENSIONS.index("." + ext) if "." + ext in CODE_EXTENSIONS else len(CODE_EXTENSIONS)
    return stem.lower(), rank


def build_rows(old_lines, new_lines, full):
    """Returns display rows (kind, number, html) for a diff of compacted lines. Kind is ctx, add, del or gap."""
    old_html = highlight(old_lines)
    new_html = highlight(new_lines)
    if not old_lines:
        return [("ctx", n, h) for (n, _), h in zip(new_lines, new_html)]
    matcher = difflib.SequenceMatcher(None, [t for _, t in old_lines], [t for _, t in new_lines], autojunk=False)
    rows = []
    for tag, i1, i2, j1, j2 in matcher.get_opcodes():
        if tag == "equal":
            keep = range(j1, j2)
            if not full:
                head = range(j1, min(j2, j1 + CONTEXT_LINES)) if j1 > 0 else range(0)
                tail = range(max(j1, j2 - CONTEXT_LINES), j2) if j2 < len(new_lines) else range(0)
                keep = sorted(set(head) | set(tail))
            last = j1 - 1
            for j in keep:
                if j > last + 1:
                    rows.append(("gap", j - last - 1, ""))
                rows.append(("ctx", new_lines[j][0], new_html[j]))
                last = j
            if last < j2 - 1:
                rows.append(("gap", j2 - 1 - last, ""))
            continue
        rows.extend(("del", old_lines[i][0], old_html[i]) for i in range(i1, i2))
        rows.extend(("add", new_lines[j][0], new_html[j]) for j in range(j1, j2))
    return rows


def page_layout(max_columns):
    """Returns (orientation, font size in pt, wraps) that fit max_columns on a Letter page."""
    def fits(page_width, font):
        return max_columns * CHAR_EM * font * 1.02 <= (page_width - 2 * MARGIN_INCHES) * 72

    portrait, landscape = PAGE_INCHES
    if fits(portrait, FONT_PT):
        return "portrait", FONT_PT, False
    if fits(landscape, FONT_PT):
        return "landscape", FONT_PT, False
    font = (landscape - 2 * MARGIN_INCHES) * 72 / (max_columns * CHAR_EM * 1.02)
    return "landscape", max(MIN_FONT_PT, round(font, 2)), font < MIN_FONT_PT


def css_string(text):
    """Returns text quoted as a CSS string."""
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def render_html(title, sections):
    """Returns the HTML document for sections of (path, status, rows)."""
    max_number = max((n for _, _, rows in sections for k, n, _ in rows if k != "gap"), default=1)
    gutter = len(str(max_number)) + 2
    max_code = max((width(html.unescape(re.sub(r"<[^>]+>", "", h))) for _, _, rows in sections for _, _, h in rows), default=80)
    orientation, font, wraps = page_layout(gutter + 1 + max_code)

    page_css = []
    body = []
    for index, (path, status, rows) in enumerate(sections):
        page_css.append(f"@page f{index} {{ @top-left {{ content: {css_string(path)}; }} }}")
        body.append(f'<section class="f{index}">')
        if index == 0:
            body.append(f'<div class="title">{html.escape(title)}</div>')
        body.append(f'<div class="file">{html.escape(path)} <span>{html.escape(status)}</span></div>')
        for kind, number, code in rows:
            if kind == "gap":
                body.append(f'<div class="l gap"><span class="n"></span><span class="c">⋯ {number} unchanged lines</span></div>')
                continue
            mark = {"add": "+", "del": "-"}.get(kind, " ")
            body.append(f'<div class="l {kind}"><span class="n">{number}{mark}</span><span class="c">{code}</span></div>')
        body.append("</section>")

    return f"""<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>{html.escape(title)}</title><style>
@page {{ size: letter {orientation}; margin: {MARGIN_INCHES}in;
  @top-left {{ font: 6.5pt Segoe UI, sans-serif; color: #888; }}
  @bottom-right {{ content: counter(page) " / " counter(pages); font: 6.5pt Segoe UI, sans-serif; color: #888; }} }}
{chr(10).join(page_css)}
{"".join(f"section.f{i} {{ page: f{i}; }}" for i in range(len(sections)))}
* {{ print-color-adjust: exact; -webkit-print-color-adjust: exact; }}
body {{ margin: 0; font: {font}pt/{LINE_HEIGHT} Consolas, "Cascadia Mono", monospace; color: #1a1a1a; }}
.title {{ font: 7pt Segoe UI, sans-serif; color: #666; margin-bottom: 2pt; }}
.file {{ font: bold 8.5pt Segoe UI, sans-serif; border-bottom: 0.5pt solid #999; margin-bottom: 2pt; padding-bottom: 1pt; }}
.file span {{ font-weight: normal; color: #666; }}
.l {{ display: flex; }}
.n {{ flex: none; width: {gutter}ch; padding-right: 1ch; text-align: right; color: #aaa; }}
.c {{ white-space: {"pre-wrap" if wraps else "pre"}; tab-size: {TAB_WIDTH}; min-width: 0; }}
.add {{ background: #e3f6e3; }} .del {{ background: #fbe4e4; }}
.gap .c {{ color: #999; font-style: italic; }}
.kw {{ color: #1f3fbf; }} .ma {{ color: #7a3e9d; }} .st {{ color: #a31515; }} .nu {{ color: #0b7261; }}
.cm {{ color: #3d7a2a; }} .pp {{ color: #808080; }}
</style></head><body>
{chr(10).join(body)}
</body></html>
""", orientation, font


def find_browser(override):
    """Returns the path of a Chromium browser that can print to PDF."""
    candidates = [override] if override else [
        r"C:\Program Files\Google\Chrome\Application\chrome.exe",
        r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe",
        r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
    ]
    for candidate in candidates:
        if candidate and Path(candidate).is_file():
            return candidate
    sys.exit("No Chrome or Edge found. Pass --browser.")


def print_pdf(browser, html_path, pdf_path):
    """Prints html_path to pdf_path with a headless browser on a throwaway profile."""
    with tempfile.TemporaryDirectory() as profile:
        subprocess.run([browser, "--headless=new", "--disable-gpu", "--no-pdf-header-footer", f"--user-data-dir={profile}",
                        f"--print-to-pdf={pdf_path}", html_path.as_uri()], capture_output=True, timeout=120)
    if not pdf_path.is_file():
        sys.exit(f"The browser wrote no PDF to {pdf_path}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", nargs="*", help="Paths, file names or stems. Default: every changed code file.")
    parser.add_argument("--base", default="main", help="Branch to compare against (default: main)")
    parser.add_argument("--full", action="store_true", help="Show modified files in full instead of as hunks")
    parser.add_argument("--out", help="PDF path (default: Saved/CodeDocs/<branch>[-<stems>].pdf)")
    parser.add_argument("--browser", help="Chrome or Edge executable")
    args = parser.parse_args()

    branch = run_git("rev-parse", "--abbrev-ref", "HEAD").strip()
    base = run_git("merge-base", args.base, "HEAD").strip()
    changed = run_git("diff", "--name-only", base).split() + run_git("ls-files", "--others", "--exclude-standard").split()
    changed = [p for p in changed if p.endswith(CODE_EXTENSIONS)]

    if args.files:
        tracked = run_git("ls-files").split() + run_git("ls-files", "--others", "--exclude-standard").split()
        paths = resolve_files(args.files, [p for p in tracked if p.endswith(CODE_EXTENSIONS)])
    else:
        paths = changed
    if not paths:
        sys.exit("No changed code files.")
    paths.sort(key=sort_key)

    sections = []
    original_count = 0
    shown_count = 0
    for path in paths:
        exists_before = subprocess.run(["git", "cat-file", "-e", f"{base}:{path}"], cwd=REPO, capture_output=True).returncode == 0
        old_text = run_git("show", f"{base}:{path}") if exists_before else ""
        file_path = REPO / path
        if not file_path.is_file():
            sections.append((path, "deleted", []))
            continue
        new_text = file_path.read_bytes().decode("utf-8", errors="replace")
        new_lines = compact(new_text)
        old_lines = compact(old_text) if exists_before else []
        if not exists_before:
            status = "new file"
        elif path in changed:
            status = "modified" + (", in full" if args.full else "")
        else:
            status = "unchanged"
        rows = build_rows(old_lines, new_lines, args.full or status == "unchanged")
        original_count += len(to_lines(new_text))
        shown_count += sum(1 for kind, _, _ in rows if kind != "gap")
        sections.append((path, f"{status} · {len(to_lines(new_text))} lines", rows))

    dirty = run_git("status", "--porcelain", "--", *paths).strip() != ""
    title = f"{branch} vs {args.base} ({base[:7]}){' + uncommitted changes' if dirty else ''} · {date.today().isoformat()}"
    document, orientation, font = render_html(title, sections)

    if args.out:
        pdf_path = Path(args.out).resolve()
    else:
        stems = list(dict.fromkeys(Path(p).stem for p in paths)) if args.files else []
        label = "-" + "_".join(stems[:3]) + (f"+{len(stems) - 3}" if len(stems) > 3 else "") if stems else ""
        pdf_path = OUT_DIR / f"{branch.replace('/', '-')}{label}.pdf"
    pdf_path.parent.mkdir(parents=True, exist_ok=True)
    pdf_path.unlink(missing_ok=True)

    with tempfile.TemporaryDirectory() as work:
        html_path = Path(work) / "code_doc.html"
        html_path.write_text(document, encoding="utf-8")
        print_pdf(find_browser(args.browser), html_path, pdf_path)
        shutil.copy(html_path, pdf_path.with_suffix(".html"))

    print(f"{pdf_path}")
    print(f"{len(paths)} files, {original_count} source lines shown as {shown_count}, {orientation}, {font}pt")


if __name__ == "__main__":
    main()
