#!/usr/bin/env python3
"""Time per frame of SimpleLayoutEngine, to run by hand from time to time.

Runs sle-bench (built with the viewer, SIMPLE_LAYOUT_BUILD_VIEWER) on the examples of examples/
and on synthetic lists of N rows (Label, Toggle and Button per row), generated in a temporary
directory. Columns, in milliseconds: load (Engine::load_file), frame (Engine::frame with Dear
ImGui), then the three stages of a static frame (build, layout, draw); us/node: frame / nodes.

    python scripts/bench.py
    python scripts/bench.py --rows 1000 5000 --frames 50
    python scripts/bench.py --history bench.csv     # appends the results, with date and commit
    python scripts/bench.py examples/10-player.layout

Only standard Python 3.8+: no package to install.
"""

import argparse
import csv
import datetime
import io
import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
COLUMNS = ["file", "nodes", "load_ms", "frame_ms", "build_ms", "layout_ms", "draw_ms", "us_per_node"]

LIST_LAYOUT = """// Synthetic list of the bench: one row per item.
Scroll #main {
    Column {
        gap: 2px;
        for $item in $items {
            Row {
                gap: 4px;
                Label { text: "{$item.name} ({$item.n})"; grow: 1; }
                Toggle { value: $item.on; text: "on"; }
                Button { text: "Play"; }
            }
        }
    }
}
"""


def find_bench(config):
    """Path of sle-bench in build/<config>, or None."""
    name = "sle-bench.exe" if sys.platform == "win32" else "sle-bench"
    candidate = ROOT / "build" / config / name
    if candidate.exists():
        return candidate
    found = sorted((ROOT / "build").glob(f"**/{config}/**/{name}")) + sorted((ROOT / "build").glob(f"**/{name}"))
    return found[0] if found else None


def write_lists(directory, rows):
    """list-<n>.layout and list-<n>.json for each n, paths of the layouts."""
    paths = []
    for n in rows:
        layout = directory / f"list-{n}.layout"
        layout.write_text(LIST_LAYOUT, encoding="utf-8")
        items = [{"name": f"Track {i}", "n": i, "on": i % 2 == 0} for i in range(n)]
        layout.with_suffix(".json").write_text(json.dumps({"items": items}), encoding="utf-8")
        paths.append(layout)
    return paths


def commit():
    """Short hash of HEAD, with '+' if the working tree has changes; '' outside of git."""
    try:
        head = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, capture_output=True, text=True, check=True)
        status = subprocess.run(["git", "status", "--porcelain", "--untracked-files=no"], cwd=ROOT, capture_output=True,
                                text=True, check=True)
        return head.stdout.strip() + ("+" if status.stdout.strip() else "")
    except (OSError, subprocess.CalledProcessError):
        return ""


def print_table(rows):
    widths = [max(len(c), *(len(r[i]) for r in rows)) for i, c in enumerate(COLUMNS)]
    for line in [COLUMNS] + rows:
        cells = [line[0].ljust(widths[0])] + [cell.rjust(w) for cell, w in zip(line[1:], widths[1:])]
        print("  ".join(cells))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("files", nargs="*", type=Path, help=".layout files or directories (default: examples/)")
    parser.add_argument("--config", default="Release", help="build configuration (default: Release)")
    parser.add_argument("--frames", type=int, default=200, help="measured interactive frames per file (default: 200)")
    parser.add_argument("--size", default="1280x800", help="drawing rectangle, WIDTHxHEIGHT (default: 1280x800)")
    parser.add_argument("--rows", type=int, nargs="*", default=[100, 1000, 5000],
                        help="rows of the synthetic lists (default: 100 1000 5000; none: --rows)")
    parser.add_argument("--history", type=Path, help="CSV file to which the results are appended")
    args = parser.parse_args()

    bench = find_bench(args.config)
    if bench is None:
        sys.exit(f"sle-bench not found in {ROOT / 'build'}: build it with the viewer, for instance\n"
                 f"  cmake --build --config {args.config} --preset conan-{args.config.lower()} --target sle-bench")

    inputs = [str(p) for p in args.files] or [str(ROOT / "examples")]
    results = []
    failed = False
    with tempfile.TemporaryDirectory(prefix="sle-bench-") as tmp:
        lists = write_lists(Path(tmp), args.rows)
        command = [str(bench), "--csv", "--frames", str(args.frames), "--size", args.size, *inputs, *map(str, lists)]
        print(f"{bench.relative_to(ROOT)}: {args.frames} frames, {args.size}", flush=True)
        # sle-bench writes one row per file as soon as it is measured: read them as they come, to show the
        # progress (the large lists take tens of seconds).
        with subprocess.Popen(command, stdout=subprocess.PIPE, text=True) as run:
            for line in run.stdout:
                for row in csv.reader(io.StringIO(line)):
                    if row:
                        results.append(row)
                        print(f"  {row[0]}: {row[3]} ms/frame", flush=True)
        failed = run.returncode != 0

    if results:
        print_table(results)
    if args.history and results:
        new = not args.history.exists()
        date = datetime.datetime.now().isoformat(timespec="seconds")
        version = commit()
        with args.history.open("a", newline="", encoding="utf-8") as f:
            writer = csv.writer(f)
            if new:
                writer.writerow(["date", "commit", "config", "size"] + COLUMNS)
            for row in results:
                writer.writerow([date, version, args.config, args.size] + row)
        print(f"appended to {args.history}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
