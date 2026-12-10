# 架构说明

## 产品范围

给个人和内部团队用的 Windows 11 x64 中文便携应用，用来预览、搜索和管理分散在各处的 HDR/EXR 素材。设计目标是约一万个文件、典型 4K–16K 的 HDRI；用户的目标机器是 64 核 CPU、RTX 5090、64 GB 内存、3840×2160 屏幕。

支持 `.hdr` 和普通 EXR（RGB/RGBA/单通道、单 part、非 Deep）。

**不做的事**：标签/备注、材质球、视觉相似搜索、OCIO 工作流、源图编辑、格式转换、安装器、签名、自动更新、联网上传。0.5.12 做过自动更新，因为触发杀毒软件告警在 0.5.13 移除，之后一律手动换便携包。

## 程序结构

一个可执行文件 `HDRShelf`，用不同的命令行参数充当三种角色：

| 角色 | 启动方式 | 作用 |
|---|---|---|
| 主程序 | 无参数 | 界面、索引数据库、任务调度 |
| 扫描子进程 | `--scan` | 递归枚举目录，卡住时可以被杀掉 |
| 解码子进程 | `--decode` | 用 OpenImageIO 读图，崩溃或超时不影响主程序 |

另有 `--self-test`（打包后自检解码）和 `--smoke-test`（自动化界面冒烟）。

代码分两个库：`hdr_core`（不依赖界面的逻辑）和 `hdr_gallery`（Qt Widgets 界面）。

## 源码地图

| 功能 | 源文件（`src/`） | 对应测试（CTest 名） |
|---|---|---|
| 启动、单实例、子进程入口 | `main.cpp`、`single_instance.cpp` | `single_instance`、`gui_smoke`、`packaged_decode` |
| 目录扫描 | `scan.cpp` | `scan_process` |
| 索引数据库、收藏、最近预览 | `catalog.cpp` | `catalog` |
| 解码调度和子进程 | `decode.cpp`、`worker.cpp` | `core`、`full_decode`、`worker_memory`（仅 Windows） |
| 缩略图缓存 | `cache_store.cpp` | `cache_store` |
| 图库主界面 | `gallery.cpp`、`gallery_shell.cpp`、`asset_widgets.cpp` | `gallery` |
| 二维和 360° 预览 | `preview.cpp`、`gpu_view.cpp`、`panorama_math.h` | `preview`、`preview_math`、`panorama` |
| 复制、回收站、打开所在文件夹 | `file_operations.cpp` | `file_operations`、`reveal_file`（仅 Windows） |
| 查重 | `duplicates.cpp`、`duplicate_dialog.cpp` | `duplicates`、`duplicate_dialog` |
| 设置、公用素材路径、缓存位置 | `cache_settings.cpp` | `gallery` |
| 完全重置、诊断日志 | `reset_store.cpp`、`diagnostics.cpp` | `reset_store`、`diagnostics`、`gui_reset_smoke` |
| 主题、图标、下拉框 | `theme.cpp`、`ui_icons.cpp`、`ui_tokens.h`、`combo_popup.cpp` | `theme`、`combo_popup` |
| 公共类型和色调映射 | `types.cpp` | `core`、`preview_math` |

测试的完整定义在 [CMakeLists.txt](../CMakeLists.txt)。`tests/visual_capture.cpp` 用临时数据驱动真实窗口截图，`tests/benchmark_*.cpp` 是按需手动构建的性能测量程序。

## 设计决定

下面这些是踩过坑后定下来的，改动相关代码前先看。

### 后台任务

- 主线程不做递归扫描、大图解码、哈希和逐字节核验。
- 扫描由独立子进程枚举，连续 30 秒无进展就终止。取消或超时**不会**触发“不可访问目录清理”。
- “刷新所选”先取消并等旧扫描结束，执行期间禁止新扫描和目录变更，避免旧结果覆盖新结果。
- 解码子进程在读文件前后各核对一次文件版本。版本对不上时界面更新该素材状态并按新版本重新生成缩略图。
- 解码任务有两把锁（主程序一把、子进程一把）。后台维护只回收带归属标记且两把锁都空闲的临时任务目录。
- 缩略图固定四路并行，每个子进程最多 8 线程；完整预览最多 32 线程。

### 预览

- 预览使用完整浮点原图，内部格式是线性 Rec.709、直通 alpha 的 RGBA。
- 显示流程：曝光 → Reinhard 或线性截断 → sRGB。自动曝光是开关，手动输入会退出自动。
- GPU 分批上传纹理并生成预乘 alpha 的面积 mip。没有 GPU 时用 CPU 以相同算法生成可见区域。
- 360° 环视需要 OpenGL 3.3 和 2:1 的图，视角 30°–110°，重置为 75°。没有 CPU 版环视。
- 图库复用同一个预览窗口，关闭时清空原图、显示缓冲和纹理。
- 上限：最大边 65536，浮点缓冲 16 GiB。一张 32K×16K RGBA32F 原图大约要 8 GiB 内存、8 GiB 显存和 8 GiB 临时空间。

### 图库和数据

- 添加目录时扫描一次，之后只在用户手动刷新时扫描，不做启动扫描和定时扫描。
- 用户数据在 Qt 的 `AppLocalDataLocation`（Windows 上是 `%LOCALAPPDATA%\HDRShelf\HDRShelf`）：
  - `catalog.sqlite`：索引，schema 版本 2，升级前自动备份。
  - `favorites.json`、`recent-previews.json`：收藏和最近预览（最多 200 条），独立于索引原子保存。读取或解析失败时停止启动，不用空数据覆盖。
  - 设置存在 QSettings，日志两份各 1 MiB。
- Windows 上路径比较不区分大小写，显示保留原始大小写。
- 根目录/排除目录的配置修改和对应索引删除在同一个事务里。
- 主程序用 QLockFile 加本地 socket 保证单实例。软件不连接公网。

### 索引清理规则

| 情况 | 行为 |
|---|---|
| 被动发现文件丢失或目录离线 | 保留记录 |
| 用户确认“删除文件”，文件还在 | 移入回收站，失败不永久删除 |
| 用户确认“删除文件”，文件已丢失/离线/无权限 | 只清索引和缩略图 |
| 用户主动“刷新扫描”完成 | 清理扫描范围内不可访问目录的记录和缩略图 |
| 扫描被取消、排除目录、范围外的记录 | 不清理 |
| 添加目录触发的内部扫描 | 不清理 |

任何情况下收藏、最近历史和目录配置都保留。缓存清理失败时保留记录以便重试。

### 公用素材

- 读取设置里保存的共享文件夹路径，支持 UNC 路径、映射盘和已挂载目录。
- 共享目录的扫描结果只保存在当前会话，与本地索引和查重无关。
- 图像元数据和缩略图存在同一个 PNG 里，下次扫描直接复用。
- “添加到公用素材”在后台复制：先写 `.part` 临时文件，完整写入后再改成正式文件名；遇到同名文件保留两份。

### 文件操作和查重

- 拖出只允许复制。Qt 切换网格/列表会重置拖拽标志，切换后必须恢复 DragOnly/CopyAction（0.5.8 修过的问题）。
- Windows“打开所在文件夹”用 Shell 接口（`SHParseDisplayName` + `SHOpenFolderAndSelectItems`）在后台线程执行，不拼 Explorer 命令行（0.5.11 修过含空格路径的问题）。
- 查重窗口打开后不自动运行。流程是：按大小筛选 → 完整 SHA-256 → 逐字节核验。删除前再核验一次，每组至少保留一份，硬链接不计可释放空间。

### 缓存和重置

- 缓存放在专用目录 `HDRShelf-cache-v1`，带标识文件，内容是哈希命名的 PNG 和 `work/job-*` 临时目录。缩略图限额 5 GiB，后台检查。
- 拒绝符号链接和 NTFS junction，不递归删除任意用户目录。
- 完全重置的顺序：确认 → 取消所有任务并等待退出 → 关闭数据库、解码器、日志 → 后台清理已知的应用数据和缓存 → 清 QSettings → 退出。源素材和不认识的文件保留。

### 界面实现

- 布局高度用稳定的 `heightForWidth`，不要在 resize/layout 里反复设置高度，会造成反馈循环卡死（0.5.4 修过）。
- QComboBox 保留原生事件，外容器透明无框圆角裁切，列表只画一层边框。
- 视觉约定见 [界面规范](DESIGN.md)。

## 已知限制

- Mac 上无法通过 `setrlimit` 建立可靠的内存上限，用户决定不修。Windows 的内存预算已在 CI 验证。
- 缓存目录保护不能抵御“检查之后路径被并发替换”这类竞争。
- Windows CI 运行在无显示环境（offscreen），不能代替真实 GPU、拖放、回收站和高 DPI 的实机验收。
