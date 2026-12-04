# 课程第 18 关 · 基于规则的股票信息关系抽取



## 本地编译和运行

在运行目录的 UTF-8 文件 `input.txt` 中依次写入实体 1、实体 2 和待匹配文本，各占一行。程序将三元组以 `实体1-关系-实体2` 的格式逐行写入 `result.txt`。没有匹配时输出「实体之间不存在关系」。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
run_dir=$(mktemp -d /tmp/stock-relation-run.XXXXXX)

c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    "$stage_dir/基于规则的股票信息关系抽取.cpp" -o "$run_dir/stock_relation"

cd "$run_dir"
printf '%s\n' '甲公司' '武汉市' '甲公司位于武汉市。甲公司总部在武汉市。' > input.txt
./stock_relation
cat result.txt
```

示例中两处匹配都输出 `甲公司-具有注册地址-武汉市`，每处匹配独占一行。

## 配对与规则

用 BF 朴素匹配找出两个实体的全部出现位置。按实体 1 的起点遍历，依次考察其结束位置之后的所有实体 2 起点。两实体之间的原文须与规则中的连接文字完全相同，空格和标点也参与比较。每次匹配均按原文位置输出。

独立版使用教师模板的四组规则。以下 11 条连接文字均经平台试跑确认。

| 三元组中的关系 | 两实体之间的连接文字 |
| --- | --- |
| 属于行业大类 | 行业类别为、属于 |
| 所属机构 | 所属机构为、的公司是、隶属 |
| 具有注册地址 | 位于、坐落于、总部在 |
| 主营业务为 | 包括、专注于、主营业务为 |

## 复现回归

```sh
cd "$stage_dir"
python3 tests/test_relation.py
python3 tests/test_relation.py --sanitize
```
