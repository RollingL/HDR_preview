# HDR Shelf / HDR 素材库

面向 Windows 11 x64 的中文离线 HDR/EXR 素材预览与管理工具，使用 C++20、Qt 6 Widgets、OpenImageIO 和 SQLite。

**0.5.10 修复不可访问素材和目录的记录清理，验证进度见当前状态。0.5.8 为上一已实机验收基线；仅恢复本次补丁范围，不自动继续历史计划。**

## 从这里开始

- 使用软件：[使用说明](docs/USER_GUIDE.md)、[数据恢复](docs/RECOVERY.md)。
- 接手开发：[HANDOFF](docs/HANDOFF.md)、[当前状态与验收证据](docs/PROJECT_STATUS.md)。
- 了解约束：[AGENTS.md](AGENTS.md)、[技术决策](PROJECT_CONTEXT.md)、[产品](PRODUCT.md)、[界面规范](DESIGN.md)。
- 查版本变化：[更新日志](docs/CHANGELOG.md)。更多资料见 [文档索引](docs/README.md)。

## 最新补丁 0.5.10

[Windows 构建与便携包](https://github.com/RollingL/HDR_preview/actions/runs/37746394788)：显式删除可清离线/无权限素材记录，主动刷新清理不可访问目录记录及缩略图。Mac/Windows 22/22，新增 Windows 权限用例通过；实机待验收。下载 `HDRShelf-windows-x64` 并解开内外两层 ZIP。

## 上一补丁 0.5.9

[Windows 构建与便携包](https://github.com/RollingL/HDR_preview/actions/runs/37743871002)：丢失素材确认删除后清理记录和缩略图。Mac/Windows 22/22 自动化通过，实机待验收。下载 `HDRShelf-windows-x64` 并解开内外两层 ZIP。

## 已验收版本

- 程序源码：`cab82e71c76e0efba33af1ba1eafcff508304fc2`；后续文档整理提交未修改程序实现。
- [Windows 构建与下载](https://github.com/RollingL/HDR_preview/actions/runs/37732738773)。登录私有仓库后下载 `HDRShelf-windows-x64`，解开外层产物 ZIP 和内层便携 ZIP，再运行 `HDRShelf.exe`。
- 长期包存档见 [交接说明](docs/HANDOFF.md#已验收包)。Actions 产物可能过期。
- Mac、Windows CTest 各 22/22 组通过，用户已完成实机验收。原有按平台跳过项和具体证据仍单独保留，不把总体确认改写成未记录的性能数据。

## 当前功能

多目录索引与排除、手动扫描、网格/列表、搜索/筛选/排序、收藏与最近预览、二维完整浮点图预览、曝光与自动曝光、GPU 360° 环视、复制拖出、回收站删除、完全重复核验与人工清理、诊断导出、缓存管理、软件重置和深浅主题设置。

源素材保持原位置；应用离线、不上传素材。首版不包含标签/备注、视觉相似搜索、复杂 EXR、格式转换、安装器或自动更新。

## 开发命令

```sh
./scripts/bootstrap-macos.sh  # 新机器需要先准备依赖
./scripts/build-macos.sh      # 配置、构建、CTest
./scripts/run-macos.sh
```

Mac 开发依赖位于被忽略的 `.tools/env`；不是 Windows 分发环境。Windows 使用官方 Qt 6.11.2 和固定 vcpkg 基线，流程见 [.github/workflows/windows.yml](.github/workflows/windows.yml)。完整环境与验证说明见 [HANDOFF](docs/HANDOFF.md)。

项目仓库为 [RollingL/HDR_preview](https://github.com/RollingL/HDR_preview)，私有、内部使用。项目发行许可尚未指定，第三方许可见 [THIRD_PARTY](docs/THIRD_PARTY.md)。开发暂停不等同于启动公开发行。
