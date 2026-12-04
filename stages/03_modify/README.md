# 第 3 关 股票基本信息的修改


## 本地编译和运行

在本目录编译。将可执行文件和数据副本放到单独的运行目录，在 `input.txt` 的第一行写股票简称，第二行写新的公司全称。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-modify-run.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '股票基本信息的修改.cpp' -o "$run_dir/stock_modify"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n%s\n' '样例星桥' '样例星桥演示股份有限公司' > input.txt
./stock_modify
```

命中时，`new_stocks.txt` 保存完整顺序表，`result.txt` 输出修改后的股票及其行情。未命中时，`result.txt` 输出一行 `修改失败`。只有命中才调用 `SaveFile`。读取和写入错误通过 `stderr` 报告，退出码为 1。

## 测试复现

沿用上面的路径变量。脚本使用独立临时目录和数据副本。

```sh
cd "$stage_dir"
python3 tests/test_modify.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:exitcode=99 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_modify.py "$data_dir" --sanitize
```

## 核心算法与所有权

1. 从 `elem[1]` 开始精确比较 `indusname`，顺序表中命中的位置和记录总数保持原值。
2. 为返回结果分配一个新 `stock`，复制基本字段，把其 `wholecompany` 设置为新名称。顺序表继续持有行情数组，结果借用它供 `Print` 使用。
3. 副本准备完毕后，用 `swap` 把新名称提交到顺序表。若构建副本时抛出异常，`unique_ptr` 清理临时对象，原表仍保留旧名称。
4. 本地程序保存完整顺序表，然后输出修改结果。返回对象的使用和销毁发生在 `FreeList` 之前。调用者只释放返回的 `stock`，行情由 `FreeList` 统一释放。

设顺序表有 `n` 支股票，被修改股票有 `d` 条行情。最多做 `n` 次简称比较。单条修改的额外空间是一个 `stock` 加上其基本字段字符串所占的空间，行情无需再分配。输出遍历 `d` 条行情，保存遍历整个顺序表。实际耗时也取决于比较、复制和写出的文本字节数。

网页只提交 `ModifyStock` 函数体。`submission/accepted_fragment.cpp` 从正式记录原样复制，保留网页模板注释。本地独立程序还负责加载数据、两行输入、文件保存和资源清理。
