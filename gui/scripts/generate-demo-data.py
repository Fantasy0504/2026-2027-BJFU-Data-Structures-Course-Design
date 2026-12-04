#!/usr/bin/env python3
"""Generate a self-contained synthetic data directory for the Stock Analytics GUI."""

import argparse
from dataclasses import dataclass
from datetime import date, timedelta
from pathlib import Path
from random import Random


@dataclass(frozen=True)
class Stock:
    name: str
    english: str
    industry_code: str
    province: str
    city: str
    exchange: str
    business: str


STOCKS = (
    Stock("样例星桥", "Demo Starbridge", "C40", "上海", "上海市", "上交所", "工业光学与成像"),
    Stock("样例青帆", "Demo Green Sail", "C40", "江苏省", "南京市", "深交所", "环境传感仪器"),
    Stock("样例云汀", "Demo Cloudbank", "C40", "广东省", "深圳市", "深交所", "测绘仪器与标定"),
    Stock("样例澄岩", "Demo Clearstone", "C32", "上海", "上海市", "上交所", "铜合金材料"),
    Stock("样例霁岭", "Demo Sunridge", "C32", "四川省", "成都市", "深交所", "轻型合金制品"),
    Stock("样例铜叶", "Demo Copperleaf", "C32", "江苏省", "南京市", "北交所", "再生金属加工"),
    Stock("样例雨杉", "Demo Raincedar", "C36", "上海", "上海市", "上交所", "轻型车辆部件"),
    Stock("样例环川", "Demo Riverloop", "C36", "四川省", "成都市", "深交所", "车辆电驱系统"),
    Stock("样例岚轮", "Demo Mistwheel", "C36", "北京", "北京市", "北交所", "车辆热管理组件"),
    Stock("样例月仓", "Demo Moonvault", "I65", "北京", "北京市", "上交所", "仓储调度软件"),
    Stock("样例梧桐", "Demo Silverbough", "I65", "广东省", "深圳市", "深交所", "工业数据分析软件"),
    Stock("样例浮舟", "Demo Sundrift", "I65", "上海", "上海市", "北交所", "港口物流管理平台"),
)

INDUSTRIES = {
    "C32": ("制造业", "有色金属冶炼和压延加工业"),
    "C36": ("制造业", "汽车制造业"),
    "C40": ("制造业", "仪器仪表制造业"),
    "I65": ("信息传输、软件和信息技术服务业", "软件和信息技术服务业"),
}

# The graph and stock dossier share the same attributes and stock names.
GRAPH_FIELDS = (
    ("机构名称", "所属机构", "机构"),
    ("上市交易所", "上市于", "上市交易所"),
    ("行业编码", "具有行业编码", "行业编码"),
    ("行业大类", "属于行业大类", "行业大类"),
    ("行业二级类", "属于行业二级类", "行业二级类"),
    ("省份", "位于省份", "省份"),
    ("城市", "位于城市", "城市"),
    ("地址", "具有注册地址", "地址"),
    ("主营业务", "主营业务为", "主营业务"),
)


def dossier(stock: Stock, number: int) -> dict[str, str]:
    major, minor = INDUSTRIES[stock.industry_code]
    return {
        "CODE": f"demo_{number:03d}",
        "股票简称": stock.name,
        "英文名": stock.english,
        "行业编码": stock.industry_code,
        "行业大类": major,
        "行业二级类": minor,
        "上市交易所": stock.exchange,
        "机构名称": f"{stock.name}股份有限公司",
        "上市日期": "2022-06-15",
        "省份": stock.province,
        "城市": stock.city,
        "法人": "",
        "地址": f"{stock.city}演示园区{number}号（虚构）",
        "网址": "",
        "邮箱": "",
        "电话": "",
        "主营业务": stock.business,
        "经营范围": f"{stock.business}的研发与服务（合成演示）",
    }


def history(number: int) -> str:
    rng = Random(94021 + number)
    previous = 1800 + 235 * number
    day = date(2025, 9, 15)
    end = date(2025, 11, 14)
    rows = []
    while day <= end:
        if day.weekday() < 5:
            opening = previous + rng.randint(-18, 21)
            close = opening + rng.randint(-95, 103)
            high = max(opening, close) + rng.randint(6, 59)
            low = min(opening, close) - rng.randint(6, 59)
            volume = 120_000 + number * 64_000 + rng.randint(0, 1_250_000)
            change = close - previous
            rows.append(";".join((
                day.strftime("%Y%m%d"), f"{opening / 100:.2f}", f"{close / 100:.2f}",
                f"{high / 100:.2f}", f"{low / 100:.2f}", str(volume),
                f"{volume * (opening + close) / 200:.2f}", f"{volume / 1_500_000:.2f}",
                f"{100 * change / previous:.2f}", f"{change / 100:.2f}",
            )))
            previous = close
        day += timedelta(days=1)
    return "\n".join(rows) + "\n"


def trades() -> str:
    rows = ["trade_id stockcode date time volume_t price turnover_t"]
    market_open = (9 * 60 + 35) * 60
    for index in range(16):
        trade_id = 899_999_997 + index
        stock = "demo_002" if index % 3 == 2 else "demo_001"
        nanoseconds = (market_open + 7 * index) * 1_000_000_000
        volume = 100 + 75 * (index % 5)
        price = 203_000 + 390 * (index % 7)
        rows.append(f"{trade_id} {stock} 20251022 {nanoseconds} {volume} {price} {volume * price}")
    return "\n".join(rows) + "\n"


def write_new(path: Path, content: str) -> None:
    with path.open("x", encoding="utf-8", newline="\n") as file:
        file.write(content)


def generate(destination: Path) -> None:
    destination.mkdir()
    details = destination / "detail"
    details.mkdir()
    entities = {}
    relations = []
    records = []
    for number, stock in enumerate(STOCKS, start=1):
        fields = dossier(stock, number)
        records.append("\n".join(f"{field}:{value}" for field, value in fields.items()) + "\n#\n")
        write_new(details / f"{fields['CODE']}.txt", history(number))
        entities[stock.name] = "股票简称"
        for field, relation, kind in GRAPH_FIELDS:
            tail = fields[field]
            entities[tail] = kind
            relations.append(f"{stock.name}\t{relation}\t{tail}\n")
    write_new(destination / "stocks.txt", "".join(records))
    write_new(destination / "entity.txt", "".join(f"{name}\t{kind}\n" for name, kind in entities.items()))
    write_new(destination / "relation.txt", "".join(relations))
    write_new(destination / "trades.txt", trades())


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output_dir", type=Path, help="a new directory with an existing parent")
    args = parser.parse_args()
    try:
        generate(args.output_dir)
    except OSError as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
