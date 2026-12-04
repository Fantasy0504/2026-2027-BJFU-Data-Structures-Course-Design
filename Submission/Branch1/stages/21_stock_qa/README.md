# 课程第 21 关 · 基于大模型的股票问答

第 21 关提供独立控制台入口，并在图谱上支持组合过滤、股票数量统计和基于共享属性的两跳推荐。

## 本地构建与运行

从项目根目录使用 `demo-data/` 中的实体和关系文件。

```bash
cmake -S stages/21_stock_qa -B build/level21 -DCMAKE_BUILD_TYPE=Release
cmake --build build/level21 --parallel
ctest --test-dir build/level21 --output-on-failure
```

需要支持 C++17 的编译器、CMake 3.24+ 和 libcurl 7.85+ 的开发库。CMake 优先使用已安装的 nlohmann/json 3.11.3 或兼容的新版本，否则下载并校验官方 v3.12.0 发布包。离线构建时可以用 `-DLEVEL21_JSON_ARCHIVE=/绝对路径/json.tar.xz` 指定已取得的同一发布包。Python 3 用于本地 HTTP 测试。 [nlohmann/json 官方发布包与 SHA-256](https://github.com/nlohmann/json/releases/tag/v3.12.0)

首次配置时，在仓库根目录执行 `cp -n .env.example .env`，按服务商提供的信息填写下表中的变量。已有项目 Git 忽略规则覆盖 `.env`、`.env.*`，并保留 `.env.example`。

| 变量 | 填写方式 |
| --- | --- |
| `LLM_BASE_URL` | Chat Completions API 的基础路径，例如 `https://api.example.com/v1`，程序自动拼接 `/chat/completions` |
| `LLM_API_KEY` | 服务商签发的密钥，在本机配置 |
| `LLM_MODEL` | 服务商支持的模型 ID |

使用商汤日日新开放平台的 DeepSeek V4.1 Flash 时，`LLM_BASE_URL=https://token.sensenova.cn/v1`，`LLM_MODEL=deepseek-flash`。从日日新控制台的 API Keys 页面获取密钥，并在本地填写 `LLM_API_KEY`。 [日日新开放平台接口文档](https://platform.sensenova.cn/docs)

使用 DeepSeek 官方 API 时，`LLM_BASE_URL=https://api.deepseek.com`，`LLM_MODEL=deepseek-flash`，该 ID 对应 DeepSeek-V4.1-Flash-1017。可以把这三个变量配置在项目根目录的本地 `.env.deepseek`，其中 `LLM_API_KEY` 填写 DeepSeek 官方开放平台生成的密钥。启动时将下面两处 `.env` 换成 `.env.deepseek`。客户端在此官方地址启用 JSON 模式、关闭思考模式并将采样温度设为 0。 [DeepSeek 接入文档](https://api-docs.deepseek.com/zh-cn/) · [对话接口](https://api-docs.deepseek.com/zh-cn/api/create-chat-completion/) · [DeepSeek API Keys](https://platform.deepseek.com/api_keys)

```bash
chmod 600 .env
set -a
. ./.env
set +a
build/level21/stock_qa --data-dir demo-data --debug
```

每行输入一个问题，使用 `exit` 退出。默认从当前目录的 `data/` 读图。正常回答走标准输出，调试信息及语义分析错误走标准错误。调试模式显示顶点和弧统计、类型校验后的计划与实体、命中股票和证据、检索耗时及每次模型调用耗时。

## 系统架构与证据校验

```mermaid
flowchart LR
    A[控制台问题] --> B[模型输出结构化计划]
    B --> C[C++ 验证计划并检索邻接表]
    C --> D[模型依据证据组织中文回答]
    D --> E[C++ 核对句子和证据编号]
    E --> F[输出回答]
```

| 模块 | 职责 |
| --- | --- |
| `main.cpp` | 命令行选项、循环读取、回答与错误输出 |
| `graph.h/.cpp` | 图谱文件解析、链式邻接表、实体联合索引与证据定位 |
| `query.h/.cpp` | 模型查询计划校验、属性查询、集合求交与两跳推荐 |
| `qa.h/.cpp` | 两阶段编排、证据组装、回答验证、异常保底和调试信息 |
| `llm_client.h/.cpp`、`json_util.h` | 可替换的 `LLMClient`、libcurl 传输、JSON 边界及结构检查 |

语义分析请求只包含当前问题和固定查询规则。计划的意图限定为 `attributes`、`list`、`count`、`recommend` 和 `out_of_scope`。C++ 检查字段、JSON 类型、关系、实体类型和实际存在性，并要求计划使用的实体能在问题中通过原名或已登记的别名定位。明确的实时行情、涨停、股东及编造请求可在本地判定为越界。多条件按 AND 求交。未指定层级的「同行业」采用行业大类，「同地区」采用城市，直辖市在明确询问省级归属时用省份。

每条原始三元组按读入顺序获得唯一的 `E` 编号，正反弧共用编号。属性回答的每一句引用一条实际三元组，C++ 核对证据编号、句式、实体和属性值。列表、统计和推荐使用本次查询的 `R1`，生成上下文包含计算结果和最多八条相关三元组。C++ 保存每支股票的完整证据链，并填入名单和数量。模型通过校验的措辞和句序保留在回答中。

仅缺少相关证据或越界时，标准输出为 `知识图谱中无相关内容`。模型空响应或 JSON、证据校验失败时，该阶段最多重试一次。分析阶段失败会单独报错。生成阶段失败且图谱证据齐全时，以 `【图谱保底｜原因】` 标记由验证证据构造的回答。通过模型结果校验的回答标记为 `【模型生成】`。

libcurl 使用 5 秒连接超时、30 秒总请求超时，分别处理 401/403、429、5xx、超时及其他传输失败。外部地址使用 HTTPS 并验证证书和主机名，本地兼容服务可使用回环 HTTP。API Key 用于请求认证头，服务端原始响应和请求头不进入调试日志。 [libcurl 证书验证](https://curl.se/libcurl/c/CURLOPT_SSL_VERIFYPEER.html)

## 数据结构与复杂度

- **建图**。沿用 `ArcNode`、`VNode`、`ALGraph` 的结构和双向头插方式。顶点按实体文件行序加入，`std::deque` 持有弧结点并保证追加时指针有效。关系表给出每种关系的尾实体类型，联合哈希索引以类型和名称定位端点，因此「房地产业」可分别作为行业大类和行业二级类。弧与索引随图对象析构释放。
- **属性与过滤**。属性查询扫描指定股票的出弧，按关系、尾顶点去重，并要求每个查询属性都有证据。过滤从各条件实体的反向弧取得股票集合，合并有序集合得到交集并保留每个条件的证据。列表按照实体文件顶点顺序输出，统计取集合大小。
- **两跳推荐**。从种子股票沿指定关系找到共享实体，再沿相同关系的反向弧取得其它股票。每个共享关系需要两条三元组提供路径证据。多个共享属性或额外过滤条件按集合求交。

记 `B` 为文件字节数，`V` 为顶点数，`T` 为三元组数，`S` 为股票数，`d` 为被查询股票的度数。以下采用哈希查找的平均复杂度，忽略模型请求耗时和打印正文的字节处理。

| 操作 | 时间复杂度 | 空间复杂度 |
| --- | --- | --- |
| 图谱构建 | 课程数据的关系标记位置唯一时为 `O(B + V + T)` | `O(B + V + T)`，包括实体文本、索引和 `2T` 条弧 |
| 属性查询 | `O(d log(d+1))` | `O(d)` |
| 列表和条件统计 | `O(Σdᵢ log(S+1) + kS)`，`dᵢ` 为第 `i` 个条件顶点的度数，`k` 为条件数 | `O(kS)`，含每支股票的条件证据 |
| 全图股票统计 | `O(S)`，保留本次结果的股票集合 | `O(S)` |
| 两跳推荐 | `O(rd + P log(S+1) + rS)`，`r` 为共享关系数，`P` 为扫描的第二跳弧数，额外过滤开销见上 | `O(rS + d)`，额外过滤需要其条件证据空间 |

## 验证

按本页的构建命令运行 CTest。单元测试覆盖图谱解析、属性和组合查询、推荐、模型输出校验和错误保底。回环 HTTP 测试使用本机替身。合成图谱包含 12 支股票、71 个实体和 108 条三元组。
