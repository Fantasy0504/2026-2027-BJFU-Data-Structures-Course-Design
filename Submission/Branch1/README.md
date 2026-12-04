# Stock Analytics · 股票信息管理与智能分析系统

动画工作台包含 21 个数据结构关卡，覆盖股票档案与日行情、查找、成交量排序、VWAP 并行评估、知识图谱和问答。随分支提供 12 支虚构股票及匹配的合成行情、成交和图谱。 [数据格式与复现](LOCAL-MATERIALS.md)

## 启动动画工作台

### macOS

安装 Xcode 命令行工具、CMake、libcurl 和 Python 3.11+。使用 Homebrew 时，可运行 `brew install cmake curl python`。然后在项目根目录执行。

```bash
bash ./start-macos.sh
```

### Windows

安装 Python 3.11+ 和 x64 MSYS2。启动器会在 `%LOCALAPPDATA%\StockAnalytics\msys64` 查找 MSYS2。打开 MSYS2 MSYS 终端，更新包索引并通过 `pacman -S --needed gcc make cmake libcurl-devel` 安装构建依赖。 [MSYS2 安装](https://www.msys2.org/)

在项目根目录的 PowerShell 中执行。

```powershell
$msysBash = Join-Path $env:LOCALAPPDATA 'StockAnalytics\msys64\usr\bin\bash.exe'
$env:MSYSTEM = 'MSYS'
$env:CHERE_INVOKING = '1'
$env:LC_ALL = 'C.UTF-8'
& $msysBash --login -c 'cmake -S gui/backend -B gui/build/backend-windows -DCMAKE_BUILD_TYPE=Release && cmake --build gui/build/backend-windows --target stock_gui --parallel 3'
if ($LASTEXITCODE -ne 0) { throw 'C++ 后端构建失败' }
& '.\animation-web\启动.bat'
```

浏览器会打开终端显示的本机地址，通常为 `http://localhost:8000/index.html`。可用 `1` 查询第一支股票，用 `Demo Starbridge` 运行精确查找，用 `900000001` 运行 VWAP。 [逐关演示输入](gui/DEMO.md)

## 系统架构

```mermaid
flowchart LR
    Browser["动画工作台 · HTML、CSS、Canvas"] <-->|"本机 HTTP"| Service["Python 本机服务"]
    Service --> Stages["第 1～20 关 · C++ 课程程序"]
    Service --> QA["第 21 关 · 原生 C++ 图谱问答"]
    Stages --> Data["股票档案、日行情、成交与图谱"]
    QA --> Data
    QA -->|"HTTPS"| DeepSeek["DeepSeek"]
```

本机服务运行课程程序，网页按程序输出播放算法过程，并显示与之对应的源码。第 2、3 关在各自的工作目录生成股票表。第 15、16 关在本机用 CPU 演示并行计算，昇腾目录提供独立的 CPU 和 NPU 源码。 [二次开发说明](animation-web/二次开发说明.md) · [动画工作台接口](animation-web/接口说明.md) · [昇腾实验](huawei-ascend/SUMMARY.md)

## 21 个课程关卡

在关卡页运行 C++ 程序后，可以播放、回退或分步查看动画。演示提供源码高亮、行号和阶段切换。

舞动的算法平台第 15～18 题对应课程第 17～20 关，这四个源码目录沿用平台题号。

| 关卡 | 功能与数据结构 | 源码 |
| ---: | --- | --- |
| 1 | 股票档案与日行情，按顺序表位置查询 | [01_storage](stages/01_storage/) |
| 2 | 在股票工作副本中删除记录 | [02_delete](stages/02_delete/) |
| 3 | 在股票工作副本中修改公司全称 | [03_modify](stages/03_modify/) |
| 4 | 顺序查找 | [04_sequential_search](stages/04_sequential_search/) |
| 5 | 折半查找 | [05_binary_search](stages/05_binary_search/) |
| 6 | 二叉排序树查找 | [06_bst_search](stages/06_bst_search/) |
| 7 | B 树查找 | [07_btree_search](stages/07_btree_search/) |
| 8 | 字典树前缀查找 | [08_trie_search](stages/08_trie_search/) |
| 9 | 开放地址法散列查找 | [09_open_addressing](stages/09_open_addressing/) |
| 10 | 链地址法散列查找 | [10_chaining](stages/10_chaining/) |
| 11 | 直接插入排序统计日成交量 | [11_insertion_sort](stages/11_insertion_sort/) |
| 12 | 快速排序统计指定日期、城市的成交量 | [12_quick_sort](stages/12_quick_sort/) |
| 13 | 堆排序选出指定行业的日成交量前三名 | [13_heap_sort](stages/13_heap_sort/) |
| 14 | 归并排序汇总行业每日成交量 | [14_merge_sort](stages/14_merge_sort/) |
| 15 | 顺序表分区求和与归约，计算成交前缀的 VWAP | [动画版顺序表程序](animation-web/web_tasks/task15_基于顺序表的并行股票交易评估.cpp) |
| 16 | 二叉树分层求子树和与前缀和，计算 VWAP | [动画版二叉树程序](animation-web/web_tasks/task16_基于二叉树的并行股票交易评估.cpp) |
| 17 | BF 字符串匹配与规则驱动的实体识别 | [15_entity_recognition](stages/15_entity_recognition/) |
| 18 | 按规则抽取实体之间的关系 | [16_relation_extraction](stages/16_relation_extraction/) |
| 19 | 以双向邻接表构建及查询股票知识图谱 | [17_knowledge_graph](stages/17_knowledge_graph/) |
| 20 | 按直接邻接关系推荐股票并提供推荐依据 | [18_stock_recommendation](stages/18_stock_recommendation/) |
| 21 | DeepSeek KG-RAG，结合股票图谱检索与证据校验生成回答 | [21_stock_qa](stages/21_stock_qa/) |

第 4～10 关展示原生算法的平均查找长度（ASL）。第 11～14 关保持各自的排序语义，并显示关键字比较次数（KCN）、记录移动次数（RMN）和耗时。第 17、18 关保留原输出顺序及重复匹配。第 19、20 关支持查看具体邻接关系与推荐依据。 [逐关输入与样例](gui/DEMO.md#逐关补充样例) · [动画工作台接口](animation-web/接口说明.md)

## 配置第 21 关问答

在项目根目录创建本机配置 `.env.deepseek`，参考 `.env.example` 填入所用服务的地址、密钥和模型名，再重启工作台。可使用「样例星桥的上市交易所和主营业务是什么？」核对引用。 [问答实现与配置](stages/21_stock_qa/README.md)

## 其他入口

- 原版 React 工作台使用 `./gui/scripts/run.sh production`。 [构建与 API](gui/README.md)
- 第 15、16 关的独立 CPU 和昇腾 NPU 源码可使用同一份合成逐笔成交。 [并行实验](huawei-ascend/SUMMARY.md)
- macOS 可使用本机 Chat Completions 替身验证所有关卡及第 21 关的引用。

```bash
bash ./start-macos.sh --build-only
python3 -B animation-web/tests/smoke.py
```
