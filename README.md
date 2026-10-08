# HDR Shelf / HDR 素材库

Windows 11 x64 中文离线 HDR/EXR 素材预览与管理工具。C++20、Qt 6 Widgets、OpenImageIO、SQLite；Mac 用于开发与回归。

**0.5.10 已于 2026-10-08 实机验收通过，开发暂停。后续工作以此 GitHub 仓库为来源，在新 Mac 重新建立环境。**

## 使用与下载

[下载已验收的 0.5.10](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.10)。私有仓库需要授权账号；完整解压 Windows ZIP 后运行 HDRShelf.exe。Release 同时保存校验文件和验证日志，不依赖 Actions 产物保留期。

- [使用说明](docs/USER_GUIDE.md)：图库、预览、文件操作、设置。
- [当前状态与验证证据](docs/PROJECT_STATUS.md)：构建提交、验收、校验值与限制。
- [数据备份与恢复](docs/RECOVERY.md)：用户数据独立于代码，不上传仓库。

## 新 Mac / 新 agent 从这里开始

1. 用自己的 GitHub 账号克隆本仓库，无需旧电脑文件。
2. 阅读 [AGENTS](AGENTS.md)、[项目上下文](PROJECT_CONTEXT.md)、[HANDOFF](docs/HANDOFF.md)。
3. 按 [NEW_MAC_SETUP](docs/NEW_MAC_SETUP.md) 安装工具与锁定依赖，构建并回归。
4. 汇报环境结果，等待用户的新需求；不自动执行历史计划。

```sh
./scripts/bootstrap-macos.sh  # Apple Silicon，先安装 Xcode Command Line Tools
./scripts/build-macos.sh     # 配置、编译、CTest
./scripts/run-macos.sh
```

源码支持 Windows 11 x64；当前 Mac 锁文件只适用于 Apple Silicon，不把 Intel/Rosetta 当成已验证环境。Windows 使用 [CI](.github/workflows/windows.yml) 中固定的 Qt/vcpkg 工具链。

## 功能与保护

目录索引、搜索/筛选/排序、网格/列表、收藏与最近、完整浮点二维预览、曝光/色调映射、GPU 360°、复制拖出、回收站删除、内容查重、诊断、缓存/重置、深浅主题。

预览不写源图。显式删除不可访问素材或主动刷新不可访问目录时清理索引/缩略图；源文件、目录配置与独立收藏/最近历史保留。取消、排除目录及扫描范围外记录不清理。详细规则见项目上下文。

## 仓库资料

[文档索引](docs/README.md) · [产品约束](PRODUCT.md) · [界面规范](DESIGN.md) · [更新日志](docs/CHANGELOG.md) · [第三方许可](docs/THIRD_PARTY.md)

历史阶段文档和参考图已从当前树移除，可从 [cc33325](https://github.com/RollingL/HDR_preview/tree/cc33325) 找回。Git 历史保留；当前源码、测试、脚本、依赖锁和文档不依赖旧电脑。仓库保持私有，个人/内部使用；项目发行许可尚未指定。
