import argparse
from collections import defaultdict
from hashlib import sha256
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


STAGE = Path(__file__).resolve().parent.parent
SOURCE = STAGE / "基于知识图谱的股票推荐.cpp"
DATA_FILES = ("entity.txt", "relation.txt")
LABELS = ("所属机构", "上市于", "具有行业编码", "属于行业大类", "属于行业二级类",
          "位于省份", "位于城市", "具有注册地址", "主营业务为")
RULE_TOKEN = re.compile(r"(?<=[ \t])(?:" + "|".join(map(re.escape, LABELS)) + r")(?=[ \t])")
MISSING = b"Entity not found.\n"

COURSE_CASES = {
    "上海": (4, 36, "bc8ce4c9b19e38e06e7fa350c0b5178732dd5fa34c5798abf4621f0878eb28f8"),
    "C40": (3, 27, "3b1c41cd69038fe52e8cbac95627f40ae497360c06ace401540d74eded0ab93b"),
    "上交所": (4, 36, "884ed6b3c9b1173976db8f074bc1b7f9fa8e8f077c98279694fea93a954f6615"),
    "广东省": (2, 18, "32bc01ea98e26c6ea244742a3d9cb5b46acf8050eb839b3aa45b6e90b4fe2c8a"),
    "样例星桥股份有限公司": (1, 9, "f30de5924c0cb75247ee61e897093c8af6155995b064c96fcfee0c66de346f0f"),
    "制造业": (9, 81, "35b850676a44f8e0c90c2a0d41a52587a4203516a0b9160a0994536a2aa1ebe0"),
    "样例星桥": (0, 0, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"),
    "查无此实体": (0, 0, "c977406c891d0ce9f2ac4fc19678ab56a35cac1483869e2c09dce02adf9bd3db"),
}


def source_fragment():
    code = SOURCE.read_text(encoding="utf-8")
    function = code.split("\n// 平台提交片段的函数。\n", maxsplit=1)[1]
    function = function.split("\n// 本地独立版文件入口。\n", maxsplit=1)[0]
    return "#include <cstddef>\n#include <fstream>\n#include <string>\n#include <vector>\n\n" + function


def teacher_source(template_path, fragment):
    template = template_path.read_text(encoding="utf-8")
    headers = "#include <cstdio>\n#include <cstdlib>\n#include <fstream>\n#include <iostream>\n#include <sstream>"
    template = template.replace("#include <bits/stdc++.h>", headers, 1)
    entry = template[template.index("/*================ 主函数"):]
    # 临时模板在查询后释放弧，便于使用支持泄漏检测的 ASan 运行。
    call = "    SearchByEntity(G, entityToSearch, fout);\n"
    teardown = """\
    for (int index = 0; index < G.vexnum; ++index) {
        auto& head = G.vertices[index].firstarc;
        while (head != nullptr) {
            auto* arc = head;
            head = arc->nextarc;
            delete arc;
        }
    }
"""
    assert call in entry
    return template[:template.index("/**")] + fragment + "\n" + entry.replace(call, call + teardown, 1)


def read_data(directory):
    entity_rows = (directory / "entity.txt").read_text(encoding="utf-8-sig").splitlines()
    relation_rows = (directory / "relation.txt").read_text(encoding="utf-8-sig").splitlines()
    entities = [line.strip().rsplit(maxsplit=1) for line in entity_rows if line.strip()]
    indexes = {}
    for index, (name, _) in enumerate(entities):
        indexes.setdefault(name, index)
    triples = []
    for row in relation_rows:
        if not row.strip():
            continue
        for label in RULE_TOKEN.finditer(row):
            first, second = row[:label.start()].strip(), row[label.end():].strip()
            if first in indexes and second in indexes:
                triples.append((indexes[first], LABELS.index(label[0]), indexes[second]))
                break
        else:
            raise ValueError(f"无法在参考模型中解析三元组 {row}")
    return entities, indexes, triples


def reference(graph, query):
    entities, indexes, triples = graph
    if query not in indexes:
        return MISSING, (0, 0)
    source = indexes[query]
    neighbors = {end for start, _, end in triples if start == source}
    neighbors.update(start for start, _, end in triples if end == source)
    stocks = [vertex for vertex, (_, kind) in enumerate(entities)
              if kind == "股票简称" and vertex in neighbors]
    profiles = defaultdict(list)
    for number, (start, kind, end) in enumerate(triples):
        profiles[start].append((kind, number, 0, end))
        profiles[end].append((kind, number, 1, start))
    rows = [
        f"{entities[stock][0]}->{LABELS[kind]}->{entities[end][0]}\n"
        for stock in stocks for kind, _, _, end in sorted(profiles[stock], reverse=True)
    ]
    return "".join(rows).encode("utf-8"), (len(stocks), len(rows))


def hashes(directory):
    return {name: sha256((directory / name).read_bytes()).hexdigest() for name in DATA_FILES}


def run(binary, directory, env):
    return subprocess.run([binary], cwd=directory, env=env, capture_output=True, timeout=30)


def check(binary, directory, raw, expected, env):
    (directory / "input.txt").write_bytes(raw)
    before = hashes(directory)
    result = run(binary, directory, env)
    assert (result.returncode, result.stdout, result.stderr) == (0, b"", b""), result
    actual = (directory / "result.txt").read_bytes()
    assert actual == expected, (binary.name, raw, sha256(actual).hexdigest(), sha256(expected).hexdigest())
    assert (directory / "input.txt").read_bytes() == raw
    assert hashes(directory) == before


def prepare_course(source, directory):
    directory.mkdir()
    before = hashes(source)
    for name in DATA_FILES:
        shutil.copyfile(source / name, directory / name)
    assert hashes(directory) == before
    graph = read_data(directory)
    assert (len(graph[0]), len(graph[2])) == (71, 108)
    cases = []
    for query, (stocks, rows, digest) in COURSE_CASES.items():
        expected, counts = reference(graph, query)
        assert counts == (stocks, rows), (query, counts)
        assert sha256(expected).hexdigest() == digest, query
        cases.append(((query + "\n").encode("utf-8"), expected))
    return before, cases


def prepare_fixture(directory):
    directory.mkdir()
    (directory / "entity.txt").write_text(
        "股乙 股票简称\n股甲 股票简称\n股丙 股票简称\n条件 省份\n条件 行业大类\n"
        "桥 机构\n总部 机构\n城区 城市\n市场 上市交易所\n业务甲 主营业务\n业务乙 主营业务\n闲置 城市\n",
        encoding="utf-8")
    (directory / "relation.txt").write_text(
        "股甲 所属机构 总部\n股甲 位于省份 条件\n股甲 主营业务为 业务甲\n条件 位于城市 桥\n"
        "股甲 属于行业二级类 条件\n股甲 位于城市 城区\n股乙 上市于 市场\n股丙 所属机构 桥\n"
        "股甲 主营业务为 业务乙\n股乙 位于省份 条件",
        encoding="utf-8")
    graph = read_data(directory)
    expected = ("股乙->位于省份->条件\n股乙->上市于->市场\n"
                "股甲->主营业务为->业务乙\n股甲->主营业务为->业务甲\n股甲->位于城市->城区\n"
                "股甲->位于省份->条件\n股甲->属于行业二级类->条件\n股甲->所属机构->总部\n")
    assert reference(graph, "条件") == (expected.encode("utf-8"), (2, 8))
    return [(query.encode("utf-8"), reference(graph, query)[0])
            for query in ("条件", "桥", "股甲", "闲置", "未知", "")]


def test_local_files(binary, root, env):
    spaced = root / "spaced"
    spaced.mkdir()
    entities = "\ufeff甲  股 股票简称\r\n交易 市场 上市交易所"
    relations = "\ufeff甲  股 上市于 交易 市场"
    (spaced / "entity.txt").write_bytes(entities.encode("utf-8"))
    (spaced / "relation.txt").write_bytes(relations.encode("utf-8"))
    expected, counts = reference(read_data(spaced), "交易 市场")
    assert expected == "甲  股->上市于->交易 市场\n".encode("utf-8") and counts == (1, 1)
    check(binary, spaced, "\ufeff  交易 市场 \r\n".encode("utf-8"), expected, env)
    check(binary, spaced, "交易".encode("utf-8"), MISSING, env)

    files = {"input.txt": "沪\n", "entity.txt": "甲 股票简称\n沪 省份\n", "relation.txt": "甲 位于省份 沪\n"}
    cases = (
        ("missing_input", "input.txt", None, "无法打开输入文件 input.txt"),
        ("missing_entities", "entity.txt", None, "无法打开输入文件 entity.txt"),
        ("missing_relations", "relation.txt", None, "无法打开输入文件 relation.txt"),
        ("bad_entity", "entity.txt", "沪 未知\n", "实体类型无效"),
        ("unknown_endpoint", "relation.txt", "甲 位于省份 乙\n", "三元组无效"),
        ("blocked_output", None, None, "无法打开输出文件 result.txt"),
    )
    for case, name, replacement, diagnostic in cases:
        directory = root / case
        directory.mkdir()
        contents = files.copy()
        if name:
            contents[name] = replacement
        for filename, text in contents.items():
            if text is not None:
                (directory / filename).write_text(text, encoding="utf-8")
        output = directory / "result.txt"
        if case == "blocked_output":
            output.mkdir()
        else:
            output.write_bytes(b"previous output\n")
        result = run(binary, directory, env)
        assert result.returncode == 1 and result.stdout == b"", result
        assert diagnostic.encode("utf-8") in result.stderr and len(result.stderr.splitlines()) == 1, result
        if case != "blocked_output":
            assert output.read_bytes() == b"previous output\n"
    print("含空格的完整查询、UTF-8 BOM、CRLF 和 6 组文件错误路径通过")


def main():
    parser = argparse.ArgumentParser(description="第 18 关本地回归")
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

    with tempfile.TemporaryDirectory(prefix="stock-recommendation-tests-") as directory:
        root = Path(directory)
        binary, inspector = root / "stock_recommendation", root / "inspect_recommendation"
        builds = [(SOURCE, binary)]
        if args.teacher_template:
            fragment = source_fragment()
            if args.submission:
                submitted = args.submission.read_bytes().decode("utf-8")
                assert submitted == fragment, "正式提交与本地推荐实现不同"
                fragment = submitted
                print("正式提交与本地推荐实现一致")
            patched = root / "teacher_template.cpp"
            patched.write_text(teacher_source(args.teacher_template, fragment), encoding="utf-8")
            builds.append((patched, root / "teacher_recommendation"))

        for source, executable in [*builds, (STAGE / "tests" / "inspect_recommendation.cpp", inspector)]:
            subprocess.run([env.get("CXX", "c++"), *flags, source, "-o", executable], check=True, env=env)
        checked = run(inspector, root, env)
        assert checked.returncode == 0 and not checked.stderr, checked
        print(checked.stdout.decode("utf-8"), end="")

        course, fixture = root / "course", root / "fixture"
        before, course_cases = prepare_course(args.data_dir, course)
        fixture_cases = prepare_fixture(fixture)
        for _, executable in builds:
            for workdir, cases in ((course, course_cases), (fixture, fixture_cases)):
                for raw, expected in cases:
                    check(executable, workdir, raw, expected, env)
            print(f"{executable.name} 的 {len(course_cases)} 组课程查询及 "
                  f"{len(fixture_cases)} 组自定义查询逐字节吻合")
        test_local_files(binary, root, env)
        assert hashes(course) == before == hashes(args.data_dir)

    print(f"{'ASan/UBSan' if args.sanitize else '普通'} C++17 回归通过")


if __name__ == "__main__":
    main()
