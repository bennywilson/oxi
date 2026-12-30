# Code docs

A code doc is a compact, print-ready PDF of the code changes on the current branch.
When the user asks for one, run `Scripts/code_doc.py` and give the PDF path it prints.

- Whole branch: `python Scripts/code_doc.py`
- Named files: `python Scripts/code_doc.py OxiCombatTasks.h OxiCombatTasks.cpp`. A file may be a repo path, a file name or a bare stem. A stem covers both the header and the source.
- `--full` shows modified files in full instead of as hunks. `--base <branch>` compares against a branch other than main.

The doc compares the working tree, uncommitted changes included, against the merge base with main.
It writes to `Saved/CodeDocs/<branch>[-<stems>].pdf` with an HTML copy beside it, and overwrites an older doc of the same name.

Layout, to save vertical space:

- No `#include` lines.
- Opening braces sit at the end of the line above.
- An if or else with a one-line body sits on one line, braces kept: `if (Spot == nullptr) { return; }`. A join that would pass 150 columns stays on separate lines.
- An else joins the closing brace above it: `} else {`.
- Line numbers in the gutter are the file's own, so they match the source.
- A new file shows in full. A modified file shows its hunks with 6 lines of context, added lines in green and removed lines in red.
- Letter paper with narrow margins. Portrait when the widest line fits at 8 pt, otherwise landscape. The font shrinks to 7 pt before lines wrap.

Change the layout in the script, not by hand-editing a doc.
