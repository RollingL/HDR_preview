> 历史记录：保留当时的实现、指令和验收状态，不代表当前任务。当前状态见 [PROJECT_STATUS](../PROJECT_STATUS.md)，接手见 [HANDOFF](../HANDOFF.md)。

# Phase 1 验证记录

日期：2026-09-28。以下为 Mac 和 Windows CI 已执行的检查；Windows 11 实机验收另行记录。

## 环境

- Mac mini M1，16 GB RAM，macOS 27.0，Xcode 27 / Apple Clang 21。
- 隔离依赖：Qt 6.11.2，OpenImageIO 3.1.17，CMake 4.4.3；完整锁见 `environment-osx-arm64.lock`。
- 依赖总目录约 1.6 GB（包括 micromamba 下载缓存），不提交到 Git。
- Mac conda HEIF 包的错误绝对链接使用 `scripts/repair-macos-environment.sh` 修复；不修改系统目录。

## 自动化

运行 `./scripts/build-macos.sh`：Release 构建成功；CTest 3/3 通过：核心测试、独立进程解码自检、GUI 冒烟测试。

核心功能覆盖（19 个用例/数据行，加 init/cleanup）：

1. Reinhard/截断、曝光增益、sRGB 编码、透明度、NaN、自动曝光。
2. 路径边界，不把 `/a/bb` 误判为 `/a/b` 内部。
3. HDR/RGBE。
4. half 扫描线 EXR。
5. 分块 EXR。
6. float EXR 的非零图像原点和区域读取。
7. 损坏文件之后的正常解码。
8. 16384×8192 合成 EXR 分块读取与降采样。
9. 不支持的多通道结构明确返回 unsupported。
10. 解码队列先失败、后成功，缩略图成功落盘。
11. 测试子进程主动崩溃后调度下一任务，主进程保持运行。
12. 取消任务丢弃结果，后续任务能继续。
13. 数据库重开、收藏持久化、文件版本变化使元数据失效、旧结果被拒绝、移除目录不删源文件。
14. 重叠目录去重与子目录排除。
15. 收藏 JSON 已落盘、SQLite 尚未更新时模拟中断，重启从备份恢复收藏。
16. 收藏备份权限不足时拒绝打开，恢复权限后收藏仍在（Windows ACL 用例明确跳过）。
17. 预乘 RGBA EXR 的半透明颜色与缩小后的透明边缘。
18. 缩略图缓存写入失败返回 cache_io，位置恢复可写后重试成功。
19. 已启动的解码子进程取消后，下一任务继续且不返回旧图。

崩溃注入只存在于 `hdr_tests`，生产程序不含注入分支。

运行 `./scripts/run-macos.sh --smoke-test`：使用 macOS Cocoa 平台显示原型窗口并正常退出，退出码 0。

## 16K 样本观测

命令：`/usr/bin/time -l build/hdr_tests large16K`。

- 样本：测试生成的 16384×8192、half、RGB、均匀灰度 EXR；按扫描线生成，不持有完整源图。
- 包含生成样本和独立工作进程解码，约 2.81 秒。
- 工具报告 maximum resident set size 为 116,817,920 字节（约 111.4 MiB）。
- 该数值不是所有并发进程 RSS 之和，也不是复杂 HDRI 全场景性能。正式验收仍需真实 4K–16K 素材和 Windows 1 万文件基准。

## 测试中修复的问题

- 初始 SQLite PRAGMA 查询未关闭游标，导致无法切换 WAL；已释放查询后初始化。
- macOS `/var` 与 canonical `/private/var` 混用，导致排除路径失效；已统一规范化。
- Qt 浮点颜色类型缺少定义头文件；已补齐。
- GUI 冒烟测试遇到数据库错误曾弹模态窗口；测试模式改为错误输出并退出，CTest 增加超时。

## Windows 自动化

仓库：https://github.com/RollingL/HDR_preview （私有）

- 第一轮下载失败：aqt 3.3.0 不支持 Qt 6.11 官方按编译器拆分的目录。
- 第二轮：切换官方二进制下载；PowerShell 将 `.sha1` 响应识别为字节，已修复为下载后按文本读取。
- 修复官方 Qt 包安装根目录判断，以及便携包遗漏 offscreen 插件导致的自动启动检查超时。
- 最终提交 `20ab175` 的 [运行 36381007020](https://github.com/RollingL/HDR_preview/actions/runs/36381007020) 全部通过：构建、CTest、便携包隔离 PATH 启动/解码自检、ZIP 上传。
- Windows CTest 3/3 通过：core 11.29 秒，packaged_decode 0.21 秒，gui_smoke 0.40 秒；部署后两个自检入口均退出 0。
- 下载 ZIP 后检查 92 条文件，31,685,945 字节，ZIP 完整性通过；SHA-256 见 `PROJECT_STATUS.md`。
- 便携包动态部署 Qt/OpenImageIO 依赖和 app-local MSVC CRT，包含版本信息与第三方许可。

Windows CI 使用 Windows Server 2022/MSVC x64。即使通过，也不能替代 Windows 11 实机的拖放、回收站、高 DPI、干净系统验证。检查表见 `WINDOWS_ACCEPTANCE.md`。

## 并行审查

用户授权后进行了独立代码审查。发现并修复：收藏备份读取失败导致清空数据库收藏、EXR 预乘 alpha 重复相乘、缓存写失败仍报告成功。审查代理复审确认修复；新增回归在 Mac 通过。渐变区域像素验证和运行中取消也已加入测试。

`HDRShelf --self-test` 只在临时目录生成 HDR/EXR，通过自身 `--decode` 子进程读取并验证尺寸和浮点值，返回 0 表示成功；不访问用户图库。Windows 便携包部署检查也调用此入口。

## Windows 11 用户实机结果

2026-09-28：用户确认 HDR/EXR 打开及曝光、临时文本复制拖放且源文件保留、测试文本进入回收站三项成功。Phase 1 风险检查通过，进入 Phase 2。高 DPI、超长路径与不可用回收站等场景仍留在后续验收范围。
