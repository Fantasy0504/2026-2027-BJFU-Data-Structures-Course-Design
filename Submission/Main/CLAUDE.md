# 代码可视化运行项目：Claude Code Pro + oJo MCP 全流程工作流

## 一、 核心开发闭环（4 步出图法）

为节省 Claude Pro 的 5 小时动态上下文额度，同时保证前端视觉高级感，严格遵循“先设计定稿，后工程落地”的执行顺序：

### Step 1：需求与单帧视觉定义（Design）

* 针对新的可视化模块（如：*入口模式选择页、调用栈面板、变量内存映射图、数组排序动画、液态玻璃悬浮控制坞*），**必须先用单文件 HTML + 内联 CSS 编写静态高保真原型**。

* 所有样式写在 `<style>` 或内联中，字体引用 Google Fonts，图标使用内联 `<svg>`，禁止引用本地外部资源路径。

### Step 2：零消耗预览与审美微调（Preview Loop）

* 调用 oJo MCP 的 `create_preview_link` 工具生成免费实时预览链接发给用户确认。

* **严格禁令**：在用户明确确认视觉定稿前，**严禁**调用消耗额度的 `generate_image_from_html` 或 `generate_pdf_from_html` 接口，也不要急于改动正式页面。

* 根据用户的反馈迭代修改 HTML 原型，直至光影通透度、点阵密度、排版比例达到定稿标准。

### Step 3：工程化拆解与状态接入（Engineering）

* 确认预览效果定稿后，严格保留原型中的光影层次、材质参数、间距、圆角和字体细节，把它做进展示网页的 `Frontend/index.html`（原生 HTML、CSS、JavaScript）。

* 接入代码执行状态机与丝滑物理过渡动画（用 CSS 过渡和 `requestAnimationFrame` 实现）。

### Step 4：衍生资产沉淀（Assets & Sharing）

* 复用已定稿的 HTML 模板，替换动态变量占位符（如 `{{code}}`、`{{step}}`），按需调用 oJo 的 `create_template` 或正式渲染工具生成分享海报（OG Image）或分析报告 PDF。

## 二、 视觉与审美基准：幻想光影液态玻璃 × 极简编辑点阵美学

核心设计哲学：**保留灵动、通透的“幻想光影与液态玻璃”交互骨架，将其置入“温润纸白 + 衬线标题 + 同心圆点阵 + 超轻极简排版”的高级阅读秩序（*A clear reading order*）之中。**

### 1. 界面骨架与超轻极简排版（Editorial Minimalism）

* **温润纸感基底（Warm Alabaster）**：主背景采用高端纸张般的微暖灰白 `#F9F9F8` 或 `#F5F5F3`（禁用刺眼纯白 `#FFFFFF`）。

* **墨水级高对比与极致降噪**：

  * 主标题、核心大数字与激活点阵采用深墨黑 `#111111`。

  * 副标题、元数据采用中性暖灰 `#737373`。

  * 非激活导航与次要信息大幅降低透明度（`opacity: 0.25 ~ 0.35`），实现零干扰阅读秩序。

* **隐形发丝网格（Ultra-Subtle Hairline Grid）**：模块与数据卡片之间**摒弃厚重实线框与沉重黑影**，仅靠极淡的 `1px` 分割线（`rgba(17, 17, 17, 0.06)`）和精确留白划分区域。

* **比例分配**：主运行区采用克制的左右分栏（代码区 `35%~40%` : 可视化画布 `60%~65%`），支持面板平滑折叠。

### 2. 幻想光影层（Ambient Fantasy Light）

在温润纸白底色之下，植入柔和、克制的**幻想弥散光影**，为上层的液态玻璃提供折射光源，打破纯浅色界面的单调：

* **底层环境光晕（Ambient Orbs）**：在可视化画布底层或当前执行焦点后方，放置超大模糊半径（`filter: blur(80px) ~ blur(120px)`）、极低不透明度（`opacity: 0.18 ~ 0.28`）的柔和光斑（如：*晨雾蓝 `#93C5FD`、珍珠紫 `#D8B4FE`、暖香槟 `#FDE68A`* 交织）。

* **动态追光（Interactive Spotlight）**：当代码单步执行或鼠标在画布移动时，光晕随当前活跃节点或指针产生极其柔和的位移与呼吸明暗变化，让“液态玻璃”真正折射出流动的幻想色彩。

### 3. 亮面液态玻璃交互框架（Light-Mode Liquid Glass）

悬浮控制坞（Dock）、关键数据浮窗、当前执行代码高亮胶囊采用通透的**亮面液态玻璃材质**，如水滴般浮于纸面与幻想光晕之上：

1. **高饱和背景模糊**：`backdrop-filter: blur(24px) saturate(180%); -webkit-backdrop-filter: blur(24px) saturate(180%);`

2. **乳白晶透渐变基底**：`background: linear-gradient(135deg, rgba(255, 255, 255, 0.82) 0%, rgba(255, 255, 255, 0.48) 100%);`

3. **边缘高光折射（Specular Highlight）**：使用极细边缘 `1px solid rgba(255, 255, 255, 0.85)` 搭配内层微高光 `inset 0 1px 1px 0 rgba(255, 255, 255, 0.95), inset 0 -1px 1px 0 rgba(17, 17, 17, 0.04)`。

4. **空气感弥散投影**：外层搭配低对比度柔影 `0 12px 32px -8px rgba(17, 17, 17, 0.07)`，绝不使用生硬深灰阴影。

### 4. 同心圆点阵可视化语言（Dot-Matrix Visualization）

将点阵几何艺术作为代码执行状态的核心视觉符号：

* **微点阵坐标画布**：可视化区域带有极细腻的微点阵网格（`radial-gradient(rgba(17, 17, 17, 0.09) 1px, transparent 1px)`，间距 `16px` 或 `20px`）。

* **同心圆点阵进度与状态环（Concentric Dot Ring）**：算法执行进度、循环迭代次数、调用栈深度优先采用**同心圆点阵矩阵**呈现——通过**圆点直径缩放（Scale `0.3` → `1.0`）与不透明度变化**表达进度推进，当前执行步对应的点阵圆点放大为深墨黑 `#111111`（可辅以微弱彩色光晕）。

### 5. 排版与字体体系（编辑感混排）

* **主标题（Editorial Serif）**：页面标题、模块大标题（如 *Execution Flow / Select an Execution Mode*）使用优雅衬线体 `'Instrument Serif', 'Newsreader', 'Playfair Display', Georgia, serif`，字重 `400~500`，营造数字出版物的高级感。

* **超大指标与正文（Clean Sans）**：辅助说明、步数进度大数字（如 `22%`）使用 `'Inter', 'Geist', -apple-system, sans-serif`，大数字开启紧字距（`letter-spacing: -0.03em`）。

* **代码与等宽数据（Monospace）**：代码块、内存地址、变量值统一使用 `'JetBrains Mono', 'Geist Mono', monospace`，必须开启 `font-variant-numeric: tabular-nums` 防止数字变化时左右抖动。

* **网格间距**：严格遵循 `4px / 8px` 基准倍数（`8, 12, 16, 24, 32, 48px`）。

### 6. 色彩与状态点缀（90% 纸白墨黑 + 10% 幻想状态色）

* **未执行 / 休眠态**：极浅墨点阵 `rgba(17, 17, 17, 0.18)`

* **当前执行 / 指针激活（Active）**：高对比深墨黑 `#111111` 搭配底层幻想蓝紫光晕（`#6366F1` / `#3B82F6`）

* **对比 / 判断中（Comparing）**：暖琥珀 `#D97706`

* **完成 / 通过（Done）**：森林绿 `#059669`

* **异常 / 报错（Error）**：朱砂红 `#DC2626`

### 7. 丝滑交互与物理动画规范（Motion & Micro-interactions）

* **弹簧物理曲线（Spring Physics）**：所有点阵缩放、光晕追随、元素位移、数组交换、指针滑动**禁止使用线性（linear）或生硬的默认 ease**。

  * 弹簧动画基准参数：`type: "spring", stiffness: 380, damping: 30, mass: 0.8`。

  * 纯 CSS 过渡基准曲线：`cubic-bezier(0.22, 1, 0.36, 1)`。

* **共享元素变形（Shared Layout Transition）**：代码当前执行行的液态玻璃高亮条、底部悬浮导航栏激活态、数组指针游标在切换位置时，必须连续平滑滑行。

* **交互微反馈**：悬浮控制坞按钮在 `hover` 时有轻微浮起与玻璃高光增强，`active` 按下时微缩回弹（`scale(0.95)`）。

## 三、 入口选择页与 Unsplash 每日极简光影背景规范

### 1. 入口模式选择页（Entry Selection View）

* **画廊式单屏构图（100vh）**：顶部极简导航（左：衬线产品标识，右：`Recent Sessions` 与 `⌘ K` 快捷键胶囊）；中部为 `48px~56px` 衬线主标题 + 2~3 张**液态玻璃模式选择卡片**；底部为悬浮快速启动胶囊（支持直接粘贴代码或点选预设算法直达运行画布）。

* **卡片点阵交互与专注降噪**：每张卡片内置定制 SVG 同心圆点阵图腾，Hover 时触发由内向外的点阵缩放波纹并浮现底层幻想光晕，同时其余未悬停卡片平滑降至 `opacity: 0.55`。

* **无缝页面转场**：点击卡片进入主画布时，将卡片平滑展开为主画布容器，避免生硬跳转。

### 2. Unsplash 每日极简光影背景（Editorial Daily Backdrop）

* **适用范围与降级策略**：仅挂载于**入口模式选择页**最底层背景（进入主代码运行画布后隐藏以保证阅读专注度）；接口不可用或无密钥时静默降级为纯温润纸白 `#F9F9F8` + 微点阵。

* **接口筛选与每日缓存**：请求 Unsplash `/photos/random`，固定锁定极简浅色光影关键词 `query=minimal,white architecture,light shadow,paper texture&orientation=landscape&content_filter=high`，按自然日 `YYYY-MM-DD` 存入 `localStorage` 避免重复消耗额度，并按官方规范触发 `download_location` 统计。

* **三明治视觉降噪公式（严禁破坏纸白阅读秩序）**：

  1. **底层摄影层**：应用 `filter: grayscale(100%) contrast(1.05)` 转为纯净黑白灰，透明度严格控制在 `opacity: 0.12 ~ 0.16`，混合模式设为 `mix-blend-mode: multiply`，加载完成时执行 `1.2s` 平滑淡入。

  2. **中央呼吸遮罩层**：上方覆盖径向渐变 `radial-gradient(circle at 50% 45%, rgba(249, 249, 248, 0.92) 0%, rgba(249, 249, 248, 0.68) 100%)`，确保屏幕中央的衬线标题、同心圆点阵与液态玻璃卡片拥有极高的阅读对比度。

  3. **合规极简署名**：在入口页左下角以 `11px`、低透明度（`opacity: 0.35`，Hover 时升至 `0.75`）展示 `Light study by [Photographer] / Unsplash`（需保留 UTM 来源参数）。

## 四、 常用指令模板（直接复制发送给 Claude Code）

* **启动入口页或新模块设计：**

  > “参考 `CLAUDE.md` 中‘幻想光影液态玻璃 × 极简编辑点阵美学’及‘入口选择页与 Unsplash 每日极简光影背景’的规范，先用单文件 HTML + 内联 CSS 编写【模块名称】的高保真原型，调用 oJo 的 `create_preview_link` 生成免费预览链接发我确认，先不要改正式页面，也不要调用消耗额度的出图接口。”

* **定稿转工程代码：**

  > “这版 oJo 预览效果确认定稿。请严格保留它的温润纸白基底、幻想弥散光晕、亮面液态玻璃质感、衬线标题混排和同心圆点阵细节，把它做进 `index.html`，并为状态切换加上弹簧动画。”

## 五、 模型选型、推理强度与 Pro 额度调度策略

为最大化利用 **Claude Pro** 的 5 小时动态额度窗口，严格按开发阶段切换模型与推理强度（Effort）：

| 开发阶段 | 推荐模型 (`/model`) | 推理强度 (`/effort`) | 适用任务与原因 | 
| ----- | ----- | ----- | ----- | 
| **阶段 A：视觉原型与 oJo 预览** | **`sonnet` (Sonnet 5.5)** | **`medium`** | 审美极佳、出图极快，处理衬线排版、幻想光晕、点阵画布与亮面液态玻璃效果性价比最高，额度消耗仅为 Opus 一半。 | 
| **阶段 B：核心执行引擎与算法** | **`opus` (Opus 5.5)** | **`high`** | 编写代码解析器（AST）、执行步进快照状态机、多面板同步逻辑，严谨度最高。 | 
| **阶段 C：做进网页与动效** | **`sonnet` (Sonnet 5.5)** | **`medium` / `low`** | 按定稿 HTML 做进 `index.html`，按图施工省时省额度。 | 

### Pro 账号防限流黄金法则

1. **禁止常驻 `max` 推理强度**：日常锁定 `medium`，仅在解决极复杂状态同步或动画竞态 Bug 时，在提问句末加上单次触发词 **`ultrathink`**。

2. **勤用 `/clear` 释放上下文**：每当一个模块经 oJo 预览定稿并重构写入代码库后，输入 `/clear` 开启新对话（规范已固化在 `CLAUDE.md` 中会自动加载），防止超长上下文快速耗尽 5 小时额度。

## 六、 课设协作规范（原 AGENTS.md）

本节适用于整个仓库。Fantasy负责数据结构课程本身；Agent负责展示网页。目录说明见 `README.md`。

### 实际结构

| 范围 | 负责人 | 内容 |
|---|---|---|
| Code/ | Fantasy | 各关课设程序、平台输入输出和课程数据 |
| Huawei-Ascend/ | Fantasy | 华为昇腾实验的 Notebook、源码和运行结果 |
| Frontend/ | Agent | 前端：原生 HTML、CSS、JavaScript，单文件 `index.html`；`vendor/` 是手势识别库 |
| Backend/ | Agent | 后端：`serve.py`（Python 标准库本地服务）、`config.json`、`web_tasks/`（第 15、16 关 CPU 模拟版） |
| Testcases/ | Agent | 各关回归测试 |
| docs/ | Agent | 人机分工、前后端生成过程 |

前端和后端沿用 `index.html` 和 `serve.py`，不另写 React 或 FastAPI。

### 接入课程程序

1. 先阅读关卡入口和样例，确认输入格式、输出格式、下标起点和字段单位。课程源码保持只读，修改前先征得同意，并保持原有代码风格。
2. 网页通过 `serve.py` 编译运行 `Code/` 里的程序，用 `input.txt` 和 `result.txt` 交换数据。运行在系统临时目录里进行，不改课程数据。
3. 某项课程能力尚未实现时，向 Fantasy 说明缺少的结果及对应关卡。

### 结果与动画

- 页面展示课设程序输出的查找结果、ASL、KCN、RMN 和 VWAP。
- 过程动画由网页按同一算法推算，结束时和 `result.txt` 核对，不一致要提示。
- 华为实验结果标明运行平台；CPU 模拟的结果不能标成实测。

### 联调与交付

- 用同一输入核对课设程序和网页的输出，修改课程程序后运行 `python Testcases/run_cases.py`。
- 接口变更同步更新 `Backend/接口说明.md`；启动方式或目录变化时更新 `README.md`。
- 目录改名后检查 `启动.bat`、`Backend/config.json`、`Backend/serve.py` 和 `Testcases/run_cases.py` 里的路径。
- 删除文件和对外发布前先征得同意。
- 交付时说明改动文件和已验证的内容。
