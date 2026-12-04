import argparse
from hashlib import sha256
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


STAGE = Path(__file__).resolve().parent.parent
SOURCE = STAGE / "基于邻接表的股票知识图谱构建.cpp"
DATA_FILES = ("entity.txt", "relation.txt")
LABELS = ("所属机构", "上市于", "具有行业编码", "属于行业大类", "属于行业二级类",
          "位于省份", "位于城市", "具有注册地址", "主营业务为")
RULE_TOKEN = re.compile(r"(?<=[ \t])(?:" + "|".join(map(re.escape, LABELS)) + r")(?=[ \t])")
COURSE_RESULT_HASH = "586a78b2ffd87878cf3fdeab69aabf75789d8fbdccb27a0624a2a3a518dd7d58"


def source_fragment():
    code = SOURCE.read_text(encoding="utf-8")
    includes, local = code.split("\n// 本地独立版的图结构和类型表。\n", maxsplit=1)
    functions = local.split("\n// 平台提交片段的函数。\n", maxsplit=1)[1]
    functions = functions.split("\n// 本地独立版文件入口。\n", maxsplit=1)[0]
    return includes + "\n" + functions


def teacher_source(template_path, fragment):
    template = template_path.read_text(encoding="utf-8")
    template = template.replace("#include <bits/stdc++.h>", "#include <fstream>\n#include <iostream>", 1)
    entry = template[template.index("/*================ 主函数"):]
    # 临时模板在输出后释放弧，便于使用支持泄漏检测的 ASan 运行。
    entry = entry.replace("PrintGraph(G, fout);\n", "PrintGraph(G, fout);\n    ClearArcs(G);\n", 1)
    return template[:template.index("/**")] + fragment + "\n" + entry


def reference(directory):
    entity_rows = (directory / "entity.txt").read_text(encoding="utf-8-sig").splitlines()
    relation_rows = (directory / "relation.txt").read_text(encoding="utf-8-sig").splitlines()
    names = [line.strip().rsplit(maxsplit=1)[0] for line in entity_rows if line.strip()]
    indexes = {}
    for index, name in enumerate(names):
        indexes.setdefault(name, index)

    arcs = []
    triples = 0
    for line_number, line in enumerate(relation_rows):
        if not line.strip():
            continue
        for label in RULE_TOKEN.finditer(line):
            first, second = line[:label.start()].strip(), line[label.end():].strip()
            if first in indexes and second in indexes:
                start, end = indexes[first], indexes[second]
                kind = LABELS.index(label[0])
                arcs.extend(((start, line_number, 0, kind, end), (end, line_number, 1, kind, start)))
                triples += 1
                break
        else:
            raise ValueError(f"无法在参考模型中解析第 {line_number + 1} 条三元组")

    arcs.sort(key=lambda arc: (arc[0], -arc[1], -arc[2]))
    result = "".join(f"{names[start]} {kind} {names[end]}\n" for start, _, _, kind, end in arcs)
    return result.encode("utf-8"), (len(names), triples, len(arcs))


def hashes(directory):
    return {name: sha256((directory / name).read_bytes()).hexdigest() for name in DATA_FILES}


def run(binary, directory, env, *args):
    return subprocess.run([binary, *args], cwd=directory, env=env, capture_output=True, timeout=30)


def check_output(binary, directory, expected, env):
    before = hashes(directory)
    result = run(binary, directory, env)
    assert (result.returncode, result.stdout, result.stderr) == (0, b"", b""), result
    actual = (directory / "result.txt").read_bytes()
    assert actual == expected, (binary.name, directory.name, sha256(actual).hexdigest(),
                                sha256(expected).hexdigest())
    assert hashes(directory) == before


def prepare_course(source, destination):
    destination.mkdir()
    before = hashes(source)
    for name in DATA_FILES:
        shutil.copyfile(source / name, destination / name)
    expected, counts = reference(destination)
    assert counts == (71, 108, 216)
    assert len(expected) == 7266
    assert sha256(expected).hexdigest() == COURSE_RESULT_HASH
    first, *_, last = expected.decode("utf-8").splitlines()
    assert first == "样例星桥 8 工业光学与成像"
    assert last == "港口物流管理平台 8 样例浮舟"
    assert hashes(destination) == before
    return before, expected


def make_fixture(directory, entities, relations, *, eol="\n", bom=""):
    directory.mkdir()
    for name, rows in zip(DATA_FILES, (entities, relations)):
        (directory / name).write_bytes((bom + eol.join(rows)).encode("utf-8"))
    return directory, reference(directory)[0]


def prepare_fixtures(root):
    vertices = [
        " Alpha  Tech\t股票简称 ",
        "乙 目标 机构",
        "甲 股票简称",
        "甲 位于城市 测试 主营业务",
        "共享 行业大类",
        "共享 行业二级类",
        "孤立 城市",
    ]
    edges = [
        "Alpha  Tech\t所属机构 乙 目标",
        "甲 位于城市 测试 主营业务为 乙 目标",
        "",
        "Alpha  Tech 上市于 Alpha  Tech",
        "共享 属于行业大类 甲",
        "Alpha  Tech 所属机构 乙 目标",
    ]
    return [
        make_fixture(root / "names_lf", vertices, edges),
        make_fixture(root / "names_crlf", vertices, edges, eol="\r\n", bom="\ufeff"),
        make_fixture(root / "empty", [], []),
        make_fixture(root / "isolated", ["北京 城市"], []),
        make_fixture(root / "capacity", [f"股{index} 股票简称" for index in range(30000)],
                     ["股0 所属机构 股29999"]),
    ]


def test_file_errors(binary, root, env):
    vertices, edges = "甲 股票简称\n乙 机构\n", "甲 所属机构 乙\n"
    cases = (
        ("missing_entities", None, edges, "无法打开输入文件 entity.txt"),
        ("missing_relations", vertices, None, "无法打开输入文件 relation.txt"),
        ("missing_entity_type", "甲\n", edges, "第 1 行缺少实体类型"),
        ("unknown_entity_type", vertices + "丙 未知\n", edges, "第 3 行实体类型无效"),
        ("unknown_relation", vertices, "甲 未知 乙\n", "第 1 行三元组无效"),
        ("missing_endpoint", vertices, edges + "甲 所属机构 丙\n", "第 2 行三元组无效"),
        ("capacity_overflow", vertices + "股 股票简称\n" * 29999, edges, "超过顶点表容量 30000"),
        ("blocked_output", vertices, edges, "无法打开输出文件 result.txt"),
    )
    for case, entity_text, relation_text, message in cases:
        directory = root / case
        directory.mkdir()
        for name, contents in zip(DATA_FILES, (entity_text, relation_text)):
            if contents is not None:
                (directory / name).write_text(contents, encoding="utf-8")
        output = directory / "result.txt"
        if case == "blocked_output":
            output.mkdir()
        else:
            output.write_bytes(b"previous output\n")
        result = run(binary, directory, env)
        assert result.returncode == 1 and result.stdout == b"", result
        assert message.encode("utf-8") in result.stderr and len(result.stderr.splitlines()) == 1, result
        if case != "blocked_output":
            assert output.read_bytes() == b"previous output\n"
    print("8 组文件、容量和记录错误路径通过")


def main():
    parser = argparse.ArgumentParser(description="第 17 关本地回归")
    parser.add_argument("data_dir", type=Path, help="包含 entity.txt 和 relation.txt 的原始课程数据目录")
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--teacher-template", type=Path)
    parser.add_argument("--submission", type=Path, help="核对并编译正式成绩页复制的提交片段")
    args = parser.parse_args()
    if args.submission and not args.teacher_template:
        parser.error("--submission 需要 --teacher-template")

    flags = ["-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Wconversion", "-Wshadow", "-Werror"]
    env = os.environ.copy()
    if args.sanitize:
        flags += ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                  "-fno-sanitize-recover=all"]
        if sys.platform == "darwin":
            env.setdefault("ASAN_OPTIONS", "detect_leaks=0:halt_on_error=1")
        env.setdefault("UBSAN_OPTIONS", "halt_on_error=1")

    with tempfile.TemporaryDirectory(prefix="stock-graph-tests-") as directory:
        root = Path(directory)
        binary, inspector = root / "stock_graph", root / "inspect_graph"
        builds = [(SOURCE, binary)]
        if args.teacher_template:
            fragment = source_fragment()
            if args.submission:
                submitted = args.submission.read_bytes().decode("utf-8")
                assert submitted == fragment, "正式提交与本地邻接表实现不同"
                fragment = submitted
                print("正式提交与本地邻接表实现一致")
            patched = root / "teacher_template.cpp"
            patched.write_text(teacher_source(args.teacher_template, fragment), encoding="utf-8")
            builds.append((patched, root / "teacher_graph"))

        for source, executable in [*builds, (STAGE / "tests" / "inspect_graph.cpp", inspector)]:
            subprocess.run([env.get("CXX", "c++"), *flags, source, "-o", executable], check=True, env=env)
        course = root / "course"
        before, expected = prepare_course(args.data_dir, course)
        for workdir, options in ((root, ()), (course, ("--course",))):
            checked = run(inspector, workdir, env, *options)
            assert checked.returncode == 0 and not checked.stderr, checked
            print(checked.stdout.decode("utf-8"), end="")
        fixtures = prepare_fixtures(root)
        for _, executable in builds:
            check_output(executable, course, expected, env)
            for path, result in fixtures:
                check_output(executable, path, result, env)
            print(f"{executable.name} 的 216 行合成图谱输出及 {len(fixtures)} 组图构建样例逐字节吻合")
        test_file_errors(binary, root, env)
        assert hashes(course) == before == hashes(args.data_dir)

    print(f"{'ASan/UBSan' if args.sanitize else '普通'} C++17 回归通过")


if __name__ == "__main__":
    main()
