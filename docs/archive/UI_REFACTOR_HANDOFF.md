> 历史记录：保留当时的实现、指令和验收状态，不代表当前任务。当前状态见 [PROJECT_STATUS](../PROJECT_STATUS.md)，接手见 [HANDOFF](../HANDOFF.md)。

# 界面重构交接

更新：2026-09-30。0.5.2三栏重构已交付，0.5.3按用户任务书继续视觉校准。当前实现/测试/便携包以[项目状态](../PROJECT_STATUS.md)及[视觉校准报告](UI_REFINEMENT_REPORT.md)为准。下面保留最初0.5.1功能基线与安全约束。用户提供的docs/ui-refinement原始资料保持未修改、未自动提交。

## 接手基线

- 工作区：`/Users/abc/Documents/Projects/HDR_preview`。
- 私有仓库：https://github.com/RollingL/HDR_preview ，分支 main。
- 已验收版本 0.5.1，程序提交 `0292587d315cf70bbadf0ec1d6d2d80d6f2686f3`；交接前文档提交 `2a246e9`。接手以实际 Git 状态为准，保留已有工作。
- [Windows 包](https://github.com/RollingL/HDR_preview/actions/runs/36546842656)：Artifacts → HDRShelf-windows-x64，解开两层 ZIP。校验值见 PROJECT_STATUS.md。
- 两端 CTest 各 17/17，Mac 原生 GPU 通过；用户已确认本阶段功能实机通过。尚无精确性能计时，Phase 6 发行验收未完成。

先读 AGENTS.md、PROJECT_CONTEXT.md、docs/PROJECT_PLAN.md、docs/PROJECT_STATUS.md。历史计划存在已被撤销的方案，以下现状优先；用户后续指令优先。

## 目标与环境

简洁实用、有设计感，重点适配 Windows 11 /3840×2160 高 DPI。目标机 64 核 CPU、RTX 5090、64 GB RAM。具体布局和视觉方向由接手对话推进。

保持 C++20、Qt 6 Widgets、OpenImageIO、SQLite、中文离线界面。Mac M1 /16 GB 开发，依赖在忽略目录 .tools/env（Qt 6.11.2、OIIO 3.1.17）；Windows 使用官方 Qt 和固定 vcpkg 基线。先检查已有环境，不必重装。

## 已确认的交互约束

### 图库与目录

- 多目录/子目录导航、明显的全部素材入口、最近预览；重叠路径去重；路径和文件名显示保留大小写。
- 名称/路径搜索，格式/分辨率/收藏筛选；目录通过目录树选择，不恢复已删除的目录和状态下拉框。
- 筛选方式、排序方式文字标签；名称/分辨率/大小/时间排序，↑／↓ 按钮。最近预览禁用排序控件，列表内打开图片不改变排序。
- Ctrl + 滚轮调整缩略图，与持久化滑块同步；多选、右键收藏/取消、右上角星标、右键刷新所选；现有收藏和刷新工具栏入口保留。
- 固定四路缩略图，一个暂停/继续按钮；暂停时刷新所选仍执行，结束后仍暂停。不恢复独立后台读取或并行数选项。
- 已有目录手动刷新，添加目录首次扫描；无取消扫描按钮、启动自动扫描、每五分钟刷新。目录右键移除和刷新扫描选定目录，局部扫描仅核对选定子树并遵循排除规则。
- 点击丢失提示显示全部丢失/离线记录；离线保留索引与收藏，移除管理目录不删源文件。

### 预览

- 完整浮点原图、GPU 显示、CPU 二维回退；缩放和平移不重新解码、不切换代理/区域分辨率。
- 鼠标中心缩放、拖动平移、适应、100%、F11 全屏；不要恢复上一张/下一张。
- 自动曝光开关：开启计算，关闭恢复手动 EV，手动调整退出自动，切换映射保留开关。曝光重置已删除，360° 重置视角保留。
- 二维与 360° 共用完整纹理与曝光；环视适用于 2:1 经纬度全景，需要 GPU；拖动旋转、滚轮调视角。
- 不修改源图；异步结果核对任务 ID、文件版本和渲染版本，防止旧图覆盖新图。

### 管理与设置

- 文件操作通过右键与复制拖放，无文件操作工具栏按钮。删除只进回收站，失败不能永久删除；成功后移出索引，不制造丢失提示。
- 丢失记录可确认后从图库移除，已恢复文件需保留。
- 文件查重为独立窗口，按组显示缩略图、名称和清晰路径，支持跨组选择与右键勾选。无底部常驻 log，结果按需查看详情。
- 完全重复经 SHA-256 和逐字节核验，删除前重验，每组保留可访问副本；硬链接不视作可释放副本。
- 缓存可配置位置、可清空；索引、收藏、最近记录独立保留；单实例、诊断导出和恢复流程继续有效。

## 代码入口

| 范围 | 文件 |
|---|---|
| 主窗口、模型/代理、卡片、菜单、读取调度 | src/gallery.cpp、src/gallery.h |
| 颜色、字体、样式、滚动条 | src/theme.cpp |
| 预览布局、曝光、异步显示 | src/preview.cpp |
| 完整纹理、二维导航、环视 | src/gpu_view.cpp、src/panorama_math.h |
| 查重窗口、选择与结果 | src/duplicate_dialog.cpp |
| 缓存设置 | src/cache_settings.cpp |
| 启动、版本、单实例 | src/main.cpp、src/single_instance.cpp |
| 索引/扫描/解码 | src/catalog.cpp、src/scan.cpp、src/decode.cpp、src/worker.cpp |
| 文件与缓存保护 | src/file_operations.cpp、src/duplicates.cpp、src/cache_store.cpp |

gallery.cpp、preview.cpp 的 State 同时含控件与业务连接；拆分时保留信号生命周期、选择恢复、取消和关闭等待。测试通过 objectName 查找控件，换组件需同步合理调整测试，不能删断言掩盖退化。

## 推进与验证

1. 检查当前界面与工作区，梳理布局和组件边界，分步实施主题、图库、预览、查重与设置。
2. 覆盖空图库、长路径、丢失素材、读取/暂停/错误、多选等状态，检查键盘和鼠标操作。
3. 完整检查运行 `./scripts/build-macos.sh`；原生 GPU 用例另跑，offscreen 不代表 GPU 验证。
4. 重点回归 tests/test_gallery.cpp、test_preview.cpp、test_panorama.cpp、test_duplicate_dialog.cpp、test_cache_store.cpp，以及核心取消、版本和文件保护用例。
5. 既有截图入口：HDRSHELF_SCREENSHOT + HDRSHELF_GALLERY_4K、HDRSHELF_PREVIEW_SCREENSHOT、HDRSHELF_PANORAMA_SCREENSHOT，可结合 QT_SCALE_FACTOR=2。旧截图在忽略目录 build，先确认存在。
6. main 程序改动推送后 Windows CI 构建、测试、打包并上传；仅 Markdown 改动不触发。交付时更新项目状态及验收清单。
7. 新界面在 Windows 4K 100/150/200% 检查布局、命中区域、拖放、回收站和大图体验，不能用旧版验收替代；之后推进 Phase 6。

不在主线程执行大文件解码、递归扫描、哈希或逐字节比较；保留独立进程、取消、超时和内存上限。完整原图最大 65536 边长/16 GiB 浮点数据，输入批次有界。测试使用临时素材，禁止提交 .tools、构建包、用户库、真实素材或凭据。

## 可粘贴给接手对话

> 请接手 HDR_preview 界面重构。工作区 /Users/abc/Documents/Projects/HDR_preview。先读 AGENTS.md、PROJECT_CONTEXT.md、docs/PROJECT_PLAN.md、docs/PROJECT_STATUS.md、docs/UI_REFACTOR_HANDOFF.md，再检查 Git 状态。用户已确认 0.5.1 功能全部实机验收通过，请以此为功能基线，推进简洁实用、有设计感、适合 Windows 11 /4K 高 DPI 的 Qt Widgets 界面重构，保留已确认操作和文件安全约束。维护阶段文档，完成回归、Windows 构建和可供实机验收的便携包。
