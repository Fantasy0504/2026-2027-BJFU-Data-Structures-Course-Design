# 第 11 关 基于直接插入排序的股票成交量统计


## 本地编译和运行

将可执行文件和合成数据副本放在临时运行目录。在 `input.txt` 中写入一个 `YYYYMMDD` 日期。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-insertion-run.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '基于直接插入排序的股票成交量统计.cpp' -o "$run_dir/stock_insertion"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n' '20251022' > input.txt
./stock_insertion
tail -n 2 result.txt
```

`result.txt` 按成交量升序输出符合日期的股票基本信息和当日成交量，成交量保留三位小数。无匹配记录时输出两个值为 0 的计数。输入缺失或文件读写失败时，程序写入标准错误并返回退出码 1。

## 筛选、排序和计数

两个顺序表的有效下标均从 1 开始。`FilterStocksByDate` 按原数据顺序记录股票指针与匹配的行情下标。`InsertSort` 从第二条记录开始依次向已排序的前缀插入。只有成交量严格大于待插入成交量的记录会右移，同量股票保留原始顺序。

KCN 统计实际进行的成交量比较。RMN 统计每轮的暂存和回填，以及每条记录的右移。两个接口和成交量辅助函数与平台正式通过片段逐字节一致。 [正式通过片段](submission/accepted_fragment.cpp)

## 复现回归

沿用上面的路径变量。脚本在临时目录编译和运行，读取合成数据副本。

```sh
cd "$stage_dir"
python3 tests/test_sort.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_sort.py "$data_dir" --sanitize
```
