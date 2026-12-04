# 股票信息管理与智能分析系统

北京林业大学 2026–2027 学年信息学院数据结构 A 课程设计项目，仅供参考

系统以股票基本信息、每日行情、逐笔成交和知识图谱为数据，完成 21 关任务：顺序表、查找、排序、并行计算、知识图谱与问答，并提供在浏览器里运行课程程序、演示算法过程的网页

## 下载

在 [Releases](https://github.com/Fantasy0504/2026-2027-BJFU-Data-Structures-Course-Design/releases/tag/Source-Code) 里下载 `Main` 版本的打包文件

| 附件 | 适合 | 需要准备 |
|---|---|---|
| `StockSystem-Setup-1.1.0.exe` | 只想看演示，Windows 点击安装 | 谷歌浏览器或 Edge |
| `Main.zip` | 查看和运行完整课设代码 | Windows、Python 3.10 以上、支持 C++17 的 g++ |

安装包没有数字签名，系统弹出拦截提示时点“更多信息”再点“仍要运行”

页面上自动生成的 `Source code` 压缩包是仓库文件的快照，不是上面两个附件

## 仓库结构

```
.
├── README.md
└── Submission/          小组各版本的可视化页面
    ├── README.md        放置和提交要求
    ├── Main/            主版本
    └── Branch1/         分支版本
```

各版本相互独立，进入对应文件夹按它自己的说明运行

## 两个版本

| | [Main](Submission/Main/) | [Branch1](Submission/Branch1/) |
|---|---|---|
| 网页 | 单文件原生 HTML、CSS、JavaScript | 动画工作台（HTML、CSS、Canvas），另附 React 工作台 |
| 服务 | Python 标准库 | Python 本机服务，C++ 后端 |
| 数据 | 课程提供的 300 支股票 | 12 支虚构股票的合成数据 |
| 系统 | Windows | Windows、macOS |
| 第 15、16 关 | 网页内 CPU 模拟，附华为昇腾 Notebook | 网页内 CPU 演示，附 CPU 与 NPU 源码 |
| 第 21 关问答 | 本地规则回答，可接大模型 | 原生 C++ 图谱检索，接 DeepSeek |
| 说明 | [README](Submission/Main/README.md) | [README](Submission/Branch1/README.md) |

## 快速开始

### Main

1. 进入 `Submission/Main/`
2. g++ 不在 `C:/msys64/ucrt64/bin/` 时，在 `Backend/config.json` 的 `compiler` 里改成自己的路径
3. 双击 `启动.bat`，浏览器会自动打开页面

第 15、16 关使用的 `Data/raw/华为平台并行计算股票数据/trades.txt`（约 190 MB）用 Git LFS 存放。克隆前先安装 Git LFS，或克隆后在仓库里执行：

```bash
git lfs install
git lfs pull
```

没有拉取时这个文件只有几行指针内容，第 15、16 关无法运行；`Main.zip` 里是完整文件

### Branch1

需要先安装构建依赖并编译 C++ 后端，macOS 和 Windows 的步骤见 [Branch1 的说明](Submission/Branch1/README.md)

随分支提供合成数据，不需要另外准备课程数据

## 课程关卡

| 关卡 | 内容 |
|---|---|
| 1～3 | 股票基本信息的存储、删除、修改 |
| 4～10 | 顺序查找、折半查找、二叉排序树、B 树、字典树、开放地址法、链地址法 |
| 11～14 | 直接插入排序、快速排序、堆排序、归并排序 |
| 15、16 | 顺序表、二叉树并行交易评估（累计 VWAP） |
| 17～20 | 实体识别、关系抽取、邻接表构建知识图谱、股票推荐 |
| 21 | 基于知识图谱和大模型的股票问答 |

## 添加新版本

在 `Submission/` 下新建 `Branch2/`、`Branch3/`……，要求和说明模板见 [Submission 的说明](Submission/README.md)，放好后在其中的页面列表里加一行

## 注意事项

- 仓库中包含课程资料和数据，请勿公开转发
- 不要提交 API key、密码和任何个人信息
- 超过 100 MB 的文件需要用 Git LFS 存放
