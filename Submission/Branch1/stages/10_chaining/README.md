# 第 10 关 基于链地址法的股票信息散列查找


## 本地编译和运行

将可执行文件和合成数据副本放入独立运行目录。在 `input.txt` 第一行写完整股票英文名，原样保留大小写、空格和标点。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-chaining-run.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '基于链地址法的股票信息散列查找.cpp' -o "$run_dir/stock_chaining"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n' 'Demo Starbridge' > input.txt
./stock_chaining
tail -n 1 result.txt
```

`result.txt` 写入命中股票的完整信息，末行为 `ASL为：1.00`。未命中时输出 `查找失败`。输入缺失或文件读写失败时，程序将诊断写到标准错误并返回退出码 1。

## 散列、建链与 ASL

`Hash` 将英文名各字符的 ASCII 码乘以从 0 开始的下标平方，累加后对 397 取余。实现逐项取余以避免中间值溢出。模板使用 400 个带哨兵头结点的桶，散列地址为 0 至 396。

`ListInsert` 按原始数据顺序将记录追加到所属桶的链尾。同名时保留首条记录。`SearchHL` 从哨兵后的第一条记录开始比较完整英文名，命中返回桶号，未命中返回 `-1`。独立版用同一查找逻辑获取命中的记录。链结点保存基本字段，并借用顺序表持有的行情数组。程序先释放链结点，再释放原记录和行情数组。

`GetASL` 逐桶累计实际记录的链内位序，首条记录计一次比较。

## 复现回归

沿用上面的路径变量。脚本在临时目录编译并运行，使用合成数据副本。

```sh
cd "$stage_dir"
python3 tests/test_search.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_search.py "$data_dir" --sanitize
```

本机的 ASan/UBSan 回归使用 `detect_leaks=0`。平台保存的四个接口和查找辅助函数与本地独立源码逐字节一致。 [正式通过片段](submission/accepted_fragment.cpp)
