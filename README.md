# HDR Shelf / HDR 素材库

Windows 11 x64 中文 HDR/EXR 素材预览与管理工具。本地图库支持离线使用，公用素材可从共享文件夹浏览和复制。项目使用 C++20、Qt 6 Widgets、OpenImageIO 和 SQLite，Apple Silicon Mac 用于开发与回归。

## 使用与下载

当前发布版为 **0.5.14**，包含目录扫描、公用素材缓存和预览资源释放修复。[下载 Windows x64 便携包](https://github.com/RollingL/HDR_preview/releases/download/v0.5.14/HDRShelf-0.5.14-windows-x64.zip) · [发布说明](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.14)

退出旧版，将便携 ZIP 完整解压到新目录后运行 `HDRShelf.exe`。构建提交、校验值和实机验收进度见 [当前项目状态](docs/PROJECT_STATUS.md)。

- 图库、公用素材、预览和设置见 [使用说明](docs/USER_GUIDE.md)。
- 用户数据单独备份与恢复，流程见 [数据备份与恢复](docs/RECOVERY.md)。

## 开发与交接

以 GitHub `main` 为开发基线。首次接手从 [交接文档](docs/HANDOFF.md) 开始，里面有工作区核对命令、源码入口和可复制给 Claude Code 的首条消息。

- Apple Silicon Mac 的依赖恢复、构建和启动命令见 [新 Mac 环境初始化](docs/NEW_MAC_SETUP.md)。
- Windows 使用锁定的 Qt 和 vcpkg 工具链构建。[Windows CI](.github/workflows/windows.yml) · [回归清单](docs/REGRESSION_CHECKLIST.md)

## 功能与保护

目录索引、搜索/筛选/排序、网格/列表、收藏与最近、完整浮点二维预览、曝光/色调映射、GPU 360°、复制拖出、回收站删除、内容查重、诊断、缓存/重置、深浅主题。

预览不写源图。显式删除不可访问素材或主动刷新不可访问目录时清理索引/缩略图；源文件、目录配置与独立收藏/最近历史保留。取消、排除目录及扫描范围外记录不清理。详细规则见项目上下文。

## 仓库资料

[文档索引](docs/README.md) · [产品约束](PRODUCT.md) · [界面规范](DESIGN.md) · [更新日志](docs/CHANGELOG.md) · [第三方许可](docs/THIRD_PARTY.md)

审计、性能和历史 Mac 验证记录见 [归档索引](docs/README.md#历史记录)。仓库用于个人和内部使用，项目发行许可尚未指定。
