# 第 13 关 基于堆排序的股票成交量统计


## 本地编译和运行

在 `input.txt` 中依次写入完整行业编码和 `YYYYMMDD` 交易日期，以空白分隔。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-heap-sort-run.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '基于堆排序的股票成交量统计.cpp' -o "$run_dir/stock_heap_sort"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n' 'C32' '20251022' > input.txt
./stock_heap_sort
cat result.txt
```

`result.txt` 按成交量从高到低输出最多三支股票的基本信息和当日成交量。比较使用原始成交量，输出按模板取整数。匹配不足三支时按实际条数输出，无匹配时只输出值为 0 的 KCN 和 RMN。

## 筛选、建堆和计数

`FilterStocks` 按原始顺序精确匹配行业编码和日期，保存股票指针与行情下标。`CreatHeap` 从最后一个非叶结点向前建大根堆。每次输出堆顶后，用末项补位并调用 `HeapAdjust` 恢复堆性质，第三次取出也执行这一过程。左右子结点成交量相等时取左子结点，待下沉记录与选中子结点的成交量相等时停止。

KCN 累计实际的成交量比较。RMN 累计堆调整时的暂存、子结点上移和回填。三个接口和成交量辅助函数与正式通过片段逐字节一致。 [正式通过片段](submission/accepted_fragment.cpp)

## 复现回归

沿用上面的路径变量。脚本在临时目录编译和运行，读取合成数据副本。

```sh
cd "$stage_dir"
python3 tests/test_heap.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_heap.py "$data_dir" --sanitize
```
