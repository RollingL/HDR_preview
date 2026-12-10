# HDR Shelf / HDR 素材库

在 Windows 11 上预览和管理 HDR / EXR 环境贴图（HDRI）的中文桌面工具。素材留在原来的文件夹里，软件只建立索引和缩略图，不改动原文件，断网也能用。

## 下载使用

> 1.0 正在完全重写中（界面换成 Qt Quick，加载大图更快，新增标签、备注、合集）。进度见 [项目状态](docs/STATUS.md)。下面是仍可使用的旧版。

当前版本 **0.5.14**。[下载 Windows x64 便携包](https://github.com/RollingL/HDR_preview/releases/download/v0.5.14/HDRShelf-0.5.14-windows-x64.zip) · [所有版本](https://github.com/RollingL/HDR_preview/releases)

先退出旧版，把 ZIP 完整解压到一个新文件夹，双击 `HDRShelf.exe`。不需要安装。

## 主要功能

- **图库**：添加素材文件夹后自动索引，支持搜索、筛选、排序、网格/列表、收藏和最近预览。
- **预览**：用完整浮点原图做二维预览，可调曝光和色调映射；2:1 全景图可切换 360° 环视。
- **公用素材**：浏览团队共享文件夹里的素材，也可以把本地素材复制过去。
- **文件操作**：拖出复制、打开所在文件夹、删除（只进回收站）。
- **文件查重**：按内容逐字节核验找出完全重复的文件。

## 文档

| 想了解 | 看这里 |
|---|---|
| 软件怎么用 | [使用说明](docs/USER_GUIDE.md) |
| 数据在哪、出问题怎么恢复 | [数据与恢复](docs/RECOVERY.md) |
| 每个版本改了什么 | [更新日志](docs/CHANGELOG.md) |
| 现在做到哪一步、还有什么没验收 | [项目状态](docs/STATUS.md) |
| 代码怎么组织、有哪些设计决定 | [架构说明](docs/ARCHITECTURE.md) |
| 怎么搭环境、构建和发布 | [开发指南](docs/DEVELOPMENT.md) |
| 改完要测什么 | [测试清单](docs/TESTING.md) |
| 界面长什么样的约定 | [界面规范](docs/DESIGN.md) |
| 用到的第三方组件和许可 | [第三方许可](docs/THIRD_PARTY.md) |

## 技术栈

C++20、Qt 6 Quick、OpenImageIO、SQLite，用 CMake + Ninja 构建。发布平台是 Windows 11 x64，日常开发和自动化测试在 Apple Silicon Mac 上进行，Windows 包由 GitHub Actions 构建。

本仓库供个人和内部使用，尚未指定开源许可。
