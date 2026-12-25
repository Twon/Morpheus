#!/usr/bin/env python3
#
# Copyright 2026 Antony Peacock
#
# Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
# documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
# rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
# persons to whom the Software is furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
# Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
# WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
# COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
# OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
#

"""Diff-scoped Clang-Tidy runner for Morpheus pull requests.

Supports two sub-modes:
  --detect: Inspect git diff against --git-diff-ref and print one of:
            'full' (config/workflow changed or ref unavailable),
            'diff' (C/C++ source or header files changed), or
            'skip' (no C/C++ files affected).
  (default): Resolve changed sources and transitively affected translation units
             from compile_commands.json and run clang-tidy (wrapped with
             clang-tidy-cache when available) in parallel.
"""

from __future__ import annotations

import argparse
from collections import defaultdict, deque
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys


SOURCE_EXTENSIONS = {".c", ".cc", ".cpp", ".cxx", ".mm"}
HEADER_EXTENSIONS = {".h", ".hh", ".hpp", ".hxx", ".inl"}
FULL_RUN_TRIGGER_FILES = {
    ".clang-tidy",
    "cmake/modules/FindClangTidy.cmake",
    "cmake/requirements/clang_tidy_requirements.txt",
    ".github/workflows/clang-tidy.yml",
    ".github/scripts/clang_tidy_diff.py",
}
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^">]+)[">]', re.MULTILINE)


def git_ref_exists(source_dir: Path, ref: str) -> bool:
    result = subprocess.run(
        ["git", "rev-parse", "--verify", "--quiet", f"{ref}^{{commit}}"],
        cwd=source_dir,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        check=False,
    )
    return result.returncode == 0


def get_changed_files(source_dir: Path, diff_ref: str) -> list[str]:
    result = subprocess.run(
        ["git", "diff", "--name-only", "--diff-filter=ACMR", f"{diff_ref}...HEAD"],
        cwd=source_dir,
        capture_output=True,
        text=True,
        check=True,
    )
    return [line.strip() for line in result.stdout.splitlines() if line.strip()]


def detect_mode(source_dir: Path, diff_ref: str) -> str:
    if not diff_ref or not git_ref_exists(source_dir, diff_ref):
        return "full"

    changed = get_changed_files(source_dir, diff_ref)
    if any(path in FULL_RUN_TRIGGER_FILES for path in changed):
        return "full"

    cpp_exts = SOURCE_EXTENSIONS | HEADER_EXTENSIONS
    if any(Path(path).suffix.lower() in cpp_exts for path in changed):
        return "diff"

    return "skip"


def _header_keys(rel_path: Path) -> set[str]:
    """Return include-path suffixes (e.g. 'morpheus/core/base/foo.hpp') for a repo header."""
    parts = rel_path.parts
    keys = {rel_path.as_posix()}
    for marker in ("morpheus", "include"):
        if marker in parts:
            idx = parts.index(marker)
            keys.add(Path(*parts[idx:]).as_posix())
    return keys


def find_affected_translation_units(
    source_dir: Path,
    compile_db_path: Path,
    changed_files: list[str],
) -> list[Path]:
    with compile_db_path.open("r", encoding="utf-8") as f:
        entries = json.load(f)

    source_dir_resolved = source_dir.resolve()
    compile_db_files: dict[Path, Path] = {}
    for entry in entries:
        file_path = Path(entry["file"])
        if not file_path.is_absolute():
            file_path = Path(entry["directory"]) / file_path
        resolved = file_path.resolve()
        try:
            rel = resolved.relative_to(source_dir_resolved)
        except ValueError:
            continue
        # Ignore generated files under build/
        if rel.parts and rel.parts[0] == "build":
            continue
        compile_db_files[rel] = resolved

    changed_sources: set[Path] = set()
    changed_headers: set[Path] = set()
    for rel_str in changed_files:
        rel = Path(rel_str)
        suffix = rel.suffix.lower()
        if suffix in SOURCE_EXTENSIONS and rel in compile_db_files:
            changed_sources.add(rel)
        elif suffix in HEADER_EXTENSIONS and (source_dir_resolved / rel).is_file():
            changed_headers.add(rel)

    affected: set[Path] = set(changed_sources)

    if changed_headers:
        # Index repo headers by their include-style paths and build reverse include edges.
        header_by_key: dict[str, set[Path]] = defaultdict(set)
        repo_cpp_files: list[Path] = []
        for root_name in ("libraries", "examples"):
            root = source_dir_resolved / root_name
            if not root.is_dir():
                continue
            for dirpath, _, filenames in os.walk(root):
                for filename in filenames:
                    full = Path(dirpath) / filename
                    suffix = full.suffix.lower()
                    if suffix not in (SOURCE_EXTENSIONS | HEADER_EXTENSIONS):
                        continue
                    rel = full.relative_to(source_dir_resolved)
                    repo_cpp_files.append(rel)
                    if suffix in HEADER_EXTENSIONS:
                        for key in _header_keys(rel):
                            header_by_key[key].add(rel)

        # reverse_includes[header] = set of files that directly #include header
        reverse_includes: dict[Path, set[Path]] = defaultdict(set)
        for rel in repo_cpp_files:
            full = source_dir_resolved / rel
            try:
                text = full.read_text(encoding="utf-8", errors="ignore")
            except OSError:
                continue
            for inc in INCLUDE_RE.findall(text):
                inc_norm = Path(inc).as_posix()
                matched = header_by_key.get(inc_norm)
                if matched:
                    for target in matched:
                        reverse_includes[target].add(rel)
                    continue
                # Also resolve relative includes against the including file's directory.
                rel_candidate = (rel.parent / inc_norm)
                try:
                    rel_resolved = (source_dir_resolved / rel_candidate).resolve().relative_to(source_dir_resolved)
                except ValueError:
                    continue
                if (source_dir_resolved / rel_resolved).is_file():
                    reverse_includes[rel_resolved].add(rel)

        # BFS from changed headers through reverse include graph
        visited: set[Path] = set(changed_headers)
        queue: deque[Path] = deque(changed_headers)
        while queue:
            current = queue.popleft()
            for dependent in reverse_includes.get(current, ()):
                if dependent in visited:
                    continue
                visited.add(dependent)
                if dependent in compile_db_files:
                    affected.add(dependent)
                if dependent.suffix.lower() in HEADER_EXTENSIONS:
                    queue.append(dependent)

    return sorted(compile_db_files[rel] for rel in affected)


def run_clang_tidy_on_file(
    tu: Path,
    build_dir: Path,
    config_file: Path,
    clang_tidy: str,
    clang_tidy_cache: str | None,
) -> tuple[Path, int, str]:
    cmd: list[str] = []
    if clang_tidy_cache:
        cmd.append(clang_tidy_cache)
    cmd.extend([
        clang_tidy,
        f"-p={build_dir}",
        f"--config-file={config_file}",
        str(tu),
    ])
    result = subprocess.run(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        check=False,
    )
    return tu, result.returncode, result.stdout


def main() -> int:
    parser = argparse.ArgumentParser(description="Run Clang-Tidy on PR-affected translation units.")
    parser.add_argument("--source-dir", type=Path, default=Path.cwd())
    parser.add_argument("--git-diff-ref", required=True)
    parser.add_argument("--detect", action="store_true", help="Only print 'full', 'diff', or 'skip'.")
    parser.add_argument("--build-dir", type=Path, help="CMake build directory containing compile_commands.json.")
    parser.add_argument("--config-file", type=Path, help="Path to .clang-tidy config file.")
    parser.add_argument("--clang-tidy", default="clang-tidy")
    parser.add_argument("--no-cache", action="store_true", help="Do not wrap with clang-tidy-cache.")
    parser.add_argument("--jobs", "-j", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--dry-run", action="store_true", help="Print affected TUs without running clang-tidy.")
    args = parser.parse_args()

    source_dir = args.source_dir.resolve()

    if args.detect:
        print(detect_mode(source_dir, args.git_diff_ref))
        return 0

    if not args.build_dir:
        parser.error("--build-dir is required unless --detect is set")

    build_dir = args.build_dir.resolve()
    compile_db_path = build_dir / "compile_commands.json"
    if not compile_db_path.is_file():
        print(f"error: compile_commands.json not found at {compile_db_path}", file=sys.stderr)
        return 1

    config_file = (args.config_file or (source_dir / ".clang-tidy")).resolve()
    changed_files = get_changed_files(source_dir, args.git_diff_ref)
    tus = find_affected_translation_units(source_dir, compile_db_path, changed_files)

    if not tus:
        print("No translation units in compile_commands.json are affected by this diff.")
        return 0

    print(f"Running Clang-Tidy on {len(tus)} affected translation unit(s):")
    for tu in tus:
        print(f"  - {tu.relative_to(source_dir)}")

    if args.dry_run:
        return 0

    clang_tidy_cache = None
    if not args.no_cache:
        for candidate in (
            build_dir / "clang_tidy_venv" / "bin" / "clang-tidy-cache",
            build_dir / "clang_tidy_venv" / "Scripts" / "clang-tidy-cache.exe",
        ):
            if candidate.is_file():
                clang_tidy_cache = str(candidate)
                break
        if not clang_tidy_cache:
            clang_tidy_cache = shutil.which("clang-tidy-cache")
    if clang_tidy_cache:
        print(f"Using cache wrapper: {clang_tidy_cache}")

    failed = 0
    with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as executor:
        futures = [
            executor.submit(
                run_clang_tidy_on_file,
                tu,
                build_dir,
                config_file,
                args.clang_tidy,
                clang_tidy_cache,
            )
            for tu in tus
        ]
        for future in as_completed(futures):
            tu, returncode, output = future.result()
            if output.strip():
                print(output, end="" if output.endswith("\n") else "\n")
            if returncode != 0:
                failed += 1
                print(f"Clang-Tidy failed for {tu.relative_to(source_dir)} (exit {returncode})", file=sys.stderr)

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
