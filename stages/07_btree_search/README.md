# 第 7 关 基于 B 树的股票信息查找


## 本地编译和运行

将可执行文件和合成数据副本放入独立的运行目录。在 `input.txt` 第一行写股票英文名，保留名称中的空格和大小写。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-btree-search-run.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '基于B树的股票信息查找.cpp' -o "$run_dir/stock_btree_search"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n' 'Demo Starbridge' > input.txt
./stock_btree_search
tail -n 1 result.txt
```

`result.txt` 先列出命中股票的基本信息和全部行情，最后一行为 `ASL为：2.58`。未命中时，文件只包含 `查找失败`。输入缺失或文件读写失败时，程序将诊断写到标准错误并返回退出码 1。

## 建树、查找与 ASL

程序按 `stocks.txt` 的原始顺序逐条调用 `InsertBTree`。插入完成后，三阶 B 树的每个结点有 1 至 2 个关键字。插入形成第 3 个关键字时分裂结点，将中间键、对应记录指针和右子树交给上一层。需要一路分裂到根时创建新根。插入前预先分配分裂所需的结点，分配失败时原树保持有效。

`SearchBTree` 在结点内按 ASCII 字典序比较完整英文名。命中返回结点及 1 起始的键下标，未命中返回最后访问的叶结点及插入位置。同名插入返回 `false`，保留首条记录。结点借用顺序表中的记录指针，程序先释放 B 树，再释放顺序表及行情数组。

成功 ASL 是每个关键字成功查找的结点访问次数的平均值。根深度为 1，含两个键的结点按其深度计入两次。空树的 ASL 为 `0.0`，程序只在命中时写出 ASL。

固定三阶时，单次查找和插入至多访问 `O(log n)` 个结点。建树时间为 `O(n log n)`，ASL 遍历时间为 `O(n)`。

## 复现回归

沿用上面的路径变量。脚本在临时目录编译并运行，使用合成数据副本。

```sh
cd "$stage_dir"
python3 tests/test_search.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_search.py "$data_dir" --sanitize
```

本机的 ASan/UBSan 回归使用 `detect_leaks=0`。平台保存的三个接口及其辅助函数与本地独立源码逐字节一致。 [正式通过片段](submission/accepted_fragment.cpp)
