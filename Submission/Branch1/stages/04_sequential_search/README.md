# 第 4 关 基于顺序查找的股票信息查找


## 本地编译和运行

将可执行文件和合成数据副本放入独立的运行目录。在 `input.txt` 的第一行写股票英文名，保留名称中的空格和大小写。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-search-run.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '基于顺序查找的股票信息查找.cpp' -o "$run_dir/stock_search"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n' 'Demo Starbridge' > input.txt
./stock_search
tail -n 1 result.txt
```

`result.txt` 先列出命中股票的基本信息和全部行情，最后一行是 `ASL为：6.50`。未命中时，文件只包含一行 `查找失败`。输入缺失或文件读写出错时，程序将诊断写到标准错误并返回退出码 1。

## 顺序查找与 ASL

`SequentialSearch` 按原始数据顺序从 `L.elem[1]` 开始逐项比较 `sname`，返回第一个匹配的 1 起始位序。没有匹配时返回 `-1`。长度为 `n` 时最多比较 `n` 次。

命中第 `i` 支股票需比较 `i` 次。对 `n` 支股票等概率查找，成功 ASL 为 `(1 + 2 + ... + n) / n = (n + 1) / 2`，用常数时间计算。`GetASL` 对空表返回 `0.0`，独立程序只在命中时写出 ASL。

## 复现回归

沿用上面的路径变量。脚本在临时目录编译并运行，使用合成数据副本。

```sh
cd "$stage_dir"
python3 tests/test_search.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_search.py "$data_dir" --sanitize
```

`--sanitize` 启用 ASan 和 UBSan。本机运行时设置 `detect_leaks=0`。正式提交中的两个函数与本地独立源码逐字节一致。 [正式通过片段](submission/accepted_fragment.cpp)
