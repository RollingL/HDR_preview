# HDR Shelf / HDR 素材库

面向 Windows 11 x64 的离线 HDRI 预览与管理工具。C++20、Qt 6 Widgets、OpenImageIO、SQLite；Mac 用于开发与验证。

> Phase 1–3 已通过用户 Windows 11 实机验收。Phase 4.2 与 Phase 5 本轮实机验收已通过；Phase 5.1 功能已于 2026-09-30 全部实机验收通过。0.5.5 完成全屏模式按钮、新参考图配色、品牌偏左与微软雅黑优先字体，Mac/Windows 自动化通过，Windows 11 实机复验待执行，见 [本轮验收](docs/UI_STYLE_ACCEPTANCE_0_5_5.md)。自动化与实机状态分别记录于 [项目状态](docs/PROJECT_STATUS.md)。

## 文档导航

- [开发阶段与验收](docs/PROJECT_PLAN.md)
- [当前状态、验证证据与下一步](docs/PROJECT_STATUS.md)
- [项目背景与已确定决策](PROJECT_CONTEXT.md)
- [开发约定](AGENTS.md)

## 目标能力

多目录索引、HDR/普通 EXR 缩略图、二维浮点预览、曝光与 SDR 显示、搜索筛选排序、收藏、原生复制拖放、回收站删除、完全重复文件识别与人工清理。复杂 EXR、材质球、视觉相似搜索不在首版范围。

## Mac 开发环境

本机工具安装在被 Git 忽略的 `.tools/env`，不需要系统管理员权限。Homebrew 标准安装需要管理员密码，因此验证环境使用 conda-forge 的隔离二进制依赖；此环境不是 Windows 分发包。

```sh
./scripts/build-macos.sh
./scripts/run-macos.sh
```

首次环境安装及版本锁定见 `scripts/bootstrap-macos.sh` 和 `docs/environment-osx-arm64.lock`。本地构建默认 Release，测试使用 offscreen 平台。

## Windows

正式目标：Windows 11 x64，MSVC 2022、CMake、Ninja、Qt 6.11.2。OpenImageIO 使用 vcpkg manifest 固定基线。自动化流程见 `.github/workflows/windows.yml`；构建与打包脚本在 `scripts/`。

私有仓库：[RollingL/HDR_preview](https://github.com/RollingL/HDR_preview)。

[下载 Windows 测试包（0.5.5）](https://github.com/RollingL/HDR_preview/actions/runs/37719311796)：登录后在 Artifacts 下载 `HDRShelf-windows-x64`，解开产物及内部 ZIP，先退出旧版再运行 `HDRShelf.exe`。本轮步骤见 [反馈验收](docs/UI_STYLE_ACCEPTANCE_0_5_5.md)，改动、截图与验证边界见 [交付说明](docs/UI_STYLE_REPORT_0_5_5.md)。Mac/Windows CTest 各 19/19 通过；Windows 11 实机复验待执行，0.5.1 仍为已确认功能基线。

实机验收必须涵盖资源管理器复制拖放、回收站、长路径、高 DPI、干净系统运行。未完成这些测试之前不宣称可发布。

新版检查步骤见 [界面重构](docs/UI_REFACTOR_ACCEPTANCE.md)，[索引与缓存恢复](docs/RECOVERY.md)。

## 当前功能

添加多个素材目录、排除子目录、手动增量扫描；缩略图网格/列表切换与尺寸调节；名称/路径搜索，格式/分辨率/收藏筛选，目录树导航；名称/尺寸/大小/时间排序；多选收藏和详情；双击简易曝光预览。Phase 3.1 使用完整原图，支持 GPU 曝光、缩放/平移、适应/100%/全屏和自动曝光；移除上一张/下一张与区域切换。支持固定 4 路缩略图、素材子目录、最近预览和明显的丢失提示。Phase 4.1 文件操作仅保留右键菜单与复制拖放；Phase 4.2 “文件查重”弹出窗口按组显示缩略图、文件名和明亮路径，支持右键及跨组勾选清理，详情按需打开。每组至少保留一份，清理前重新核验。回收站成功后移出图库；丢失记录可右键移除；点击丢失提示可显示全部丢失/离线素材。筛选和排序有独立标签。同一用户仅运行一个主程序，再次启动会激活已有窗口。

[Phase 3.1 改进与测试步骤](docs/UX_PERFORMANCE_REVISION.md)、[Phase 2 测试步骤](docs/PHASE_2_ACCEPTANCE.md)、[Phase 3 测试步骤与显示边界](docs/PHASE_3_ACCEPTANCE.md)。旧风险窗口可用 `HDRShelf --risk-probe` 打开。

Phase 5 预览新增“360° 环视”：适用于 2:1 经纬度全景 HDR/EXR，支持拖动旋转、滚轮调整视角及曝光。需要 OpenGL 3.3；图库底部可导出诊断，缩略图容量检查在后台执行。

## 数据与安全约定

应用只建立索引，不移动原始素材。收藏备份独立于可重建缓存。删除只调用回收站，失败不改为永久删除。诊断日志可能含本地路径，导出由用户主动触发。应用运行时不联网、不上传素材。

## 许可

项目发行许可尚未由所有者指定，默认内部使用。第三方库保留各自许可；Windows 分发前需打包所选依赖的许可证及对应版本信息。Mac conda 环境包含额外图像库，不得直接打包作为精简发行依赖。

Phase 5.1：自动曝光改为开关，取消曝光重置；Ctrl + 滚轮调节缩略图，收藏显示右上角星标；右键收藏、刷新所选及局部目录扫描；↑／↓ 选择排序方向。
