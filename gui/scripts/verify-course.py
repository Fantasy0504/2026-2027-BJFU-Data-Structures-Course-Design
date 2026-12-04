#!/usr/bin/env python3
"""Run the original regressions for course stages 1–21 on a POSIX CPU host."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[2]
TESTS = (
    "01_storage/test_storage.py", "02_delete/test_delete.py", "03_modify/test_modify.py",
    "04_sequential_search/test_search.py", "05_binary_search/test_search.py", "06_bst_search/test_search.py",
    "07_btree_search/test_search.py", "08_trie_search/test_search.py",
    "09_open_addressing/test_search.py", "10_chaining/test_search.py",
    "11_insertion_sort/test_sort.py", "12_quick_sort/test_sort.py", "13_heap_sort/test_heap.py",
    "14_merge_sort/test_merge.py", "15_entity_recognition/test_entity.py", "16_relation_extraction/test_relation.py",
    "17_knowledge_graph/test_graph.py", "18_stock_recommendation/test_recommendation.py",
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data-dir", type=Path, default=ROOT / "demo-data")
    parser.add_argument("--output", type=Path, default=ROOT / "gui/build/phase07/course")
    parser.add_argument("--json-archive", type=Path, help="Local nlohmann/json archive for the original stage 21 build")
    args = parser.parse_args()
    data = args.data_dir.resolve(strict=True)
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    candidates = [args.json_archive] if args.json_archive else [ROOT / "build/level21-deps/json-3.12.0.tar.xz"]
    archive = [f"-DLEVEL21_JSON_ARCHIVE={path.resolve()}" for path in candidates if path.is_file()]
    if args.json_archive and not archive:
        parser.error("--json-archive must name an existing file")
    env = {name: value for name, value in os.environ.items()
           if name not in ("LLM_API_KEY", "LLM_BASE_URL", "LLM_MODEL")}
    env.update(ASAN_OPTIONS="detect_leaks=0:halt_on_error=1", UBSAN_OPTIONS="halt_on_error=1")

    def run(name, command, *, ctest=False):
        path = output / f"{name}.log"
        with path.open("w", encoding="utf-8") as log:
            result = subprocess.run(command, cwd=output, stdout=log, stderr=subprocess.STDOUT, env=env, timeout=300)
        skipped = ctest and "***Skipped" in path.read_text(encoding="utf-8")
        passed = result.returncode == 0 and not skipped
        print(f"{name}: {'PASS' if passed else 'SKIPPED' if skipped else 'FAIL'}", flush=True)
        return passed

    def platform_test(test):
        index, entry, sanitize = test
        folder, file = entry.split("/")
        stage = index if index <= 14 else index + 2
        cmd = [sys.executable, "-B", ROOT / "stages" / folder / "tests" / file]
        if stage not in (17, 18):
            cmd.append(data)
        if sanitize:
            cmd.append("--sanitize")
        return run(f"stage{stage:02d}-{'sanitizers' if sanitize else 'normal'}", cmd)

    with ThreadPoolExecutor(max_workers=4) as pool:
        checks = list(pool.map(platform_test, ((index, entry, sanitize) for index, entry in enumerate(TESTS, 1)
                                                for sanitize in (False, True))))

    def build(name, source, directory, flags):
        return (run(f"{name}-configure", ["cmake", "-S", source, "-B", directory, *flags])
                and run(f"{name}-build", ["cmake", "--build", directory, "--parallel", "4"]))

    ascend = []
    for stage in (15, 16):
        name = f"course-level{stage}"
        directory = output / name
        ready = build(name, ROOT / "huawei-ascend" / f"level{stage}" / "source", directory,
                      ["-DCMAKE_BUILD_TYPE=Release", "-DBUILD_ASCEND=OFF"])
        ascend.append(ready)
        checks.append(ready and run(f"stage{stage}-common", [directory / "stock_common_test"]))
    checks.append(all(ascend) and run("stage15-16-cpu-validation", [
        sys.executable, "-B", ROOT / "huawei-ascend/tools/validate.py", "--cpu-only", "--data", data / "trades.txt",
        "--seq-build", output / "course-level15", "--tree-build", output / "course-level16",
        "--report-dir", output / "parallel-report",
    ]))

    for mode, flags in (
        ("normal", ["-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_CXX_FLAGS="]),
        ("sanitizers", ["-DCMAKE_BUILD_TYPE=Debug", "-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer"]),
    ):
        name = f"stage21-{mode}"
        directory = output / name
        ready = build(name, ROOT / "stages/21_stock_qa", directory,
                      [*flags, "-DBUILD_TESTING=ON", f"-DLEVEL21_DATA_DIR={data}", *archive])
        checks.append(ready and run(name, ["ctest", "--test-dir", directory,
                                          "--output-on-failure", "--no-tests=error"], ctest=True))

    print(f"{sum(checks)}/{len(checks)} regression groups passed. Logs: {output}", flush=True)
    return 0 if all(checks) else 1


if __name__ == "__main__":
    raise SystemExit(main())
