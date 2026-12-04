# 课程第 17 关 · 基于规则的股票信息实体识别



## 本地编译和运行

在运行目录的 UTF-8 文本文件 `input.txt` 中写入两行，第一行是规则，第二行是待匹配文本。程序将每个匹配的实体逐行写入 `result.txt`。没有匹配时输出「无匹配」。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
run_dir=$(mktemp -d /tmp/stock-entity-run.XXXXXX)

c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    "$stage_dir/基于规则的股票信息实体识别.cpp" -o "$run_dir/stock_entity"

cd "$run_dir"
printf '%s\n' '在***上市' '样例星桥在上交所上市，某公司在深交所上市。' > input.txt
./stock_entity
cat result.txt
```

示例输出依次为「上交所」「深交所」，各占一行。

## 匹配规则

规则中的星号连续成段，每个星号匹配一个 UTF-8 汉字。程序用 BF 朴素匹配定位前缀，再检查其后的指定数量汉字和字面后缀。星号位于规则左侧时，用 BF 定位后缀，再向左检查实体。实体按文本位置输出，保留重复和重叠的匹配。

汉字覆盖 Unicode 17.0 中已分配的中日韩统一和兼容表意文字，以及汉字数字「〇」。 [Unicode 字符数据库](https://www.unicode.org/Public/17.0.0/ucd/Scripts.txt)

## 复现回归

```sh
cd "$stage_dir"
python3 tests/test_entity.py
python3 tests/test_entity.py --sanitize
```
