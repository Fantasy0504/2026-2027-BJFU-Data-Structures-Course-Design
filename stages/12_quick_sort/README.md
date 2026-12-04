# 第 12 关 基于快速排序的股票交易量统计


## 本地编译和运行

将可执行文件和合成数据副本放在临时目录。在 `input.txt` 中依次写入 `YYYYMMDD` 日期和 `stocks.txt` 中的完整城市名，以空白分隔。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-quick-sort-run.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '基于快速排序的股票交易量统计.cpp' -o "$run_dir/stock_quick_sort"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n' '20251022 上海市' > input.txt
./stock_quick_sort
tail -n 2 result.txt
```

`result.txt` 按成交量升序输出匹配股票的基本信息和当日成交量，成交量保留三位小数。上海市样例匹配 4 支股票，KCN 为 7，RMN 为 12。深圳市样例匹配 2 支，KCN 为 2，RMN 为 4。无匹配记录时，两项计数均为 0。输入缺失或文件读写失败时，程序将诊断写入标准错误并返回退出码 1。

## 筛选、快速排序和计数

`FilterStocksByCityAndDate` 按原始顺序精确匹配城市和日期，保存股票指针与行情下标。`QuickSort` 以各子区间的首条记录为枢轴，通过 `Partition` 划分后递归处理左右子区间。有效记录从下标 1 开始，下标 0 用于暂存枢轴。同量股票的相对顺序由分区过程决定。

KCN 累计实际发生的成交量比较。RMN 累计枢轴暂存、每次填坑赋值和枢轴回填，包含双指针相遇时的自赋值。三个接口及两个辅助函数与平台正式通过片段逐字节一致。 [正式通过片段](submission/accepted_fragment.cpp)

## 复现回归

沿用上面的路径变量。脚本在临时目录编译并运行，读取合成数据副本。

```sh
cd "$stage_dir"
python3 tests/test_sort.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_sort.py "$data_dir" --sanitize
```
