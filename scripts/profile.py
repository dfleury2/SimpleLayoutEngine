#!/usr/bin/env python3
"""CPU profile of sle-bench with gperftools (Linux), to run by hand.

Builds sle-bench in build/profile (Release, -g -fno-omit-frame-pointer, separate from build/Release), runs it
with libprofiler preloaded on each input, then prints the hottest functions with google-pprof. One profile per
input: a .layout file, a directory (all its .layout files in one profile) or a synthetic list of N rows
(--rows, the same list as scripts/bench.py). Profiles in build/profile/results/<name>.prof.

    python scripts/profile.py                          # examples/ and a list of 5000 rows
    python scripts/profile.py examples/10-player.layout --rows
    python scripts/profile.py --rows 1000 --svg        # + call graph <name>.svg (graphviz)
    python scripts/profile.py --no-build --top 60 --cum

Needs gperftools: sudo apt install google-perftools libgoogle-perftools-dev (and graphviz for --svg).
In the reports, timer_settime, _dl_mcount_wrapper or __default_morecore are malloc/free internals: the libc is
stripped and pprof shows the nearest exported symbol. The sampling rate is capped by the kernel timer (often
near 250 per second): count the samples ("Total: N samples") before trusting a small percentage.

To explore a profile afterwards:
    google-pprof --web build/profile/build/Release/sle-bench build/profile/results/examples.prof
    google-pprof --text --focus=FontMetrics build/profile/build/Release/sle-bench build/profile/results/list-5000.prof

Only standard Python 3.8+: no package to install.
"""

import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True   # no scripts/__pycache__ for the import of bench
from bench import ROOT, write_lists   # noqa: E402

PROFILE_DIR = ROOT / "build" / "profile"
BUILD_DIR = PROFILE_DIR / "build" / "Release"   # cmake_layout under the Conan output folder
BENCH = BUILD_DIR / "sle-bench"
LIBPROFILER_CANDIDATES = ["/usr/lib/x86_64-linux-gnu/libprofiler.so.0", "/usr/lib/x86_64-linux-gnu/libprofiler.so",
                          "/usr/lib64/libprofiler.so.0", "/usr/lib/libprofiler.so.0", "/usr/local/lib/libprofiler.so.0"]
FLAGS = "-g -fno-omit-frame-pointer"


def run(command, **kwargs):
    print("$ " + " ".join(map(str, command)), flush=True)
    subprocess.run(list(map(str, command)), check=True, **kwargs)


def cmake_version(cmake):
    try:
        out = subprocess.run([cmake, "--version"], capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError):
        return None
    match = re.search(r"(\d+)\.(\d+)\.(\d+)", out)
    return tuple(map(int, match.groups())) if match else None


def find_cmake(requested):
    """CMake 4 or later (required by CMakeLists.txt): the one given, the one of the PATH, else one of the Conan cache."""
    if requested:
        return requested
    candidates = [c for c in [shutil.which("cmake")] if c]
    candidates += glob.glob(str(Path.home() / ".conan2" / "p" / "cmake*" / "p" / "bin" / "cmake"))
    found = [(v, c) for c in candidates if (v := cmake_version(c)) and v >= (4, 0, 0)]
    if not found:
        sys.exit("CMake 4 or later not found: give it with --cmake PATH")
    return max(found)[1]


def build(cmake, profile):
    """sle-bench with symbols and frame pointers, in build/profile: Conan install once, then incremental builds."""
    if not (BUILD_DIR / "generators" / "conan_toolchain.cmake").exists():
        run(["conan", "install", ".", "-pr", profile, "-b", "missing", "-of", PROFILE_DIR, "-o", "&:with_viewer=True",
             "-c", "tools.cmake.cmaketoolchain:user_presets=",   # leaves CMakeUserPresets.json untouched
             "-c", f"tools.build:cxxflags={FLAGS.split()!r}", "-c", f"tools.build:cflags={FLAGS.split()!r}"], cwd=ROOT)
    if not (BUILD_DIR / "CMakeCache.txt").exists():
        run([cmake, "-S", ROOT, "-B", BUILD_DIR, "-G", "Unix Makefiles",
             f"-DCMAKE_TOOLCHAIN_FILE={BUILD_DIR / 'generators' / 'conan_toolchain.cmake'}",
             "-DCMAKE_POLICY_DEFAULT_CMP0091=NEW", "-DCMAKE_BUILD_TYPE=Release"])
    run([cmake, "--build", BUILD_DIR, "--target", "sle-bench", "-j", str(os.cpu_count() or 2)])


def find_libprofiler():
    for candidate in LIBPROFILER_CANDIDATES:
        if Path(candidate).exists():
            return candidate
    return None


def profile(name, inputs, frames, args, libprofiler, pprof, results):
    """Runs sle-bench on `inputs` under the profiler, writes results/<name>.prof, prints the report."""
    prof = results / f"{name}.prof"
    env = dict(os.environ, LD_PRELOAD=libprofiler, CPUPROFILE=str(prof), CPUPROFILE_FREQUENCY=str(args.frequency))
    print(f"\n=== {name}", flush=True)
    subprocess.run([str(BENCH), "--frames", str(frames), "--size", args.size, *map(str, inputs)], env=env, check=True)
    report = [pprof, "--text"] + (["--cum"] if args.cum else []) + [str(BENCH), str(prof)]
    out = subprocess.run(report, capture_output=True, text=True, check=True).stdout.splitlines()
    print("\n".join(out[:args.top + 1]), flush=True)   # header line "Total: N samples", then the functions
    if args.svg:
        svg = prof.with_suffix(".svg")
        with svg.open("w", encoding="utf-8") as f:
            subprocess.run([pprof, "--svg", "--nodefraction=0.01", str(BENCH), str(prof)], stdout=f,
                           stderr=subprocess.DEVNULL, check=True)
        print(f"call graph: {svg.relative_to(ROOT)}")
    print(f"profile: {prof.relative_to(ROOT)}")


def main():
    if not sys.platform.startswith("linux"):
        sys.exit("gperftools profiling: Linux only")
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("inputs", nargs="*", type=Path,
                        help=".layout files or directories, one profile each (default: examples/)")
    parser.add_argument("--rows", type=int, nargs="*", default=[5000],
                        help="rows of the synthetic lists, one profile each (default: 5000; none: --rows)")
    parser.add_argument("--frames", type=int, default=1000,
                        help="measured interactive frames per .layout file (default: 1000)")
    parser.add_argument("--list-frames", type=int, default=50,
                        help="measured interactive frames per synthetic list (default: 50)")
    parser.add_argument("--size", default="1280x800", help="drawing rectangle, WIDTHxHEIGHT (default: 1280x800)")
    parser.add_argument("--frequency", type=int, default=1000,
                        help="samples per second asked (default: 1000; the kernel timer often caps it near 250)")
    parser.add_argument("--top", type=int, default=40, help="functions shown per report (default: 40)")
    parser.add_argument("--cum", action="store_true", help="sort the report by cumulative time (callees included)")
    parser.add_argument("--svg", action="store_true", help="also write the call graph <name>.svg (needs graphviz)")
    parser.add_argument("--no-build", action="store_true", help="use build/profile as it is, without building")
    parser.add_argument("--cmake", help="CMake 4 executable (default: PATH, then the Conan cache)")
    parser.add_argument("--profile", default="default", help="Conan profile of the first build (default: default)")
    args = parser.parse_args()

    libprofiler = find_libprofiler()
    pprof = shutil.which("google-pprof") or shutil.which("pprof")
    if not libprofiler or not pprof:
        sys.exit("gperftools not found: sudo apt install google-perftools libgoogle-perftools-dev")
    if args.svg and not shutil.which("dot"):
        sys.exit("--svg needs graphviz: sudo apt install graphviz")

    if not args.no_build:
        build(find_cmake(args.cmake), args.profile)
    if not BENCH.exists():
        sys.exit(f"{BENCH.relative_to(ROOT)} not found: run without --no-build")

    results = PROFILE_DIR / "results"
    results.mkdir(parents=True, exist_ok=True)
    inputs = args.inputs or [ROOT / "examples"]
    with tempfile.TemporaryDirectory(prefix="sle-profile-") as tmp:
        lists = write_lists(Path(tmp), args.rows)
        for path in inputs:
            profile(path.stem if path.is_file() else path.resolve().name, [path], args.frames, args, libprofiler, pprof, results)
        for layout in lists:
            profile(layout.stem, [layout], args.list_frames, args, libprofiler, pprof, results)


if __name__ == "__main__":
    main()
