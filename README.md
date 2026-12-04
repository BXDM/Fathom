# Fathom

本地磁盘空间分析器：C++20 扫描引擎 + 浏览器界面，交付物是单个 `Fathom.exe`（约 4 MB，只依赖系统 DLL）。
双击后在 `127.0.0.1` 随机端口启动本地服务并打开默认浏览器；完全离线运行，不需要安装。

## 功能（v0.2）

视觉规范与布局取舍见 `design/prototype.html`（单文件可交互原型，令牌与正式实现一致）。

- **顶栏**：扫描目标、扫描、一级视图切换、容量条（按顶层目录分段）、主题、导出。没有 KPI 卡片；文件数、目录数、耗时、引擎在底部状态栏。
- **扫描进度带**：只在扫描期间出现，含实时吞吐量（SciChart）、进度、预计剩余时间、取消。
- **空间浏览**：目录树（虚拟列表、可筛选、可调宽）| Treemap（按 用途 / 扩展名 / 年龄 着色）+ 列表（此目录内容 / 最大文件 / 搜索，可拖动高度）| 检查器（容量、属性、**用途与分类依据**、操作）。
- **空间分析**：范围 = 当前 Treemap 根目录。用途分类、文件年龄、大小分布（SciChart）、容量排行（合并单链目录）；单击任意一项 → 筛选结果 → 可跳回 Treemap 并切换到对应着色。
- **空间变化**：快照与差异对比，计划于 v0.2 后续版本提供（当前为空状态页）。
- 右键菜单、复制路径、在资源管理器中显示、CSV 导出、浅色/深色主题。

不做：删除文件、垃圾清理、重复文件、定时扫描、广告、登录、云同步。

## 用途分类引擎（`src/core/classify.*`）

- 用途：个人数据、开发依赖、构建产物、应用程序、系统、缓存/临时、AI 模型、虚拟磁盘/镜像、其他数据、未分类。
  **只描述用途，从不判定为垃圾文件**；没有规则命中的文件归为“未分类”。
- 规则：`目录名 | 路径前缀 | 扩展名 | 文件名通配`，`|` 分隔多个候选，路径前缀相对卷根、支持 `%USER%`/`*`，不区分大小写。
- 优先级：自定义 > 内置；同一来源内 文件级（扩展名/通配）> 目录级（继承最近的命中祖先）。目录本身无规则时按内容中占比最大的用途显示（标注为“推断”）。
- 可追溯：每个节点记录命中的规则与命中位置，`/api/explain` 返回，检查器展示，可一键定位到命中目录。
- 可自定义：界面“规则”抽屉增删改，保存前可预览命中量；保存后只做一次 O(N) 重新分类、不重扫。自定义规则存于 `%LOCALAPPDATA%\Fathom\rules.json`。
- 实测：C 盘 83 万节点分类 62 ms，重新分类（含保存）48 ms，`/api/analysis` 8 ms。

新增接口：`GET /api/analysis?root=`、`GET /api/explain?id=`、`GET/PUT /api/rules`、`POST /api/rules/preview`；
`/api/treemap`、`/api/children`、`/api/files` 增加 `cat`/`age` 字段，`/api/files` 增加 `cat=`、`age=`、`sizeBucket=` 筛选。

## 构建（Windows，本机）

工具链放在用户目录，不装系统：

- `~/.local/opt/llvm-mingw-*`（llvm-mingw 便携版）
- `~/.local/bin/cmake`、`ninja`
- `~/.local/opt/node`（Node.js LTS 便携版）

```bash
./build.sh            # 前端 + Release → build/win-release/Fathom.exe
./build.sh test       # 核心逻辑单测（MFT 记录解析、runlist、树聚合、查询、CSV）
./build.sh web        # 只构建前端并生成内嵌资源
./build.sh exe        # 只编译 C++
./build.sh dev        # 后端固定 7878 端口 + Vite 热更新（http://localhost:5173）
```

命令行：`Fathom.exe [--port N] [--token T] [--no-browser] [--idle-exit 秒]`。

## Linux 版（`./build.sh linux`）

同一套核心与前端，在 Linux 上用系统 g++ 原生编译成单文件 `build/linux-release/fathom`（约 3 MB，前端用 `.incbin` 嵌入）。

- 只有 Generic 扫描：`openat` + `fstatat` 多线程遍历，实际占用取 `st_blocks × 512`；不跟随符号链接，**不跨文件系统**（同 `du -x`，其他挂载点显示但不进入）；多链接文件按 (dev, inode) 只计一次。
- 卷列表来自 `/proc/self/mountinfo`（只列真实文件系统），容量用 `statvfs`。
- 内置规则另有一套 Linux 路径（`/usr`、`/var/cache`、`~/.cache/huggingface`、`~/.local/share/Trash`、中文家目录名等），文件级规则两边共用。
- 没有资源管理器：界面根据 `/api/summary` 的 `platform` 隐藏“在资源管理器中显示”。
- 命令行：`fathom [--port N] [--token T] [--idle-exit 秒]`，令牌也可用环境变量 `FATHOM_TOKEN`；默认不自动退出、不开浏览器。数据目录 `$FATHOM_DATA`，默认 `~/.local/share/Fathom`。
- 前端全部用相对路径（Vite `base: "./"`），可以挂在反向代理的子路径下；代理需把 `Host` 改成 `127.0.0.1:端口`、去掉 `Origin`，并补上 `X-Fathom-Token`。MKit 的 `/fathom/` 就是这样接的。

## 原生 exFAT 扫描（Linux）

**瓶颈定位**（Linux 6.8，perf）：扫描 PSSD（exFAT，512 KB 簇，32 万文件 / 4.5 万目录）时 97.7% 的 CPU 在 `exfat_iget`。
驱动每返回一个目录项都要在内存 inode 表里查一次，而这张表只有 256 个哈希桶（`EXFAT_HASH_BITS 8`），桶内是链表线性查找；
卷上被访问过的文件越多（包括之前的扫描），每次查找越慢，同一次扫描里也越扫越慢。该路径还持有卷级锁，多线程无效。
目录里的已删除项、簇大小、预读都不是主因。

**做法**：只读打开块设备，直接解析引导扇区、FAT（一次读入内存）和目录簇（相邻簇合并读取，读到 0x00 结束项即停），
不经过 VFS、不产生 inode。权限不足、不是 exFAT、簇链异常、读盘失败、根一级与内核 readdir 不一致时自动回退 POSIX 扫描。
需要对该分区的读权限：长期用 `sudo bash tools/exfat-udev.sh install <分区 UUID> <磁盘序列号> [用户]`（udev 规则，每次插上给该用户加只读 ACL，
同时匹配文件系统类型、分区 UUID 与磁盘序列号；`uninstall` 撤销）；临时用 `tools/exfat-acl.sh`。

冷缓存的剩余时间已经等于该盘的 4 KB 随机读能力（每个目录在盘上各占一处，至少要读一次），CPU 不是瓶颈；继续优化只能靠少读，即扫描缓存。

**实测**（PSSD，`tools/exfat_check`，冷缓存 = 对块设备 `POSIX_FADV_DONTNEED`）：

| 方式 | 耗时 | CPU（user + sys） | 峰值内存 | 读盘量 |
|---|---|---|---|---|
| POSIX（8 线程，main） | 54–109 s（随内核 inode 缓存增长变慢） | 约 180 s | 35 MB | — |
| 原生，冷缓存（首读 32 KB、8 线程） | 4.6 s | 2.0 s | 56 MB | 1.4 GB / 4.5 万次 |
| 原生，冷缓存（首读 4 KB、128 线程，默认） | 2.1 s | 1.7 s | 73 MB | 0.22 GB / 4.7 万次 |
| 原生，热缓存 | 0.14 s | 0.65 s | 74 MB | 同上（页缓存命中） |
| 参照：PSSD 裸设备 4.5 万次 4 KB 随机读 | 2.4 s（约 1.9 万次/秒） | — | — | — |
| Fathom 端到端（扫描 + 建树 + 分类） | 0.67 s | — | — | — |

正确性：PSSD 上原生与 POSIX 的 369,123 项（路径、类型、逻辑大小、实际占用、修改时间）逐项完全一致（`tools/exfat_compare.py`）；
离线镜像（512 KB / 4 KB 簇，Unicode 与长文件名、大目录、碎片目录、已删除项、空目录、未写满的大文件）同样一致；
损坏注入（簇链成环、起始簇越界、目录项集合损坏）与 300 轮随机改写目录簇：无崩溃、无挂起，异常时回退。

## 架构

| 位置 | 职责 |
|---|---|
| `src/scan/ntfs_parse.*` | FILE 记录 fixup、属性解析、runlist 解码（平台无关，有单测） |
| `src/scan/ntfs_mft.cpp` | 读 `\\.\C:`，按 $MFT 簇映射 8 MB 分块顺序读取，线程池并行解析，重建父子关系 |
| `src/scan/generic.cpp` | `FindFirstFileExW` 多线程遍历；不跟随重解析点 |
| `src/scan/wire.*`、`src/app/elevate.*` | 提权 worker ↔ 服务进程的命名管道协议 |
| `src/core/tree.*` | SoA 连续数组 + 字符串池 + CSR 子节点 + 前序区间；O(N) 自底向上聚合 |
| `src/core/query.*` | 子节点、树图、文件排行/筛选/搜索、类型统计、CSV（均输出 JSON） |
| `src/server/http.cpp` | cpp-httplib：REST + SSE，安全校验，内嵌静态资源 |
| `web/` | React + TypeScript + Ant Design + SciChart.js（Vite 构建，gzip 后以 RCDATA 嵌入 EXE） |

### 容量口径

- **实际占用**：NTFS 下取未命名 `$DATA` 的分配大小；压缩/稀疏文件取 compressed size；命名流（ADS，含 WOF 压缩数据）与目录索引（`$INDEX_ALLOCATION`）计入；MFT 内常驻的小文件记 0。
- **硬链接**：同一文件的多个名字都显示，容量只在第一个名字上计一次。
- **重解析点**：MFT 模式按父引用建树，不会重复计算；Generic 模式不进入 junction/symlink。
- Generic 模式的实际占用按簇大小估算（压缩/稀疏文件调用 `GetCompressedFileSizeW`）。

### 权限隔离

Web 服务以普通权限运行。扫描 NTFS 卷时以 `runas` 启动 `Fathom.exe --scan-worker C: \\.\pipe\Fathom-<随机>`（UAC 一次），
worker 只读卷并把记录写回管道；服务端校验管道客户端 PID 等于自己启动的进程。拒绝 UAC 时自动改用 Generic 扫描并提示。

### 本地服务安全

- 只监听 `127.0.0.1`；启动时生成 256 位随机令牌，`/api/*` 必须带 `X-Fathom-Token`（SSE 与 CSV 下载用 `?t=`）。
- 校验 `Host`（只接受 `127.0.0.1:端口` / `localhost:端口`）与 `Origin`（如有，必须同源），防 DNS rebinding 与跨站请求。
- 前端启动后立即把令牌从地址栏移到 sessionStorage。
- 浏览器全部断开 60 秒后进程自动退出；再次双击会复用已运行的实例。

## 图表选型与 Treemap 评估结论

除 Treemap 外的图表全部使用 **SciChart.js v6 Community Edition**（个人非商业自用，保留官方水印）：

| 组件 | 实现 |
|---|---|
| HBarChart（用途分类） | `FastColumnRenderableSeries` 横向条形 + 调色板 + 数据标签；分类标签为 HTML 列 |
| VBarChart（文件年龄 / 大小分布） | 柱 + 数据标签，大小分布另加 `FastLineRenderableSeries`（第二 Y 轴，文件数）；X 轴标签为 HTML |
| ScanPerformanceChart | `FastMountainRenderableSeries` + FIFO `XyDataSeries`，数据来自 SSE，只在扫描期间显示 |
| TreemapChart | 自研 squarified 布局 + Canvas 2D（底图层 + 悬停/选中叠加层），扁平、1px 缝隙、三种着色 |
| 容量条 | 纯 CSS 分段条（无需图表库） |

**Treemap 为什么没有用 SciChart**（按计划先评估 SciChart，再决定）：

1. SciChart.js v6 没有原生的层级 Treemap，只能用 `FastRectangleRenderableSeries` 画矩形，布局、嵌套、命中测试仍需自己实现；
2. WebGL 原生文字使用内置的 Arimo 字体，不含中文字形，矩形内无法显示中文文件名；
3. 数据标签不支持目录标题栏和按矩形宽度裁剪文字。

因此 Treemap 使用自研渲染，但颜色、字体、Tooltip、选中样式与 SciChart 图表共用 `web/src/theme/tokens.ts`。
同理，条形图的中文分类标签用 HTML 绘制，柱子与数值标签仍由 SciChart 绘制。

### SciChart 运行资源与授权行为

- `scichart.wasm` / `scichart-nosimd.wasm` 由 `web/scripts/copy-wasm.mjs` 复制，随 EXE 内嵌；`SciChartSurface.configure` 指向 `/scichart/*`，不使用 CDN。
- 所有 2D 图表通过 `SciChartSurface.create` 共享一个 WebGL 上下文；图表模块随视图懒加载；卸载或切换主题时 `delete()` 释放。
  `web/src/charts/useSurface.ts` 处理了三个 SciChart v6 的坑：
  1. 带坐标轴的 surface 调用 `applyTheme` 会抛异常 → 主题切换走重建；
  2. **SciChart 以容器 id 识别 surface，在同一 id 上创建新 surface 会自动删除旧的** → 每个图表使用独立、带唯一 id 的宿主元素（否则多个图表互相“挤掉”，只剩最后创建的那个）；
  3. StrictMode 下两次并发 create → 先完成的旧实例在自己的宿主里删除，互不影响。
- 显式调用官方的 `SciChartSurface.UseCommunityLicense()`，不再探测本机 Licensing Wizard（`localhost:24278`）。
- **Community 授权有效期**：每个 SciChart 版本自发布起 6 个月内可用（控制台提示 6.0.19 剩余 181 天，即约 2027-06 到期）。到期前需要升级 `scichart` 依赖并重新构建。
- Community 版内置遥测（未做修改）：**联网时**每小时最多向 `dc.services.visualstudio.com` 发送一次，内容包括当前页面 URL（`http://127.0.0.1:端口/`，令牌已移除）与 SciChart 版本；离线时不发送。

## 已知限制

- MFT 扫描需要管理员授权；非 NTFS 卷、网络盘、指定目录走 Generic 扫描。
- 文件列表单次查询最多展示 10,000 条（排序/筛选/计数在后端针对全部数据）。
- 暂不支持 USN Journal 增量更新。
