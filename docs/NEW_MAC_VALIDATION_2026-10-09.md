# 新 Mac 环境验证 — 2026-10-09

本文件是 0.5.10 在这台新 Mac 上的历史验证记录，不作为当前 0.5.11 或其他新机器的验证结果。当前发布与实机状态见 [PROJECT_STATUS](PROJECT_STATUS.md)。

## 来源与范围

- 从 GitHub `RollingL/HDR_preview` 的 `main` 全新克隆，提交 `0078fec922a1779fccfd93fb2646805896843f86`；按交接要求读完六份入口文档后检查，工作树干净。
- 程序仍为 0.5.10。`src/`、`tests/`、`CMakeLists.txt` 和 Mac 构建脚本与已验收程序提交 `b079df1` 无差异；本次没有修改源码、测试、依赖锁或脚本。
- 本次仅恢复环境、编译和验证。0.5.10 的既有实机验收结论保留，开发继续暂停，不执行历史计划。

## 本机环境

| 项目 | 本次实际值 |
|---|---|
| 机器 | Mac mini，Mac18,5，Apple M6，12 核 CPU / 12 核 GPU，16 GiB 内存 |
| 架构 / 系统 | 原生 arm64；macOS 27.0.1（26A434） |
| 编译工具 | Command Line Tools；Apple Clang 21.0.0（clang-2100.3.34.2）；SDK 27.0 |
| 构建 | CMake 4.4.3、Ninja 1.13.2、Release、四路构建 |
| 依赖 | Qt 6.11.2、OpenImageIO 3.1.17.0；项目内独立 `.tools/env` |
| 显示环境 | DELL U3223QE，3840×2160，逻辑 1920×1080 @ 60 Hz；Cocoa 截图 DPR 2 |
| 锁文件 SHA-256 | `44ce1d8cc1050df5aa0699c1f84097d716037c7fd5667a8e09dc120be241aca7` |

`scripts/bootstrap-macos.sh` 成功安装 131 个固定包；逐一核对已安装包元数据的 URL 和 MD5，与 explicit 锁文件完全一致。脚本按预期修复 libheif 的 Homebrew 绝对链接并重新签名，`codesign --verify` 通过。未复制旧机器工具环境或用户数据。

## 本次验证结果

| 检查 | 结果 |
|---|---|
| `scripts/build-macos.sh`，正常本机权限 | Release 配置、编译成功；CTest **22/22 组通过，55.07 秒** |
| CTest 图库 / 文件操作 | 39 / 16 项通过，无失败或跳过 |
| 原生 Cocoa 二维预览 | `hdr_preview_tests`：15 通过，0 失败，0 跳过 |
| 原生 Cocoa 环视 | `hdr_panorama_tests`：7 通过，0 失败，0 跳过 |
| 原生 Cocoa 扫描专项 | 7 通过，0 失败，0 跳过（含初始化、清理） |
| 原生 Cocoa 文件操作 | 16 通过，0 失败，0 跳过 |
| 原生真实界面截图夹具 | 退出码 0；18 帧，`platform=cocoa`、`success=true`、错误数组为空 |

扫描专项执行 `explicitRefreshRetiresUnavailableDirectoriesAndCaches`、`chosenDirectoryRefreshRetiresOnlyItsNonExcludedSubtree`、`explicitRefreshRetiresReadDeniedDirectory`、`canceledExplicitRefreshPreservesUnavailableIndexAndCache`、`passiveScanDoesNotRetireUnavailableIndex`。所有文件操作、权限和扫描用例使用临时数据。

CTest 内部有 11 项跳过：7 项仅适用于 Windows 的 junction 用例（root、thumbnails、work、job、nested、legacy、thumbnail-file），以及 offscreen 下的 1 项二维 GPU、3 项环视 GPU 用例。后四项已由上面的原生 Cocoa 测试补验通过；Windows junction 未在本机验证。

原生截图通过以下命令生成；已查看深色运行、浅色缩放后、列表及 960 宽窗口四张截图，未见主要控件缺失或重叠。小窗口详情通过滚动展示。截图夹具成功不等于所有按钮功能或 OS 拖放均已人工验收。

```sh
QT_QPA_PLATFORM=cocoa HDRSHELF_VISUAL_CAPTURE_DIR="$PWD/build-new-mac-validation/visual-review" ./scripts/run-macos.sh --smoke-test
```

## 首轮失败及环境限制

首轮在 Codex 执行沙箱内编译成功，但 CTest 16/22 通过、6 组失败（57.13 秒）：`gui_reset_smoke`、`single_instance`、`gui_duplicate_smoke`、`gui_duplicate_close_smoke`、`gui_smoke`、`gui_visual_capture`。日志显示本地 socket 受到限制，GUI 报 `QLocalServer::listen: Unknown error 1`。保留首轮日志后，使用正常本机权限重跑同一构建脚本，22/22 全部通过；没有为绕过限制修改程序。

CMake 提示缺少可选 WrapVulkanHeaders，未阻断构建；项目使用的原生 OpenGL GPU 回归通过。未为此增加依赖。

## 证据与边界

当时本地原始记录位于 Git 忽略的 `build-new-mac-validation/`。该旧目录已于 2026-10-21 工作区整理时移除；下面为当时的文件清单，本文件保留验证结果，不表示原始日志仍在当前工作区：

- `environment.txt`、`hardware.txt`、`dependencies.txt`、`installed-packages.json`、`lock-verification.txt`、`bootstrap.log`。
- `build-ctest.log`、`sandbox-Testing/`：首轮沙箱结果。
- `build-ctest-native-permissions.log`、`passed-Testing/`：正常权限完整回归。
- `cocoa-preview.txt`、`cocoa-panorama.txt`、`cocoa-scan.txt`、`cocoa-file-operations.txt` 及对应控制台日志、退出码。
- `visual-review/`：18 张原生界面截图、`geometry.json`、`status.txt`。

**实现：**没有变更。**自动化：**本次新 Mac 环境、编译、回归及原生界面/GPU 检查通过。**实机验收：**没有新增用户人工验收；不替代原 0.5.10 Windows 验收。

未触发 Windows CI，未重新下载、打包或替换原 Windows Release；未测试 Windows ACL/junction、跨应用系统拖放、真实回收站操作、多屏/DPI 组合或大型真实素材性能。文件操作测试使用现有临时夹具，不能据此宣称系统回收站人工验收完成。真实用户素材和图库未参与测试；16 GiB 本机通过小型夹具不代表已验证 32K 素材的内存余量。

接手完成，等待用户新需求。
