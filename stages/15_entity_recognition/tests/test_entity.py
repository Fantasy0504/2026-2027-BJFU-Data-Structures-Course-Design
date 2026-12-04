import argparse
import os
from pathlib import Path
import random
import re
import subprocess
import sys
import tempfile
import unicodedata


STAGE = Path(__file__).resolve().parent.parent
SOURCE = STAGE / "基于规则的股票信息实体识别.cpp"

PUBLIC = [
    ("****隶属于", "样例星桥隶属于样例星桥股份有限公司，主营业务为工业光学与成像。", ["样例星桥"]),
    ("在***上市", "样例星桥在上交所上市。样例青帆的主营业务是环境传感仪器。", ["上交所"]),
]


def source_fragment():
    code = SOURCE.read_text(encoding="utf-8")
    return code.split("\n// 本地独立版文件入口。\n", maxsplit=1)[0]


def teacher_source(template_path, fragment):
    template = template_path.read_text(encoding="utf-8")
    # macOS 的标准库没有 GCC 聚合头文件。教师模板的文件入口保持原样。
    template = template.replace("#include <bits/stdc++.h>", "#include <fstream>\n#include <iostream>", 1)
    return template[:template.index("/**")] + fragment + "\n" + template[template.index("int main()"):]


def run(binary, directory, env):
    return subprocess.run([binary], cwd=directory, env=env, capture_output=True, timeout=10)


def check(binary, directory, rule, text, expected, env, *, eol=b"\n", bom=b"", final_eol=True):
    if isinstance(text, str):
        text = text.encode("utf-8")
    raw = bom + rule.encode("utf-8") + eol + text + (eol if final_eol else b"")
    (directory / "input.txt").write_bytes(raw)
    result = run(binary, directory, env)
    assert (result.returncode, result.stdout, result.stderr) == (0, b"", b""), result
    actual = (directory / "result.txt").read_bytes()
    wanted = ("\n".join(expected or ["无匹配"]) + "\n").encode("utf-8")
    assert actual == wanted, (binary.name, rule, text, wanted, actual)
    assert (directory / "input.txt").read_bytes() == raw


def is_han(character):
    return character == "〇" or unicodedata.name(character, "").startswith(
        ("CJK UNIFIED IDEOGRAPH-", "CJK COMPATIBILITY IDEOGRAPH-")
    )


def reference(prefix, suffix, count, text):
    pattern = re.compile(r"(?=" + re.escape(prefix) + f"(.{{{count}}})" + re.escape(suffix) + ")")
    return [entity for entity in (match[1] for match in pattern.finditer(text))
            if all(map(is_han, entity))]


def generated_cases():
    rng = random.Random(15)
    han = "甲乙丙丁𠮷㐀〇﨑"
    alphabet = han + "。a7 😀あ"
    for prefix, suffix in (("", "上市"), ("在", ""), ("在", "上市"), ("甲甲", "乙")):
        for _ in range(24):
            count = rng.randint(1, 6)
            tokens = [
                prefix + "".join(rng.choices(han, k=count)) + suffix,
                prefix + "".join(rng.choices(alphabet, k=count)) + suffix,
                prefix + "".join(rng.choices(han, k=count + 1)) + suffix,
                "".join(rng.choices(alphabet, k=rng.randint(0, 12))),
            ]
            text = "".join(rng.choices(tokens, k=rng.randint(1, 12)))
            yield prefix + "*" * count + suffix, text, reference(prefix, suffix, count, text)


def test_matching(binary, directory, env):
    exact_tail = "在深交所上市"
    max_text = "A" * (2000 - len(exact_tail.encode("utf-8"))) + exact_tail
    fixtures = [
        ("****隶属于", "隶属于某公司，样例青帆隶属于甲，样例星桥隶属于乙，样例青帆隶属于丙",
         ["样例青帆", "样例星桥", "样例青帆"]),
        ("所属省份为**", "所属省份为，所属省份为北京所属省份为云南、所属省份为A股，所属省份为广",
         ["北京", "云南"]),
        ("在***上市", "在深交所挂牌，在北交所上市，在上交所上市，在A股所上市，在深交所上市",
         ["北交所", "上交所", "深交所"]),
        ("股*股", "股安股瑞股", ["安", "瑞"]),
        ("哈哈*", "哈哈哈甲", ["哈", "甲"]),
        ("*甲甲", "乙甲甲甲", ["乙", "甲"]),
        ("交易所: *** (A股)", "交易所: 深交所 (A股)；交易所: 北交所(B股)", ["深交所"]),
        ("*上市", "𠮷上市。〇上市。﨑上市。㐀上市。😀上市、あ上市、。上市。Ａ上市。3上市。é上市。",
         ["𠮷", "〇", "﨑", "㐀"]),
        ("代码*收盘", "代码𠮷收盘代码😀收盘代码股收盘", ["𠮷", "股"]),
        ("在***上市", "在上交所板上市、在A股所上市、在上，所上市、在上交所", []),
        ("在****上市", "在上交所上市", []),
        ("****隶属于", "甲隶属于某公司", []),
        ("在***上市", "", []),
        ("在***上市", max_text, ["深交所"]),
        ("L" + "*" * 98, "L" + "甲" * 98, ["甲" * 98]),
        ("甲*", "甲".encode() + b"\xF0\x84\xB8\x80" + "甲股甲".encode() + b"\xE4\xB8", ["股"]),
        ("*甲", b"\xE4\xB8" + "甲股甲".encode() + b"\x80" + "甲".encode(), ["股"]),
        ("", "上交所上市", []),
        ("上市", "上交所上市", []),
        ("***", "上交所", []),
        ("在*交*上市", exact_tail, []),
    ]
    for rule, text, expected in [*PUBLIC, *fixtures, *generated_cases()]:
        check(binary, directory, rule, text, expected, env)
    check(binary, directory, *PUBLIC[1], env, final_eol=False)
    print(f"{binary.name} 的两组公开样例、{len(fixtures)} 组边界及语义样例、"
          "96 组独立字符参考模型和末尾无换行用例通过")


def test_local_files(binary, directory, env):
    check(binary, directory, *PUBLIC[0], env, eol=b"\r\n", bom=b"\xef\xbb\xbf")
    check(binary, directory, *PUBLIC[1], env, eol=b"\r\n")
    (directory / "input.txt").unlink()
    for case, raw, diagnostic in (
        ("missing-input", None, "无法打开输入文件"),
        ("missing-text", b"X*\n", "应包含规则和待匹配文本两行"),
        ("blocked-output", b"X*\nX\xe7\xa5\xa8\n", "无法打开输出文件"),
    ):
        case_dir = directory / case
        case_dir.mkdir()
        if raw is not None:
            (case_dir / "input.txt").write_bytes(raw)
        if case == "blocked-output":
            (case_dir / "result.txt").mkdir()
        result = run(binary, case_dir, env)
        assert result.returncode == 1 and result.stdout == b"", result
        assert diagnostic.encode("utf-8") in result.stderr and len(result.stderr.splitlines()) == 1, result
    print("UTF-8 BOM、CRLF 和三组文件错误路径通过")


def main():
    parser = argparse.ArgumentParser(description="第 15 关本地回归")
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

    with tempfile.TemporaryDirectory(prefix="stock-entity-tests-") as directory:
        root = Path(directory)
        binary, inspector = root / "stock_entity", root / "inspect_entity"
        builds = [(SOURCE, binary), (STAGE / "tests" / "inspect_entity.cpp", inspector)]
        if args.teacher_template:
            fragment = source_fragment()
            if args.submission:
                submitted = args.submission.read_bytes().decode("utf-8")
                assert submitted == fragment, "正式提交与本地匹配实现不同"
                fragment = submitted
                print("正式提交与本地匹配实现一致")
            patched = root / "teacher_template.cpp"
            patched.write_text(teacher_source(args.teacher_template, fragment), encoding="utf-8")
            builds.append((patched, root / "teacher_entity"))

        for source, executable in builds:
            subprocess.run([env.get("CXX", "c++"), *flags, source, "-o", executable], check=True, env=env)
        checked = run(inspector, root, env)
        assert checked.returncode == 0 and not checked.stderr, checked
        print(checked.stdout.decode("utf-8"), end="")
        test_matching(binary, root, env)
        test_local_files(binary, root, env)
        if args.teacher_template:
            test_matching(root / "teacher_entity", root, env)

    print(f"{'ASan/UBSan' if args.sanitize else '普通'} C++17 回归通过")


if __name__ == "__main__":
    main()
