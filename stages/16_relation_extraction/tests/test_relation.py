import argparse
import os
from pathlib import Path
import random
import re
import subprocess
import sys
import tempfile


STAGE = Path(__file__).resolve().parent.parent
SOURCE = STAGE / "基于规则的股票信息关系抽取.cpp"

PUBLIC = [
    ("样例星桥", "工业光学与成像", "样例星桥展示了工业光学与成像领域的成果。", []),
    ("样例星桥", "海岬演示园区1号", "样例星桥位于海岬演示园区1号。", ["样例星桥-具有注册地址-海岬演示园区1号"]),
]

RULES = {
    "行业类别为": "属于行业大类", "属于": "属于行业大类",
    "所属机构为": "所属机构", "的公司是": "所属机构", "隶属": "所属机构",
    "位于": "具有注册地址", "坐落于": "具有注册地址", "总部在": "具有注册地址",
    "包括": "主营业务为", "专注于": "主营业务为", "主营业务为": "主营业务为",
}


def source_fragment():
    code = SOURCE.read_text(encoding="utf-8")
    includes, local = code.split("\n// 本地独立版的关系表结构。\n", maxsplit=1)
    functions = local.split("\n// 平台提交片段的函数。\n", maxsplit=1)[1]
    functions = functions.split("\n// 本地独立版文件入口。\n", maxsplit=1)[0]
    return includes + "\n" + functions


def teacher_source(template_path, fragment):
    template = template_path.read_text(encoding="utf-8")
    template = template.replace("#include <bits/stdc++.h>", "#include <fstream>\n#include <iostream>", 1)
    ends = template.index("/*================ 关系初始化函数")
    return template[:template.index("/**")] + fragment + "\n" + template[ends:]


def run(binary, directory, env):
    return subprocess.run([binary], cwd=directory, env=env, capture_output=True, timeout=15)


def check(binary, directory, first, second, text, expected, env, *, eol=b"\n", bom=b"", final_eol=True):
    raw = bom + eol.join(field.encode("utf-8") for field in (first, second, text))
    if final_eol:
        raw += eol
    (directory / "input.txt").write_bytes(raw)
    result = run(binary, directory, env)
    assert (result.returncode, result.stdout, result.stderr) == (0, b"", b""), result
    actual = (directory / "result.txt").read_bytes()
    wanted = ("\n".join(expected or ["实体之间不存在关系"]) + "\n").encode("utf-8")
    assert actual == wanted, (binary.name, first, second, text, wanted, actual)
    assert (directory / "input.txt").read_bytes() == raw


def reference(first, second, text):
    if not first or not second:
        return []

    matches = []
    for phrase, relation in RULES.items():
        # 全窗口的正则前瞻独立枚举匹配，并保留重叠。
        window = "(?=" + re.escape(first + phrase + second) + ")"
        for hit in re.finditer(window, text):
            start = hit.start()
            matches.append((start, start + len(first) + len(phrase), relation))
    return [f"{first}-{relation}-{second}" for _, _, relation in sorted(matches)]


def generated_cases():
    rng = random.Random(16)
    entities = [("甲", "乙"), ("甲", "甲乙"), ("甲乙", "乙甲"), ("股", "股"),
                ("ST A", "上海 B"), ("𠮷", "中𠮷")]
    phrases = [*RULES, "位于 ", "隶属于", "，属于", "", "与"]
    for first, second in entities:
        for _ in range(16):
            tokens = [
                first + rng.choice(phrases) + second,
                second + rng.choice(phrases) + first,
                first, second, rng.choice(phrases), "。", "🚀 ",
            ]
            text = "".join(rng.choices(tokens, k=rng.randint(1, 22)))
            yield first, second, text, reference(first, second, text)


def test_matching(binary, directory, env):
    names = ("甲公司", "乙目标")
    ordered = ["专注于", "坐落于", "属于", "隶属", "主营业务为", "总部在",
               "的公司是", "行业类别为", "包括", "所属机构为", "位于"]
    all_rules = "乙目标位于甲公司。甲公司 位于乙目标。" + "".join(
        f"甲公司{phrase}乙目标。" for phrase in ordered
    )
    tail = "甲位于乙"
    fixtures = [
        (*names, all_rules, [f"甲公司-{RULES[phrase]}-乙目标" for phrase in ordered]),
        ("样例云汀", "测绘仪器与标定",
         "样例云汀专注于测绘仪器与标定。",
         ["样例云汀-主营业务为-测绘仪器与标定"]),
        ("甲", "乙", "甲专注于乙。甲属于乙。甲专注于乙。",
         ["甲-主营业务为-乙", "甲-属于行业大类-乙", "甲-主营业务为-乙"]),
        ("甲", "乙", "甲属于某行业，甲位于乙；乙位于甲。甲位于乙。",
         ["甲-具有注册地址-乙", "甲-具有注册地址-乙"]),
        ("甲", "乙", "乙位于甲。甲  位于乙。甲位于 乙。甲，位于乙。甲隶属于乙。甲乙。", []),
        ("甲", "乙", "只出现甲", []),
        ("甲", "乙", "只出现乙", []),
        ("甲", "乙", "", []),
        ("", "乙", "位于乙", []),
        ("甲", "", "甲位于", []),
        ("股", "股", "股位于股位于股", ["股-具有注册地址-股"] * 2),
        ("甲甲", "甲", "甲甲位于甲", ["甲甲-具有注册地址-甲"]),
        ("甲", "甲乙", "甲位于甲乙", ["甲-具有注册地址-甲乙"]),
        ("甲甲", "乙", "甲甲甲位于乙", ["甲甲-具有注册地址-乙"]),
        ("ST Example-A", "上海 B 公司", "ST Example-A的公司是上海 B 公司。",
         ["ST Example-A-所属机构-上海 B 公司"]),
        ("𠮷科技", "㐀产业", "📈𠮷科技属于㐀产业", ["𠮷科技-属于行业大类-㐀产业"]),
        ("甲", "乙", "z" * (2000 - len(tail.encode("utf-8"))) + tail, ["甲-具有注册地址-乙"]),
        ("A", "B", "A位于B" * 250, ["A-具有注册地址-B"] * 250),
        ("a", "a", "a" * 2000, []),
        ("A" * 99, "B" * 99, "A" * 99 + "位于" + "B" * 99, ["A" * 99 + "-具有注册地址-" + "B" * 99]),
    ]
    for case in [*PUBLIC, *fixtures, *generated_cases()]:
        check(binary, directory, *case, env)
    check(binary, directory, *PUBLIC[1], env, final_eol=False)
    print(f"{binary.name} 的两组公开样例、{len(fixtures)} 组规则及边界样例、"
          "96 组独立参考模型和末尾无换行用例通过")


def test_local_files(binary, directory, env):
    check(binary, directory, *PUBLIC[1], env, eol=b"\r\n", bom=b"\xef\xbb\xbf")
    check(binary, directory, *PUBLIC[1], env, eol=b"\r\n")
    for case, raw, diagnostic in (
        ("missing-input", None, "无法打开输入文件"),
        ("missing-text", "A\nB\n", "应包含两个实体和待匹配文本三行"),
        ("blocked-output", "A\nB\nA位于B\n", "无法打开输出文件"),
    ):
        case_dir = directory / case
        case_dir.mkdir()
        if raw is not None:
            (case_dir / "input.txt").write_text(raw, encoding="utf-8")
        if case == "blocked-output":
            (case_dir / "result.txt").mkdir()
        result = run(binary, case_dir, env)
        assert result.returncode == 1 and result.stdout == b"", result
        assert diagnostic.encode() in result.stderr and len(result.stderr.splitlines()) == 1, result
    print("UTF-8 BOM、CRLF 和三组文件错误路径通过")


def main():
    parser = argparse.ArgumentParser(description="第 16 关本地回归")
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

    with tempfile.TemporaryDirectory(prefix="stock-relation-tests-") as directory:
        root = Path(directory)
        binary, inspector = root / "stock_relation", root / "inspect_relation"
        builds = [(SOURCE, binary), (STAGE / "tests" / "inspect_relation.cpp", inspector)]
        if args.teacher_template:
            fragment = source_fragment()
            if args.submission:
                submitted = args.submission.read_bytes().decode("utf-8")
                assert submitted == fragment, "正式提交与本地匹配实现不同"
                fragment = submitted
                print("正式提交与本地匹配实现一致")
            patched = root / "teacher_template.cpp"
            patched.write_text(teacher_source(args.teacher_template, fragment), encoding="utf-8")
            builds.append((patched, root / "teacher_relation"))

        for source, executable in builds:
            subprocess.run([env.get("CXX", "c++"), *flags, source, "-o", executable], check=True, env=env)
        checked = run(inspector, root, env)
        assert checked.returncode == 0 and not checked.stderr, checked
        print(checked.stdout.decode("utf-8"), end="")
        test_matching(binary, root, env)
        test_local_files(binary, root, env)
        if args.teacher_template:
            test_matching(root / "teacher_relation", root, env)

    print(f"{'ASan/UBSan' if args.sanitize else '普通'} C++17 回归通过")


if __name__ == "__main__":
    main()
