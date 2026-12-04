# 第 6 关 基于二叉排序树的股票信息查找


## 本地编译和运行

将可执行文件和合成数据副本放入独立的运行目录。在 `input.txt` 第一行写股票英文名，保留名称中的空格和大小写。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-bst-search-run.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '基于二叉排序树的股票信息查找.cpp' -o "$run_dir/stock_bst_search"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n' 'Demo Starbridge' > input.txt
./stock_bst_search
tail -n 1 result.txt
```

`result.txt` 先列出命中股票的基本信息和全部行情，最后一行是 `ASL为：3.33`。未命中时，文件只包含 `查找失败`。输入缺失或文件读写失败时，程序将诊断写到标准错误并返回退出码 1。

## 建树、查找与 ASL

程序按 `stocks.txt` 的原始顺序逐条调用 `InsertBST`。英文名小于当前结点时走左子树，大于时走右子树，等名时保留先插入的记录。`SearchBST` 按同一比较规则查找命中结点。树结点保存基本信息并借用顺序表的行情数组。程序先释放树结点，再释放顺序表及行情数组。

树根深度为 1，命中某个结点时的比较次数等于其深度。`GetASL` 对深度求和后除以实际结点数。空树的 `GetASL` 返回 `0.0`，程序只在命中时写出 ASL。

树高为 `h` 时，每次插入和查找最多比较 `h` 次。逐一插入 `n` 条记录最坏做 `O(n²)` 次比较。结点计数、ASL 和释放各遍历一次树，每次遍历耗时 `O(n)`，递归栈空间为 `O(h)`。

## 复现回归

沿用上面的路径变量。脚本在临时目录编译并运行，使用合成数据副本。

```sh
cd "$stage_dir"
python3 tests/test_search.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_search.py "$data_dir" --sanitize
```

本机的 ASan/UBSan 回归使用 `detect_leaks=0`。平台保存的三个函数和深度求和函数与本地独立源码逐字节一致。 [正式通过片段](submission/accepted_fragment.cpp)
