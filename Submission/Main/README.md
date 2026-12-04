# 股票信息管理与智能分析系统（数据结构课程设计）

以 300 支股票的基本信息和每日行情为数据，完成 21 关任务：顺序表、查找、排序、并行计算、知识图谱和问答，并配有一个可以运行课设程序、演示算法过程的展示网页

协作规范见 [CLAUDE.md](CLAUDE.md) 第六节

## 目录

| 目录或文件 | 内容 |
|---|---|
| `启动.bat` | 双击启动展示网页 |
| `Frontend/` | 前端：`index.html`（原生 HTML、CSS、JavaScript）和手势识别用的 `vendor/` |
| `Backend/` | 后端：`serve.py`（Python 标准库）、`config.json`、`web_tasks/`（第 15、16 关的网页版程序）、`接口说明.md` |
| `Code/` | 第 1～14、17～20 关的课设程序和股票数据，网页和测试脚本使用这里的程序 |
| `Testcases/` | `cases/` 各关的输入和期望输出，`run_cases.py` 比对脚本 |
| `Huawei-Ascend/` | 第 15、16 关的华为平台实验：Notebook、源码、第 15 关的运行结果 |
| `Data/` | 原始数据，说明见 `Data/README.md` |
| `docs/` | [人机分工](docs/分工.md)、[前后端生成过程](docs/前后端生成.md) |
| `文档/` | 任务书、指导书和老师提供的资料 |
| `课程设计问题总结.docx` | 课设问题总结 |
| `课设代码.zip` | 打包好的课设代码 |

## 环境

Windows，Python 3.10 或以上，支持 C++17 的 g++，浏览器建议使用谷歌浏览器

不需要安装其他 Python 库

## 运行网页

1. g++ 不在 `C:/msys64/ucrt64/bin/` 时，在 `Backend/config.json` 的 `compiler` 里改成自己的路径
2. 双击 `启动.bat`，浏览器会自动打开页面
3. 演示时不要关闭命令行窗口

课设程序的位置由 `Backend/config.json` 的 `tasks_dir` 指定，默认是 `../Code`

问答功能需要在 `Backend/.env` 里填自己的 API key，不填则使用本地回答

## 单独编译某一关

在 PowerShell 中，以第 11 关为例：

```powershell
cd Code
g++ -std=c++17 -O1 -finput-charset=UTF-8 -fexec-charset=UTF-8 -o task11.exe task11_基于直接插入排序的股票成交量统计.cpp
"20251022" | Set-Content -Encoding ascii input.txt
.\task11.exe
```

程序读取 `input.txt`，结果写入 `result.txt`

## 比对测试

在仓库根目录运行：

```powershell
python Testcases\run_cases.py
```

只跑某几关：

```powershell
python Testcases\run_cases.py 11 14
```

比对时忽略行尾空白和包含“耗时”的行；第 21 关是问答，不参与比对

## 关卡

| 关 | 内容 | 程序 |
|---|---|---|
| 1～3 | 股票基本信息的存储、删除、修改 | `Code/` |
| 4～10 | 顺序、折半、二叉排序树、B 树、字典树、开放地址法、链地址法查找 | `Code/` |
| 11～14 | 直接插入、快速、堆、归并排序 | `Code/` |
| 15、16 | 顺序表、二叉树并行交易评估 | `Huawei-Ascend/`，网页版在 `Backend/web_tasks/` |
| 17～20 | 实体识别、关系抽取、邻接表构建、股票推荐 | `Code/` |
| 21 | 基于大模型的股票问答（选做） | `Backend/serve.py` |

第 15、16 关的网页版程序是在 CPU 上模拟华为平台的核函数，实验结果以 `Huawei-Ascend/` 为准

## 提交仓库时

`.gitignore` 已经忽略压缩包、可执行文件、`.env`、老师给的代码数据包和 `trades.txt`

`Data/raw/华为平台并行计算股票数据/trades.txt` 约 190 MB，超过 GitHub 单文件上限；克隆仓库后运行第 15、16 关需要自己放入这个文件
