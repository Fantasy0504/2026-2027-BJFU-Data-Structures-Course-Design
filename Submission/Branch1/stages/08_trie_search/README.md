# 第 8 关 基于字典树的股票信息查找


## 本地编译和运行

将可执行文件和合成数据副本放入独立的运行目录。在 `input.txt` 第一行写股票英文名前缀，原样保留大小写、空格和标点。空行表示空前缀，可匹配整棵树。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-trie-search-run.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '基于字典树的股票信息查找.cpp' -o "$run_dir/stock_trie_search"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n' 'Demo ' > input.txt
./stock_trie_search
tail -n 1 result.txt
```

`result.txt` 按字典序列出匹配项并在末行输出 ASL。未命中时，文件只包含 `查找失败`。缺少输入、文件读写失败或原始英文名出现非 ASCII 字符时，程序将诊断写到标准错误并返回退出码 1。

## 建树、前缀查找与 ASL

`BuildTree` 按原文件顺序插入，以字符的 ASCII 码索引每个结点的 128 个子结点。完整英文名的终止结点保存原始股票记录指针，同名时保留首条记录。树结点借用顺序表中的记录，程序先释放字典树，再释放顺序表及行情数组。

`SearchPrefixNode` 沿前缀定位至对应结点，随后按 ASCII 字典序收集子树内的股票。当前结点对应一支股票时，先收集该股票，再访问其子结点。非 ASCII 查询按未命中处理。

`GetASL` 将顺序表中完整英文名的长度总和除以股票数。空表的 ASL 为 `0.0`。每次查询命中后在全部匹配结果末尾输出一次 ASL。

设所有英文名的总字符数为 `s`，查询前缀长度为 `p`。固定 ASCII 表下，建树耗时 `O(s)`，定位前缀最多访问 `p` 层。收集结果遍历前缀子树，ASL 计算逐条累计顺序表中的名称长度。

## 复现回归

沿用上面的路径变量。脚本在临时目录编译并运行，使用合成数据副本。

```sh
cd "$stage_dir"
python3 tests/test_search.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_search.py "$data_dir" --sanitize
```

本机的 ASan/UBSan 回归使用 `detect_leaks=0`。平台保存的三个接口及清理辅助函数与本地独立源码逐字节一致。 [正式通过片段](submission/accepted_fragment.cpp)
