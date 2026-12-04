# 第 5 关 基于折半查找的股票信息查找


## 本地编译和运行

将可执行文件和合成数据副本放入独立的运行目录。在 `input.txt` 的第一行写股票英文名，保留名称中的空格和大小写。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-binary-search-run.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '基于折半查找的股票信息查找.cpp' -o "$run_dir/stock_binary_search"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n' 'Demo Starbridge' > input.txt
./stock_binary_search
tail -n 1 result.txt
```

`result.txt` 先列出命中股票的基本信息和全部行情，最后一行是 `ASL为：3.08`。未命中时，文件只包含 `查找失败`。输入缺失或文件读写失败时，程序将诊断写到标准错误并返回退出码 1。

## 排序、查找与 ASL

`BubbleSort` 按英文名升序交换相邻的完整股票记录，行情随所属股票移动。某轮没有交换时结束排序。`BinarySearch` 在 `L.elem[1]` 至 `L.elem[L.length]` 中取向下舍入的中点，每轮比较一次英文名，命中返回排序后的 1 起始位序，未命中返回 `-1`。

在等概率查找下，`GetASL` 将判定树每层的结点数乘以深度，加总后除以表长。空表的 `GetASL` 返回 `0.0`，程序只在命中时写出 ASL。

冒泡排序最坏做 `O(n²)` 次英文名比较。单次折半查找和 ASL 计算分别执行 `O(log n)` 轮。

## 复现回归

沿用上面的路径变量。脚本在临时目录编译并运行，使用合成数据副本。

```sh
cd "$stage_dir"
python3 tests/test_search.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_search.py "$data_dir" --sanitize
```

本机的 ASan/UBSan 回归使用 `detect_leaks=0`。平台保存的三个函数定义与本地独立源码逐字节一致。 [正式通过片段](submission/accepted_fragment.cpp)
