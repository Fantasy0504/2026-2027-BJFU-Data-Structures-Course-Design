# 第 9 关 基于开放地址法的股票信息散列查找


## 本地编译和运行

将可执行文件和合成数据副本放入独立运行目录。在 `input.txt` 第一行写完整股票英文名，原样保留大小写、空格和标点。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-open-addressing-run.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '基于开放地址法的股票信息散列查找.cpp' -o "$run_dir/stock_open_addressing"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n' 'Demo Starbridge' > input.txt
./stock_open_addressing
tail -n 1 result.txt
```

`result.txt` 写入命中股票的完整信息，末行为 `ASL为：1.00`。未命中时输出 `查找失败`。输入缺失、文件读写失败或插入新键时表已满，程序将诊断写到标准错误并返回退出码 1。

## 散列、探测与 ASL

`Hash` 将每个字符的 ASCII 码乘以从 0 开始的下标平方，累加后对 397 取余。实现逐项取余以避免长名称导致的溢出。建表按原文件顺序插入，在线性探测中从初始地址依次访问槽位，槽 `399` 后回到槽 `0`。完整英文名相等才命中，同名插入保留首条记录。

插入和查找共享探测逻辑。遇到空槽即可定位插入或判定未命中，满表最多探测 400 次。散列槽保存基本信息，并借用顺序表持有的行情数组。程序先释放散列表，再释放原记录与行情数组。

本地建表时累计成功插入的探测次数，第一次访问也计入一次。平台接口 `GetASL` 按已存记录逐一重走成功查找路径。回归核对两种计数一致，

## 复现回归

沿用上面的路径变量。脚本在临时目录编译并运行，使用合成数据副本。

```sh
cd "$stage_dir"
python3 tests/test_search.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_search.py "$data_dir" --sanitize
```

本机的 ASan/UBSan 回归使用 `detect_leaks=0`。平台保存的四个接口及共享探测代码与本地逐字节一致。 [正式通过片段](submission/accepted_fragment.cpp)
