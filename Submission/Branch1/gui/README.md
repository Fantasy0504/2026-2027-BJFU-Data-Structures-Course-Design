# 股票信息管理与智能分析系统 · Stock Analytics

GUI 提供系统总览、股票信息管理、股票查找实验室、股票交易统计、并行计算分析、股票知识图谱、AI 智能问答和系统信息。第 1～3 关管理股票档案，第 4～10 关执行精确查找与前缀查找，第 11～14 关统计日行情成交量，第 15、16 关使用合成成交运行 CPU 程序，第 17～20 关执行实体识别、关系抽取、图谱查询与股票推荐，第 21 关使用 DeepSeek 和合成图谱回答股票问题。总览和系统信息分别统计课程已完成关卡和 Web 接入模块。

[逐关演示输入](DEMO.md)

## 环境和启动

需要支持 C++17 的 Clang 或 GCC、CMake 3.16+、libcurl 7.85+ 的开发文件、Node.js 20.19+ 或 22.12+（以 `frontend/package.json` 为准）、npm 和 Bash。开发启动脚本使用 curl 等待 API。课程回归及 GUI API 测试使用 Python 3.11+，浏览器验收使用 Chrome 或明确指定的 Chromium 浏览器。实现使用 macOS 与 Linux 通用的 POSIX 进程接口。

默认读取仓库内的 `demo-data/` 合成样例。 [数据和复现](../LOCAL-MATERIALS.md)

从仓库根目录执行以下任一命令。

```bash
# 构建前端和后端，随后启动生产服务器
./gui/scripts/run.sh production

# 只构建，或用已构建的产物启动
./gui/scripts/run.sh build
./gui/scripts/run.sh start

# 启动后端和 Vite 开发服务器
./gui/scripts/run.sh dev
```

生产页面地址为 [127.0.0.1:8080](http://127.0.0.1:8080)。开发页面地址为 [127.0.0.1:5173](http://127.0.0.1:5173)，Vite 将 `/api` 代理到回环后端。可设置 `GUI_BACKEND_PORT` 指定两端共同使用的后端端口。使用 Ctrl+C 停止服务。构建脚本将 CMake 输出及 npm 缓存写入 `gui/build/`，前端生成 `gui/frontend/dist/`，默认工作档案位于 `gui/runtime/`。

单独编译后端或前端时，可以执行以下命令。

```bash
cmake -S gui/backend -B gui/build/backend -DCMAKE_BUILD_TYPE=Release
cmake --build gui/build/backend --parallel
npm --prefix gui/frontend ci --cache "$PWD/gui/build/npm-cache"
npm --prefix gui/frontend run typecheck
npm --prefix gui/frontend run build
```

使用 `--data-dir`、`--work-dir` 和 `--frontend-dir` 可改变服务读取的数据目录、工作目录和静态页面目录。独立后端二进制的 `--port` 默认为 8080。生产模式由 Mongoose 同时提供 API、前端构建资源和页面路由。

## 算法可视化

主导航「算法可视化」和总览中的关卡链接可打开 21 个逐步演示。选中关卡后可播放、暂停、逐步前进或回退，也可通过进度条直接查看指定步骤。「查看对应源码」打开该关的完整实现。

演示使用浏览器中的小型教学样例。数组、树和邻接图按操作步骤更新，VWAP 展示分区归约或树形前缀和，问答关用预设的模型输出展示检索证据与答案校验。各功能页提供合成样例的实际执行结果。

## HTTP API

路由统一返回 `success`、`data`、`error`、`metrics`。失败时 `data` 为 `null`，`error` 包含机器可读的 `code` 和中文 `message`。调用算法时 `metrics` 提供关卡编号 `stage`、进程退出码 `exitCode` 和实测耗时 `durationMs`，其余为 `null`。

| 方法和路径 | 用途 |
| --- | --- |
| `GET /api/health` | 后端进程健康状态。 |
| `GET /api/system/info` | 实际编译环境、文件状态、股票和行情记录数量、已完成课程关卡及 Web 接入数量。 |
| `GET /api/system/modules` | Web 已接入的算法编号、名称及状态。 |
| `GET /api/search?stage=8&q=Changzhou&page=1&pageSize=20` | 用指定的第 4～10 关原程序查找，返回匹配记录、成功 ASL 和子进程耗时。 |
| `GET /api/trading?stage=13&industryCode=C32&date=2025-10-22` | 用指定的第 11～14 关原程序统计成交量，返回原排序结果、KCN、RMN 和子进程耗时。 |
| `GET /api/trading/options` | 返回当前工作档案中的城市名和行业编码候选值。 |
| `GET /api/parallel?stage=15&tradeId=900000001` | 运行指定关卡的原 CPU 程序，返回该笔交易的前缀累计量、成交额、VWAP、评估和本次耗时。 |
| `GET /api/parallel/evidence?stage=16` | 读取指定关卡的实机验收归档。默认返回空列表。 |
| `POST /api/graph/recognize` | 第 17 关。请求 JSON 为 `{"rule":"在***上市","text":"在上交所上市"}`，按原程序顺序返回识别结果。 |
| `POST /api/graph/extract` | 第 18 关。请求 JSON 为 `{"first":"甲公司","second":"武汉市","text":"甲公司位于武汉市。"}`，返回关系三元组。 |
| `GET /api/graph/entities` | 分页浏览课程实体。可用 `q` 按名称片段筛选，同时返回关系下标和名称。 |
| `GET /api/graph/neighbors?entity=C40&relation=2` | 第 19 关。用完整 `entity` 或实体 `id` 查询，可按 `relation` 筛选邻接关系。 |
| `GET /api/graph/recommendations?entity=C40` | 第 20 关。输入完整实体名称，分页返回原程序推荐的股票、直接依据与股票属性。 |
| `GET /api/qa/status` | 后端模型配置是否已载入、原始图谱是否可读、问答执行文件是否可用。 |
| `POST /api/qa` | 第 21 关。请求 JSON 为 `{"question":"样例星桥的上市交易所是什么？"}`，返回回答、证据和实测耗时。 |
| `GET /api/stocks` | 按 1 起始的 `page` 和 `pageSize` 分页。可按 `city`、`industry`、`exchange` 筛选，或用 `q` 搜索。 |
| `GET /api/stocks/position/{pos}` | 第 1 关。按 1 起始的位置执行原程序，返回完整档案和分页行情。 |
| `GET /api/stocks/{code}` | 读取当前工作档案的全部基本字段。 |
| `GET /api/stocks/{code}/history` | 从指定股票的 `detail/<股票代码>.txt` 读取行情。可用 `from`、`to` 设定含边界的日期范围（`YYYY-MM-DD`），用 `page`、`pageSize` 分页。 |
| `DELETE /api/stocks/{code}` | 第 2 关。按代码核对工作档案，并用完整股票简称执行删除。 |
| `PATCH /api/stocks/{code}` | 第 3 关。请求 JSON 为 `{"companyName":"新公司全称"}`。按代码核对档案后用简称和新名称执行修改。 |
| `POST /api/system/reset-data` | 将当前工作档案恢复为验证通过的原始 `stocks.txt`。浏览器操作有独立确认对话框。 |

非法参数返回 HTTP 400，股票或位置不存在返回 404，算法执行或输出失败返回 502，数据不可用返回 503，算法超时返回 504。空行情文件返回成功和空列表。

### 股票查找实验室

页面位于 `/stocks/search-lab`，可用 `?stage=4` 至 `?stage=10` 预选算法。`/api/search` 要求 `stage` 和 `q`，`q` 可为空，接受最长 512 字节的单行 UTF-8 文本。`page` 从 1 起，`pageSize` 默认为 20，最大为 100。查询保留大小写、空格、水平制表符和标点。请求脚本应使用 URL 编码传递完整输入。

| 关卡 | 输入与结果 | 成功 ASL |
| --- | --- | --- |
| 4 顺序查找 | 完整股票英文名 | 顺序比较次数的平均值 |
| 5 折半查找 | 完整股票英文名 | 折半判定树的平均比较次数 |
| 6 二叉排序树查找 | 完整股票英文名 | 实际结点深度的平均值 |
| 7 B 树查找 | 完整股票英文名 | 成功查找的平均结点访问次数 |
| 8 字典树前缀查找 | 股票英文名前缀。空前缀遍历整棵树，匹配保持原程序的 ASCII 顺序 | 完整英文名的平均长度 |
| 9 开放地址法散列查找 | 完整股票英文名 | 平均探测次数 |
| 10 链地址法散列查找 | 完整股票英文名 | 平均链内比较次数 |

响应的 `data` 包含 `stage`、`name`、`mode`（`exact` 或 `prefix`）、原始 `query`、`matched`、`asl`（数值）、`aslText`（原程序的小数字符串）、`items`、`total`、`page` 和 `pageSize`。列表项包含完整基本字段、工作档案位置和 `historyCount`。可从列表打开股票详情，按需获取行情。原程序未命中时接口返回 HTTP 200、`matched: false`、空列表和 `null` ASL，仍返回实际执行耗时。该耗时涵盖子进程启动、课程数据读取、索引或查找以及输出，适合查看单次进程执行情况。

### 股票交易统计

页面位于 `/trading`，通过 `?stage=11` 至 `?stage=14` 预选算法，也可用「填入合成样例」快速填写有效条件。API 的 `date` 接受 `YYYY-MM-DD` 或 `YYYYMMDD`，输出日期统一为 `YYYY-MM-DD`。城市名与行业编码按原值精确匹配，候选接口的 `cities` 和 `industryCodes` 来自当前工作档案。

| 关卡 | API 必填条件 | 原程序输入顺序与结果 |
| --- | --- | --- |
| 11 直接插入排序 | `date` | 日期。按成交量升序，等量记录保留工作档案顺序。 |
| 12 快速排序 | `date`、`city` | 日期、完整城市名。按成交量升序，等量记录保留原快速排序的输出顺序。 |
| 13 堆排序 | `industryCode`、`date` | 行业编码、日期。按原始成交量取降序前三名，成交量按原模板取整数，匹配不足三支时返回实际条数。 |
| 14 归并排序 | `industryCode` | 行业编码。汇总所有交易日，按当日总成交量升序排列，等量日期保持原遍历次序。 |

`data` 包含关卡、统计条件 `query`、`mode`（`stock` 或 `daily`）、`order`（`ascending` 或 `descending`）、`kcn`、`rmn`、`items` 和分页信息。每项包含原输出次序 `rank`、日期 `date`、数值成交量 `volume` 与原打印文本 `volumeText`。股票结果还包含 `stock` 档案。堆排序校验原输出列出的六个字段后，从同一工作快照补齐其余档案字段。第 11、12、14 关保留三位小数。无匹配返回 HTTP 200、空列表和两项零计数。分页从 1 开始，`pageSize` 默认 20，最大 100。KCN、RMN 和每页的总条数均对应整次统计。

`metrics.durationMs` 记录进程启动、课程数据读取、排序或汇总及输出的耗时。页面的相对成交量条形以本页最大量值为基准，数值列保留原程序的输出精度。

### 并行计算分析

页面位于 `/parallel`，可用 `?stage=15` 或 `?stage=16` 预选顺序表归约或二叉树前缀和。输入交易编号后选择「运行本机 CPU」，或从实机归档列表选取编号。两关均按原文件次序计算同股同日截至该笔交易的累计值。第 16 关还报告同日输入笔数、补齐叶子数，以及原程序的串行参考时间。

`GET /api/parallel` 要求 `stage`（15 或 16）和 `tradeId`（32 位有符号整数）。`data.mode` 为 `local-cpu`。`result` 包含股数 `volumeShares`、以万分之一美元计的 `turnoverRaw`、换算后的 `turnoverUsd`、`vwapUsd`、`decision` 和前缀笔数。这些股数和金额字段以字符串保存完整整数及小数精度。查无编号时返回 HTTP 200、`found: false`、`result: null`，仍报告读取和筛选耗时。输入范围错误返回 400，累计成交额超过 64 位范围返回 422，缺少数据或 CPU 实验已有任务占用时返回 503。

本机进程总耗时为 `metrics.durationMs`，原程序读取、筛选、求和或树计算均值记录在 `data.timings`，单位为微秒。每次预热 2 轮、正式计算 10 轮。短样例的求和均值可能由原程序记录为 0 µs。每个服务进程同时运行一个 CPU 实验，以控制全量逐笔数据的内存占用。

`GET /api/parallel/evidence` 返回实机归档结果。此分支默认返回空列表。

### 股票知识图谱

页面位于 [/knowledge-graph](http://127.0.0.1:8080/knowledge-graph)，`?stage=17` 至 `?stage=20` 可预选实验。第 19、20 关也可用 URL 编码的 `entity` 指定初始查询。默认打开「样例星桥」的邻接图，「股票推荐」以行业编码 `C40` 作为示例。

| 关卡 | 原程序输入顺序与 Web 结果 |
| --- | --- |
| 17 实体识别 | 规则、文本各一行。一段连续星号逐个匹配汉字。识别结果逐行保留原顺序、重复和重叠项。 |
| 18 关系抽取 | 实体 A、实体 B、文本各一行。每个原三元组对应 `{first,relation,second}`，保留实体内部的空格、连字符和重复结果。 |
| 19 图谱查询 | 原程序从课程文件构建双向邻接表。API 据其 `result.txt` 返回最近一跳的邻接关系，顺序与原输出一致。ECharts 节点可点击，关系明细中的实体可用键盘选择。 |
| 20 股票推荐 | 一行完整实体名称。原程序按顶点顺序返回直接相邻的股票，每只股票按原程序顺序保留属性。页面标出从股票连到该实体的具体三元组。 |

第 17、18 关用单行 UTF-8 JSON 字符串传入各字段，可保留空格和水平制表符。单个规则或实体字段最长 512 字节，文本最长 7,000 字节，HTTP 请求体上限 8,192 字节。`items` 包含匹配项，`total` 为匹配数，原程序的单行未匹配提示由 `nativeMessage` 保留。第 17 关以单行 `无匹配` 表示未命中。若原程序恰好识别出一个同名实体，其文本输出与该提示相同。

实体目录按名称片段查找，顶点 `id` 为实体文件中从 0 起的有效记录序号。同名记录可按编号分别打开。第 19 关用完整名称查询时选择原程序匹配的首个同名顶点，关系筛选使用原程序的下标 0～8。`center: null` 表示查无实体。第 20 关遵循原程序对查询两端 ASCII 空白及开头 UTF-8 BOM 的处理。查无实体返回 `entity: null` 和 `nativeMessage: "Entity not found."`。已知实体没有直接相连的股票时返回该实体与空列表。各条邻接关系及推荐依据均含 `from`、`to` 和 `relation`，推荐的 `attributes` 保留全部打印属性。

图谱的 GET 接口用 `page` 和 `pageSize` 分页，从 1 起，默认每页 12 条，上限 50。图谱画布展示当前页的一阶邻接关系，界面可分页查看完整的邻接列表。合成图谱有 71 个实体和 108 条关系，第 19 关输出 216 条双向弧。翻页或切换关系类型时，查询重新运行第 19 关。推荐每次使用第 20 关的输出。实体目录直接读取合成实体记录。

### AI 智能问答

打开 [AI 智能问答](http://127.0.0.1:8080/ai)。每次提交一个独立的单行 UTF-8 问题，最长 4,096 字节，HTTP 请求体上限 8,192 字节。原程序支持股票属性、条件筛选、计数和相似股票查询。页面显示模型回答或原程序的图谱保底，并可从引用跳转至三元组或股票检索结果。

后端启动时以以下优先级读取一组 `LLM_BASE_URL`、`LLM_API_KEY` 和 `LLM_MODEL`。

1. 启动参数 `--qa-env PATH` 指定的本机配置文件。
2. 如果进程环境中已有任一上述变量，使用进程环境中的这一组值。
3. 项目根目录下的现有 `.env.deepseek`，文件缺失时使用 `.env`。

配置文件支持简单的 `KEY=VALUE` 或 `export KEY=VALUE`，可带单引号、双引号和行尾注释。后端按文本读取配置。变更配置后重启服务。模型地址、密钥和模型名只传给第 21 关子进程。构建和开发启动脚本会从前端进程环境中移除这三项变量，配置状态 API 只返回状态。 [第 21 关已有配置说明](../stages/21_stock_qa/README.md#本地构建与运行)

`GET /api/qa/status` 返回 `configuration`（`ready`、`missing` 或 `invalid`）、`graphReady` 和 `algorithmReady`。`ready` 表示已载入配置。实际模型连接和鉴权在提交问题时由原程序完成。

`POST /api/qa` 返回 `mode`（`model`、`fallback` 或 `no-content`）、原回答 `text`、带引用编号的 `sentences`、证据 `evidence` 以及可选的 `result`。证据三元组使用原程序的 `E` 编号，计数、列表和推荐还会展示 `R1` 匹配股票集合。答案生成失败后，原程序已有图谱证据时返回 HTTP 200 和 `fallback`，并以 `warning` 给出失败原因。语义分析阶段的限流返回 429，网络、鉴权和响应错误返回 502，超时返回 504，配置或图谱缺失、执行文件不可用或问答繁忙返回 503。

进程耗时记录于 `metrics.durationMs`，图谱检索及每次模型调用耗时记录于 `data.timings`，均为毫秒。一个后端进程同时运行一条问答。问答进程默认时限为 125 秒，可用 `--qa-timeout-ms` 调整。语义分析会把问题发给已配置的模型服务，生成答案时会发送第 21 关检索出的证据或结果摘要。

## 算法和工作数据

CMake 直接编译 `stages/` 中第 1～14 关和第 17～21 关的完整本地程序，以及 `huawei-ascend/` 第 15、16 关的原 CPU 入口和配套源文件。昇腾 CPU 目标沿用原 GNU C++98 编译模式，构建使用本机 C++ 工具链。后端工作线程调用 `AlgorithmExecutor`，按固定关卡表选择可执行文件。

第 1～14 关的独立运行目录提供当前工作档案快照、原始行情与 `input.txt`。第 1 关解析 `result.txt` 中的档案和行情。第 2、3 关解析并核对 `result.txt`、`new_stocks.txt`，确认目标、顺序和其他记录符合预期后提交。第 4～14 关读取档案与行情并保留原程序输出的结果和顺序。第 15、16 关直接读取原始 `trades.txt`，在各自临时目录接收交易编号并输出结果 CSV。

第 17、18 关将 JSON 字段原样写入隔离目录的 `input.txt` 并解析 `result.txt`。第 19、20 关以符号链接在各自运行目录提供原始 `entity.txt` 和 `relation.txt`，由原程序以只读方式打开。Web 从第 19 关的弧及第 20 关的股票属性三元组组织查询结果，推荐依据取自属性中目标实体与查询一致的三元组。

第 21 关在隔离目录中以单行 stdin 运行 `gui_stage_21 --data-dir <课程数据目录> --debug`。该目标编译原 `stock_qa` 的入口和配套源码。后端解析 stdout 的回答来源、stderr 的图谱依据及阶段耗时，校验回答中每个引用都能匹配本次诊断输出。API 返回结构化数据和经过映射的错误消息。

执行器用 `posix_spawn` 启动固定的 launcher，再由 launcher 切换运行目录，以独立参数调用 `execv` 执行原程序。`input.txt` 接入子进程 stdin。stdout 和 stderr 通过独立管道汇集，限制输出文件和管道大小，记录实际耗时和退出码。超时后终止进程组并回收子进程。可用后端参数 `--algorithm-timeout-ms` 调整时限。

首次运行从 `demo-data/stocks.txt` 初始化 `gui/runtime/stocks.txt`，已有工作档案会在重启后继续使用。写请求串行执行，输出校验通过后通过同一文件系统中的原子重命名替换工作档案。恢复操作同样写入独立工作档案。`demo-data/detail/`、`demo-data/entity.txt`、`demo-data/relation.txt` 和 `demo-data/trades.txt` 始终作为只读合成数据。图谱查询、推荐和问答始终反映合成数据快照中的股票与关系。

## 依赖版本与许可证

| 依赖 | 锁定版本 | 许可证 |
| --- | --- | --- |
| Mongoose | 7.23 | GPL-2.0-only 或 Cesanta 商业许可。 [发行版](https://github.com/cesanta/mongoose/releases/tag/7.23) |
| nlohmann/json | 3.12.0 | MIT。 [发行版](https://github.com/nlohmann/json/releases/tag/v3.12.0) |
| libcurl | 系统版本 7.85+，本机使用 8.7.1 | curl 许可证（类 MIT/X） |
| React、React DOM | 19.3.1 | MIT |
| Vite / React 插件 | 8.4.0 / 6.3.0 | MIT |
| TypeScript | 5.9.3 | Apache-2.0 |
| Tailwind CSS / Vite 插件 | 4.3.5 | MIT |
| Apache ECharts | 6.1.0 | Apache-2.0 |
| Lucide React | 1.82.0 | ISC |
| Refractor | 5.0.0 | MIT |
| Playwright Test | 1.65.1 | Apache-2.0 |

后端固定版本源码和许可证随 `backend/third_party/` 保存。前端直接依赖版本及递归依赖的完整性校验由 `frontend/package-lock.json` 固定。前端构建会将随应用分发的依赖许可证写入 `frontend/dist/assets/frontend-licenses.txt`。

## 测试与使用范围

从仓库根目录运行。原有关卡回归覆盖第 1～21 关，日志保存到 `gui/build/phase07/course/`。第 15、16 关独立构建并执行 CPU 校验，第 21 关通过原 CTest 运行，完整回归需 CMake 3.24+。若本机有 nlohmann/json 3.12.0 归档，可用 `--json-archive PATH` 提供给原第 21 关 CMake 工程。

```bash
python3 -B gui/scripts/verify-course.py
python3 -B gui/tests/test_production.py
python3 -B gui/tests/test_api.py
python3 -B gui/tests/test_search_api.py
python3 -B gui/tests/test_trading_api.py
python3 -B gui/tests/test_parallel_api.py --course-builds gui/build/phase07/course
python3 -B gui/tests/test_graph_api.py
python3 -B gui/tests/test_qa_api.py
npm --prefix gui/frontend run test:e2e
```

一键启动验收调用 `run.sh production`，完成锁定依赖安装、前后端编译、静态资源、回环访问与凭据隔离检查，随后关闭测试服务。运行验收前停止占用 8080 的手动服务，也可用 `test_production.py --port` 选择空闲端口。Playwright 自行启动后端，使用 `gui/build/playwright/runtime/` 的独立档案，把最终截图写入 `gui/build/screenshots/phase07/`。浏览器可用 `GUI_BACKEND_PORT` 与 `GUI_CHROME_PATH` 指定空闲端口和浏览器可执行文件。

问答 API 和默认 Playwright 回归使用本机 Chat Completions 替身，默认浏览器测试替身端口为 8091，可用 `GUI_QA_STUB_PORT` 覆盖。下列命令分别复现缺失配置和真实服务验收。带 `--live` 或 `GUI_QA_TEST_MODE=live` 的命令需要本机模型配置，每次提交一个合成样例。

```bash
GUI_QA_TEST_MODE=missing npm --prefix gui/frontend run test:e2e -- qa.spec.ts
python3 -B gui/tests/test_qa_api.py --live
GUI_QA_TEST_MODE=live npm --prefix gui/frontend run test:e2e -- qa.spec.ts
```

第 1～14 关的原程序每次都会按课程设计读取当前顺序表及其关联行情。查找和交易统计翻页会重新执行原程序，结果反映当次的工作档案。第 15、16 关每次 CPU 运行读取独立的逐笔成交数据。跨模块验收核对工作档案的修改、删除与恢复，以及图谱、问答的原始快照。
