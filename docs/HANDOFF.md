# HDR Shelf 开发交接

## 接手检查

1. 从 GitHub 仓库克隆 `main`。已有工作区先运行以下命令，确认当前分支和提交，保留用户未提交的工作。[RollingL/HDR_preview](https://github.com/RollingL/HDR_preview)
2. 在仓库根目录启动 Claude Code。`CLAUDE.md` 导入共享开发约定。阅读 [AGENTS.md](../AGENTS.md) 和 [当前项目状态](PROJECT_STATUS.md)，核对程序构建提交和实机验收状态。[CLAUDE.md](../CLAUDE.md)
3. Apple Silicon Mac 按 [新 Mac 初始化](NEW_MAC_SETUP.md) 安装锁定依赖并记录本机验证结果。仅接手时，确认环境后汇报并等待用户新需求。

```sh
git status --short --branch
git log -5 --oneline
```

可复制到 Claude Code 的首条消息。

> 请接手 HDR Shelf。阅读 CLAUDE.md、AGENTS.md 和 docs/HANDOFF.md。核对本地分支与工作区、当前 Windows 包的构建提交、实机验收和本机环境。用中文简报结果，保留现有工作，等待我给出新需求。

## 当前交付

- **0.5.14 Windows x64 便携包**由 `a9b81fd` 构建。Windows CI 的 25 组测试、便携启动、解码与扫描自检通过。[构建与包校验记录](PROJECT_STATUS.md#windows-便携包-0514) · [下载](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.14)
- 真实服务器共享目录和 Windows 实机卡巴斯基复测待确认。最后一次用户实机验收为 0.5.10。原有 0.5.10 和 0.5.11 的标签及 Release 可用于追溯对应包。[验收与历史发行](PROJECT_STATUS.md#历史发行)

## 开发与验证

1. 收到需求后，按改动选择参考。产品范围见 [产品约束](../PRODUCT.md)，源码与数据保护规则见 [项目上下文](../PROJECT_CONTEXT.md)，界面规则见 [界面规范](../DESIGN.md)。
2. macOS 上用 `./scripts/build-macos.sh` 构建并运行 CTest，用 `./scripts/run-macos.sh` 启动窗口。文件操作用临时素材验证。测试入口和平台边界见 [回归清单](REGRESSION_CHECKLIST.md)。
3. 核对源码改动对应的 Windows CI 构建、回归、便携启动和解码。资源管理器定位、拖放、高 DPI、回收站、网络共享与性能按改动范围在目标 Windows 11 上验证。文档改动检查链接、引用和差异。[Windows 构建流程](../.github/workflows/windows.yml)
4. 在 [当前项目状态](PROJECT_STATUS.md) 记录实现提交、自动化与实机结果。用户可见改动同步 [更新日志](CHANGELOG.md) 和 [使用说明](USER_GUIDE.md)。在 GitHub `main` 维护交接入口，清理已合并分支前核对提交归属，保留发布标签。

## 源码地图

| 要改的内容 | 入口 |
|---|---|
| 应用启动、单实例、解码子进程入口 | [main.cpp](../src/main.cpp)、[single_instance.cpp](../src/single_instance.cpp) |
| 导航、图库筛选、公用素材扫描和复制调度 | [gallery.cpp](../src/gallery.cpp)、[gallery_shell.cpp](../src/gallery_shell.cpp) |
| 卡片和列表缩略图、详情界面与收藏星 | [asset_widgets.cpp](../src/asset_widgets.cpp)、[ui_icons.cpp](../src/ui_icons.cpp) |
| 设置、共享路径输入、缓存和完全重置 | [cache_settings.cpp](../src/cache_settings.cpp)、[cache_store.cpp](../src/cache_store.cpp)、[reset_store.cpp](../src/reset_store.cpp) |
| 本地索引、收藏和历史持久化、目录扫描 | [catalog.cpp](../src/catalog.cpp)、[scan.cpp](../src/scan.cpp) |
| 素材复制、回收站、打开所在文件夹与查重 | [file_operations.cpp](../src/file_operations.cpp)、[duplicates.cpp](../src/duplicates.cpp)、[duplicate_dialog.cpp](../src/duplicate_dialog.cpp) |
| 解码与二维、环视预览 | [decode.cpp](../src/decode.cpp)、[worker.cpp](../src/worker.cpp)、[preview.cpp](../src/preview.cpp)、[gpu_view.cpp](../src/gpu_view.cpp) |
| 本地诊断与导出 | [diagnostics.cpp](../src/diagnostics.cpp) |
| 自动化回归与原生截图夹具 | [tests](../tests)、[visual_capture.cpp](../tests/visual_capture.cpp) |

GitHub 仓库提供源码、测试、依赖锁和文档。依赖和构建目录可在新环境恢复。迁移数据库、收藏、最近预览或设置时，单独按 [数据恢复说明](RECOVERY.md) 处理；各环境使用自己的 GitHub 认证和共享目录权限。
