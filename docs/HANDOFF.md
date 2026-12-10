# HDR Shelf 开发交接

## 首次接手

1. 核对本地分支、未提交改动和 GitHub `main` 的提交。保留现有工作。需要新克隆时，按 [新 Mac 环境初始化](NEW_MAC_SETUP.md#2-克隆仓库) 获取仓库。

   ```sh
   git status --short --branch
   git log -5 --oneline
   git ls-remote --symref origin HEAD refs/heads/main
   ```

2. 阅读 [开发约定](../AGENTS.md) 和 [当前项目状态](PROJECT_STATUS.md)，核对本地 HEAD、Windows 包的构建提交、自动化结果和实机验收记录。Claude Code 从 [CLAUDE.md](../CLAUDE.md) 导入开发约定。
3. 需要在 Apple Silicon Mac 上运行时，按 [环境初始化](NEW_MAC_SETUP.md) 恢复锁定依赖与构建。文件操作验证使用临时素材。迁移图库、收藏、最近预览和设置前，按 [数据备份与恢复](RECOVERY.md) 操作。

可复制给 Claude Code 的首条消息。

> 请接手 HDR Shelf。阅读 CLAUDE.md、AGENTS.md、docs/HANDOFF.md 和 docs/PROJECT_STATUS.md。核对本地分支和未提交改动、远端 main、当前 Windows 包的构建提交，以及自动化和实机验收记录。保留已有工作，用中文简报结果，等我给出新需求。

## 当前交付

Windows 11 x64 使用 GitHub Release 的便携 ZIP，Apple Silicon Mac 用于源码开发。最新发布包与其构建提交、SHA-256、实机状态记在 [当前项目状态](PROJECT_STATUS.md)。安排 0.5.14 实机验收时，优先做 [公用素材和预览复测](REGRESSION_CHECKLIST.md#0514-windows-11-实机复测)。

## 开发与验证

1. 收到需求后按范围选文档。查产品范围看 [产品约束](../PRODUCT.md)，改程序看 [项目上下文](../PROJECT_CONTEXT.md)，改界面看 [界面规范](../DESIGN.md)。
2. 按 [回归清单](REGRESSION_CHECKLIST.md) 选择用例。程序改动核对 macOS 构建及 CTest，以及对应提交的 Windows 构建、CTest、便携包启动和解码/扫描自检。文档改动检查链接、命令和引用的证据。[Windows 构建流程](../.github/workflows/windows.yml)
3. 分别记录实现提交、自动化结果和实机结果。用户可见变更同步 [更新日志](CHANGELOG.md) 与 [使用说明](USER_GUIDE.md)，验证结论记入 [当前项目状态](PROJECT_STATUS.md)。
4. 将交接文档合入 `main`。清理分支前确认提交已被 `main` 包含，再核对本地分支、GitHub 分支和发布标签。

## 源码地图

| 场景 | 实现 | 回归入口 |
|---|---|---|
| 应用启动、单实例和子进程入口 | [`main.cpp`](../src/main.cpp)、[`single_instance.cpp`](../src/single_instance.cpp) | `single_instance`、`gui_smoke`、`packaged_decode` |
| 目录扫描、索引清理、收藏与最近 | [`scan.cpp`](../src/scan.cpp) 的 `--scan` 子进程、[`catalog.cpp`](../src/catalog.cpp) | `scan_process`、`catalog` |
| 缩略图、缓存失效和详情 | [`gallery.cpp`](../src/gallery.cpp)、[`cache_store.cpp`](../src/cache_store.cpp)、[`asset_widgets.cpp`](../src/asset_widgets.cpp) | `core`、`gallery`、`cache_store` |
| 公用素材路径、后台复制、完成后刷新 | [`cache_settings.cpp`](../src/cache_settings.cpp)、[`gallery.cpp`](../src/gallery.cpp)、[`file_operations.cpp`](../src/file_operations.cpp) | `file_operations`、`gallery` |
| HDR/EXR 解码、二维与 360° 预览 | [`decode.cpp`](../src/decode.cpp)、[`worker.cpp`](../src/worker.cpp) 的 `--decode` 子进程、[`preview.cpp`](../src/preview.cpp)、[`gpu_view.cpp`](../src/gpu_view.cpp) | `full_decode`、`preview`、`preview_math`、`panorama` |
| 回收站、资源管理器选中和内容查重 | [`file_operations.cpp`](../src/file_operations.cpp)、[`duplicates.cpp`](../src/duplicates.cpp)、[`duplicate_dialog.cpp`](../src/duplicate_dialog.cpp) | `file_operations`、`reveal_file`（Windows）、`duplicates`、`duplicate_dialog` |
| 设置、重置与诊断 | [`cache_settings.cpp`](../src/cache_settings.cpp)、[`reset_store.cpp`](../src/reset_store.cpp)、[`diagnostics.cpp`](../src/diagnostics.cpp) | `reset_store`、`diagnostics`、`gui_reset_smoke` |

CTest 的用例名和运行平台见 [CMakeLists.txt](../CMakeLists.txt)。真实窗口截图由 [visual_capture.cpp](../tests/visual_capture.cpp) 驱动，运行命令见 [环境初始化](NEW_MAC_SETUP.md#4-构建与回归)。
