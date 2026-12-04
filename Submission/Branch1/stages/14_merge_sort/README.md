# 第 14 关 基于归并排序的股票成交量统计


## 本地编译和运行

在 `input.txt` 中写入完整行业编码。以下命令在临时目录运行，读取合成数据副本。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-merge-sort-run.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '基于归并排序的股票成交量统计.cpp' -o "$run_dir/stock_merge_sort"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n' 'C36' > input.txt
./stock_merge_sort
head -n 8 result.txt
```

`result.txt` 前两行分别为 KCN 和 RMN，后续每行为交易日期和行业当日总成交量，总量保留三位小数。无匹配行情时只输出两项零计数。

## 汇总与归并

`industryDailyVolume` 按股票顺序表和对应行情的原始顺序遍历数据。每个日期在首次遇到时写入从下标 1 开始的汇总表，同日的后续记录累加至该项。独立版按教师模板支持最多 5000 个汇总日期。

`MergeSort` 将区间递归二分，`Merge` 按成交量合并，成交量相同时先取左侧记录。KCN 记录实际发生的成交量比较，每轮 RMN 等于写入临时数组的记录数。三个接口与平台正式通过片段逐字节一致。 [正式通过片段](submission/accepted_fragment.cpp)

## 复现回归

沿用上面的目录变量。

```sh
cd "$stage_dir"
python3 tests/test_merge.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_merge.py "$data_dir" --sanitize
```
