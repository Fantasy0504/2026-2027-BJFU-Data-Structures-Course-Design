# 第 1 关 股票基本信息的存储


## 源码和评测记录

| 文件 | 用途 |
| --- | --- |
| `股票基本信息的存储.cpp` | 独立运行版本，包含结构体、`main` 和 `FreeList` |
| `submission/accepted_fragment.cpp` | 从平台「我的提交」复制的正式通过片段，包含平台编辑区的参考注释和四个函数 |

## 本地运行

从本目录编译。将可执行文件放在单独的运行目录，运行目录同时放入 `stocks.txt`、`detail/` 和 `input.txt`。`input.txt` 写入一个从 1 开始的位置，运行后读取同目录的 `result.txt`。

```sh
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '股票基本信息的存储.cpp' -o stock_storage
```

在本目录用合成数据目录复现回归测试。测试脚本会将数据复制到独立临时目录。

```sh
data_dir="$(cd ../../demo-data && pwd -P)"
python3 tests/test_storage.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:exitcode=99 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_storage.py "$data_dir" --sanitize
```
