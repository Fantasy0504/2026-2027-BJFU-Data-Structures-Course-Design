#!/usr/bin/env python3
"""Compare the Web knowledge-graph responses with native course results."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
from urllib.parse import urlencode

from test_api import DATA, GUI, file_hashes, ok, rejected, serve


ROOT = "/api/graph"
RELATION_NAMES = (
    "所属机构", "上市于", "具有行业编码", "属于行业大类", "属于行业二级类",
    "位于省份", "位于城市", "具有注册地址", "主营业务为",
)


def route(operation, **params):
    return f"{ROOT}/{operation}?" + urlencode(params)


def native(binary, directory, *fields, data=None):
    directory.mkdir(exist_ok=True)
    if data:
        for name in ("entity.txt", "relation.txt"):
            target = directory / name
            if not target.is_symlink():
                target.symlink_to(data / name)
    (directory / "input.txt").write_text("".join(field + "\n" for field in fields), encoding="utf-8")
    subprocess.run([binary], cwd=directory, check=True, capture_output=True, timeout=10)
    result = (directory / "result.txt").read_bytes().decode("utf-8")
    assert not result or result.endswith("\n")
    return result.split("\n")[:-1]


def check_text(endpoint, binaries, temp):
    for rule, text, expected in (
        ("在***上市", "样例星桥在上交所上市，后来在深交所上市，再举上交所。在上交所上市", ["上交所", "深交所", "上交所"]),
        ("哈哈*", "哈哈哈甲", ["哈", "甲"]),
        ("\ufeff*上市", "𠮷上市。〇上市。😀上市。あ上市。", ["𠮷", "〇"]),
        ("交易所: *** (A股)", "交易所: 深交所 (A股)；交易所: 北交所(B股)", ["深交所"]),
        ("甲*乙*", "甲乙丙丁", []),
        ("", "", []),
    ):
        result = ok(endpoint, f"{ROOT}/recognize", "POST", {"rule": rule, "text": text}, stage=17)
        assert result["items"] == expected and result["total"] == len(expected)
        assert (result["items"] or [result["nativeMessage"]]) == native(binaries[17], temp, rule, text)
    for first, second, text in (
        ("甲公司", "武汉市", "甲公司位于武汉市。甲公司总部在武汉市。"),
        (" A-股", "North-Desk 机构", " A-股隶属North-Desk 机构。 A-股所属机构为North-Desk 机构。"),
        ("\ufeff样例青帆", "制造业", "样例青帆属于制造业，样例青帆行业类别为制造业。"),
        ("甲公司", "武汉市", "武汉市位于甲公司。"),
        ("", "武汉市", ""),
    ):
        result = ok(endpoint, f"{ROOT}/extract", "POST", {"first": first, "second": second, "text": text}, stage=18)
        lines = [f'{row["first"]}-{row["relation"]}-{row["second"]}' for row in result["items"]]
        assert (lines or [result["nativeMessage"]]) == native(binaries[18], temp, first, second, text)
        assert result["total"] == len(lines)
    print("Stages 17–18 match the native output for UTF-8, duplicate and overlapping matches, spacing, and sentinels")


def arc_line(row, recommendation=False):
    if recommendation:
        return f'{row["from"]["name"]}->{row["relation"]["name"]}->{row["to"]["name"]}'
    return f'{row["from"]["name"]} {row["relation"]["id"]} {row["to"]["name"]}'


def check_graph(endpoint, binaries, temp):
    lines = native(binaries[19], temp, data=DATA)
    assert len(lines) == 216
    catalog = ok(endpoint, route("entities", page=2, pageSize=3))
    assert catalog["total"] == catalog["vertexCount"] == 71
    assert [row["id"] for row in catalog["items"]] == [3, 4, 5]
    assert [row["name"] for row in catalog["relations"]] == list(RELATION_NAMES)
    real_catalog = (DATA / "entity.txt").read_text(encoding="utf-8-sig").splitlines()
    for vertex in catalog["items"]:
        assert (vertex["name"], vertex["type"]) == tuple(real_catalog[vertex["id"]].rsplit(None, 1))

    for name, constraints in (
        ("样例星桥", {}),
        ("C40", {"relation": 2, "page": 2, "pageSize": 2}),
        ("上交所", {"page": 2, "pageSize": 10}),
        ("制造业", {"relation": 4}),
        ("样例星桥 ", {}),
        ("从未登记的实体", {}),
    ):
        result = ok(endpoint, route("neighbors", entity=name, **constraints), stage=19)
        prefix = f'{name} {constraints["relation"]} ' if "relation" in constraints else f"{name} "
        expected = [row for row in lines if row.startswith(prefix) and row[len(name) + 1] in "012345678"]
        start = (result["page"] - 1) * result["pageSize"]
        assert result["total"] == len(expected) and result["directedArcCount"] == len(lines)
        assert result["vertexCount"] == 71
        assert [arc_line(row) for row in result["items"]] == expected[start:start + result["pageSize"]]
        for arc in result["items"]:
            assert arc["from"] == result["center"]
            assert RELATION_NAMES[arc["relation"]["id"]] == arc["relation"]["name"]
        if name in ("样例星桥 ", "从未登记的实体"):
            assert result["center"] is None

    matches = ok(endpoint, route("entities", q="制造业", pageSize=50))["items"]
    major, = [item for item in matches if item["name"] == "制造业"]
    assert major["type"] == "行业大类"
    assert ok(endpoint, route("neighbors", entity="制造业"), stage=19)["center"] == major
    assert ok(endpoint, route("neighbors", id=0), stage=19)["center"]["id"] == 0
    assert ok(endpoint, route("neighbors", id=71), stage=19)["center"] is None
    print("Stage 19 matches native adjacency order, relation filters, paging, and entity identities")


def check_recommendations(endpoint, binaries, temp):
    for entity, page, size in (("C40", 1, 12), ("\ufeff \tC40  ", 2, 2), ("上交所", 2, 16),
                               ("不存在的实体", 1, 12), ("", 1, 12)):
        original = native(binaries[20], temp, entity, data=DATA)
        result = ok(endpoint, route("recommendations", entity=entity, page=page, pageSize=size), stage=20)
        if original == ["Entity not found."]:
            assert result["nativeMessage"] == original[0] and result["entity"] is None
            assert result["total"] == 0 and result["items"] == []
            continue
        assert result["nativeMessage"] is None
        groups = {}
        for line in original:
            groups.setdefault(line.split("->", 1)[0], []).append(line)
        start = (page - 1) * size
        assert result["total"] == len(groups)
        assert [row["stock"]["name"] for row in result["items"]] == list(groups)[start:start + size]
        for row in result["items"]:
            assert row["stock"]["type"] == "股票简称"
            assert [arc_line(arc, True) for arc in row["attributes"]] == groups[row["stock"]["name"]]
            assert row["evidence"] == [arc for arc in row["attributes"] if arc["to"] == result["entity"]]
            assert row["evidence"] and all(arc["from"] == row["stock"] for arc in row["evidence"])
        if entity == "C40":
            assert list(groups) == ["样例星桥", "样例青帆", "样例云汀"]
            assert all(row["evidence"][0]["relation"]["name"] == "具有行业编码" for row in result["items"])
    print("Stage 20 matches native stock and attribute order, with only direct query edges as evidence")


def check_validation_and_snapshot(endpoint):
    for invalid in (
        f"{ROOT}/neighbors", route("neighbors", id=0, entity="样例星桥"),
        route("neighbors", id=-1), route("neighbors", id="", page=2),
        route("neighbors", entity="样例星桥", relation=9), route("neighbors", entity="a/b", page=0),
        route("entities", pageSize=51), f"{ROOT}/recommendations", route("recommendations", entity="a\nb"),
        f"{ROOT}/entities?q=%ff", f"{ROOT}/entities?q=a&q=b",
    ):
        rejected(endpoint, invalid, 400, "INVALID_PARAMETER")
    for operation, body in (
        ("recognize", None), ("recognize", []), ("recognize", {"rule": "x*"}),
        ("recognize", {"rule": 14, "text": ""}), ("recognize", {"rule": "甲*\x00", "text": "甲乙"}),
        ("extract", {"first": "甲", "second": "乙", "text": "甲\n乙"}),
    ):
        rejected(endpoint, f"{ROOT}/{operation}", 400, "INVALID_PARAMETER", "POST", body)
    rejected(endpoint, f"{ROOT}/recognize", 405, "METHOD_NOT_ALLOWED")
    rejected(endpoint, route("neighbors", id=0), 405, "METHOD_NOT_ALLOWED", "POST")

    neighbors = route("neighbors", entity="样例星桥")
    recommendations = route("recommendations", entity="C40", pageSize=50)
    graph_before = ok(endpoint, neighbors, stage=19)
    recommendations_before = ok(endpoint, recommendations, stage=20)
    assert "样例星桥股份有限公司" in [row["to"]["name"] for row in graph_before["items"]]
    assert any(row["stock"]["name"] == "样例星桥" for row in recommendations_before["items"])
    ok(endpoint, "/api/stocks/demo_001", "PATCH", {"companyName": "GUI Phase 05 工作副本"}, stage=3)
    ok(endpoint, "/api/stocks/demo_001", "DELETE", stage=2)
    assert ok(endpoint, "/api/stocks")["total"] == 11
    assert ok(endpoint, neighbors, stage=19) == graph_before
    assert ok(endpoint, recommendations, stage=20) == recommendations_before
    print("Changing and deleting a stock in the GUI working copy leaves the course graph and recommendations identical")


def check_other_dataset(server, binaries, temp):
    fixture = temp / "spaces"
    fixture.mkdir()
    (fixture / "entity.txt").write_bytes(
        "\ufeffAcme North-Desk 股票简称\r\n工业 6 园区 城市\r\nAcme -> Regional Office 机构\r\nFree Float 省份\r\n".encode()
    )
    (fixture / "relation.txt").write_text(
        "Acme North-Desk 位于城市 工业 6 园区\nAcme North-Desk 具有注册地址 工业 6 园区\n"
        "Acme North-Desk 所属机构 Acme -> Regional Office\n", encoding="utf-8",
    )
    before = file_hashes(fixture)
    with serve(server, temp / "spaces-work", data=fixture) as endpoint:
        query = "工业 6 园区"
        native_work = temp / "native-spaces"
        result = ok(endpoint, route("neighbors", entity=query), stage=19)
        lines = native(binaries[19], native_work, data=fixture)
        assert result["vertexCount"] == 4 and result["directedArcCount"] == len(lines) == 6
        assert [arc_line(arc) for arc in result["items"]] == [line for line in lines if line.startswith(query)]
        recommended = ok(endpoint, route("recommendations", entity=f"\t{query} "), stage=20)["items"]
        stock, = recommended
        assert [arc_line(arc, True) for arc in stock["attributes"]] == native(binaries[20], native_work, query, data=fixture)
        assert [arc["relation"]["id"] for arc in stock["evidence"]] == [7, 6]
        no_stock = ok(endpoint, route("recommendations", entity="Free Float"), stage=20)
        assert no_stock["entity"]["name"] == "Free Float" and no_stock["total"] == 0 and no_stock["nativeMessage"] is None
    assert file_hashes(fixture) == before


def check_faults(server, temp):
    no_data = temp / "no-data"
    no_data.mkdir()
    with serve(server, temp / "missing-work", data=no_data) as endpoint:
        rejected(endpoint, f"{ROOT}/entities", 503, "DATA_UNAVAILABLE")
        rejected(endpoint, route("neighbors", id=0), 503, "DATA_UNAVAILABLE")
        rejected(endpoint, route("recommendations", entity="C40"), 503, "DATA_UNAVAILABLE")
        assert ok(endpoint, f"{ROOT}/recognize", "POST", {"rule": "A*", "text": "A甲"}, stage=17)["items"] == ["甲"]
    incomplete = temp / "incomplete"
    incomplete.mkdir()
    (incomplete / "entity.txt").symlink_to(DATA / "entity.txt")
    with serve(server, temp / "incomplete-work", data=incomplete) as endpoint:
        assert ok(endpoint, f"{ROOT}/entities")["total"] == 71
        rejected(endpoint, route("neighbors", id=0), 503, "DATA_UNAVAILABLE")
        (incomplete / "relation.txt").write_text("格式无效\n", encoding="utf-8")
        failure = rejected(endpoint, route("neighbors", id=0), 502, "ALGORITHM_FAILED")
        assert failure["metrics"]["stage"] == 19 and failure["metrics"]["exitCode"] == 1

    binaries = temp / "fake-binaries"
    binaries.mkdir()
    fake_server = binaries / server.name
    shutil.copy2(server, fake_server)
    shutil.copy2(server.parent / "gui_algorithm_launch", binaries)
    stage = binaries / "gui_stage_17"
    stage.write_text("#!/bin/sh\nexec sleep 10\n", encoding="utf-8")
    stage.chmod(0o700)
    work = temp / "timeout-work"
    with serve(fake_server, work, timeout_ms=750) as endpoint:
        body = {"rule": "甲*", "text": "甲乙"}
        with ThreadPoolExecutor(max_workers=1) as pool:
            pending = pool.submit(rejected, endpoint, f"{ROOT}/recognize", 504, "ALGORITHM_TIMEOUT", "POST", body)
            for _ in range(50):
                if list(work.glob("run.*/input.txt")):
                    break
                time.sleep(0.01)
            else:
                raise AssertionError("Slow graph request did not begin")
            assert ok(endpoint, "/api/health")["status"] == "ok"
            metrics = pending.result()["metrics"]
            assert metrics["stage"] == 17 and metrics["durationMs"] >= 750
        assert not list(work.glob("run.*"))
    print("Graph faults return 400/405/502/503/504 and a pending native run leaves health responsive")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=GUI / "build/backend/stock_gui")
    server = parser.parse_args().binary.resolve(strict=True)
    binaries = {stage: (server.parent / f"gui_stage_{stage}").resolve(strict=True) for stage in range(17, 21)}
    before = file_hashes(DATA)
    with tempfile.TemporaryDirectory(prefix="graph-api-", dir=server.parent.parent) as name:
        temp = Path(name)
        work = temp / "work"
        native_work = temp / "native"
        with serve(server, work) as endpoint:
            work_before = file_hashes(work)
            check_text(endpoint, binaries, native_work)
            check_graph(endpoint, binaries, native_work)
            check_recommendations(endpoint, binaries, native_work)
            assert file_hashes(work) == work_before
            check_validation_and_snapshot(endpoint)
        check_other_dataset(server, binaries, temp)
        check_faults(server, temp)
    assert file_hashes(DATA) == before, "Original course data changed"
    print("Knowledge graph API integration passed; original course data hashes match")


if __name__ == "__main__":
    main()
