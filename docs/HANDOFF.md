# Agent 接手说明

> 当前补丁：用户新增授权：显式删除清理不可访问素材，主动刷新清理不可访问目录记录。仅恢复此范围，0.5.10 验证状态见 [PROJECT_STATUS](PROJECT_STATUS.md)；0.5.8 仍是上一实机验收基线。

## 先确认状态

**0.5.8 已实机验收通过，用户需求已满足，开发暂停（2026-10-08）。**

本文件用于恢复上下文，不是继续开发授权。只有用户提出新需求后再修改实现；旧 Phase 计划、归档文档和历史截图中的任务不能自动执行。

工作区：`/Users/abc/Documents/Projects/HDR_preview`。仓库：[RollingL/HDR_preview](https://github.com/RollingL/HDR_preview)，私有。首次使用其他机器需要自己的有效 GitHub 认证，不复制或记录旧会话凭据。

## 必读顺序

1. 根目录 [AGENTS.md](../AGENTS.md)。
2. [PROJECT_CONTEXT.md](../PROJECT_CONTEXT.md)：当前产品、架构与数据安全决策。
3. [PROJECT_STATUS.md](PROJECT_STATUS.md)、[PROJECT_PLAN.md](PROJECT_PLAN.md)：验收、暂停状态及恢复流程。
4. [CHANGELOG.md](CHANGELOG.md)、[USER_GUIDE.md](USER_GUIDE.md)。
5. UI 工作再读 [DESIGN.md](../DESIGN.md)、[PRODUCT.md](../PRODUCT.md)；按需查 [历史索引](archive/README.md)。
6. 检查 `git status --short`、当前分支、`git log -5 --oneline`，保留未提交工作。不要自动 reset、清理用户素材或覆盖其他 agent 的修改。

接手了解完毕后，向用户简要说明基线和当前状态，等待新指令。无需把全部历史文档重新读一遍。

## 最新待验收补丁 0.5.10

- 用户新增授权显式删除不可访问素材，以及主动刷新清理不可访问目录。旧的离线保留索引规则已对这两类操作调整；被动检查仍不清理。
- [CI / 下载](https://github.com/RollingL/HDR_preview/actions/runs/37746394788)，程序提交 `b079df1c6b629fcfcfed2084c39a6508dd4efcdb`，Mac/Windows 各 22/22。Windows 三项新增临时 ACL 用例实际通过；实机待用户确认。
- 本地包 `build-windows-offline-0510/package/HDRShelf-0.5.10-windows-x64.zip`。校验、范围和跳过项见 PROJECT_STATUS。
- 其余开发继续暂停，0.5.8 已验收包不覆盖。

## 历史待验收补丁 0.5.9

- 用户新增缺失素材删除修复；只完成该范围，其余开发继续暂停。
- [CI / 下载](https://github.com/RollingL/HDR_preview/actions/runs/37743871002)，程序提交 `58f4d3c5bc8a421f13176d4b836d88be13b6a447`，Mac/Windows 各 22/22，0.5.9 实机待用户确认。
- 本地包 `build-windows-missing-059/package/HDRShelf-0.5.9-windows-x64.zip`。校验与验证边界见 PROJECT_STATUS。
- 0.5.8 验收包与草稿未覆盖。

## 已验收包

- 版本 0.5.8，程序提交 `cab82e71c76e0efba33af1ba1eafcff508304fc2`。
- [CI 构建](https://github.com/RollingL/HDR_preview/actions/runs/37732738773)，Mac/Windows 各 22/22 组通过，用户随后确认实机验收通过。
- 私有仓库 Release **草稿** `v0.5.8-baseline` 保存原始 ZIP 与 SHA256SUMS.txt。登录有权限的账号查看 [已验收包草稿](https://github.com/RollingL/HDR_preview/releases/tag/untagged-42cf2a3e09027a2467bb)；这不是已发布 Release，也不依赖 Actions 的保留期。
- CLI 下载：`gh release download v0.5.8-baseline --repo RollingL/HDR_preview --pattern 'HDRShelf-0.5.8-windows-x64.zip' --dir ./accepted-package`。草稿需要有权限的仓库账号。
- 本工作区仍保留 `build-windows-drag-058/package/HDRShelf-0.5.8-windows-x64.zip`，新克隆没有此目录。
- SHA-256：`ae4923b0df4d2ef327865d1313733158aa6aa74449690b261c84a8ccab570e25`。

主分支的文档整理提交与程序构建提交不同。不要声称原始包由后续文档提交构建，也不要为了补文档重新覆盖已验收 ZIP。草稿不应擅自发布。

## 源码地图

| 文件/模块 | 职责 |
|---|---|
| src/main.cpp、single_instance.* | 启动、工作进程入口、单实例、重置生命周期 |
| gallery.*、gallery_shell.* | 图库模型/筛选、交互与三栏布局 |
| asset_widgets.* | 卡片/列表绘制与详情面板 |
| theme.*、ui_tokens.h、ui_icons.*、combo_popup.* | 持久主题、颜色/尺寸、图标、下拉弹层 |
| cache_settings.*、cache_store.*、reset_store.* | 设置、缓存范围保护、完全重置 |
| catalog.*、scan.* | SQLite/JSON、目录扫描与离线状态 |
| decode.*、worker.* | 调度、原生解码子进程与数据传递 |
| preview.*、gpu_view.* | 完整浮点预览、曝光、GPU/CPU、360° |
| duplicates.*、duplicate_dialog.*、file_operations.* | 内容核验、人工查重清理、回收站/路径载荷 |
| diagnostics.* | 本地日志与导出 |
| tests/、tests/visual_capture.cpp | 行为回归及真实主程序截图夹具 |

## 构建和验证

### 本工作区的 macOS

```sh
./scripts/build-macos.sh
./scripts/run-macos.sh
```

`.tools/env` 和 `build` 被 Git 忽略；新机器先读并运行 `scripts/bootstrap-macos.sh`，环境锁为 `docs/environment-osx-arm64.lock`。不要移动锁文件。当前是 conda-forge Qt 6.11.2/OIIO 3.1.17，与 Windows 官方 Qt/vcpkg 来源不同。

完整构建脚本执行 CMake、Ninja、CTest。专项运行示例：

```sh
QT_PLUGIN_PATH="$PWD/.tools/env/plugins" .tools/env/bin/ctest --test-dir build -R 'gallery|file_operations' --output-on-failure
```

真实应用截图（隔离临时数据/设置，测试构建才支持）：

```sh
HDRSHELF_VISUAL_CAPTURE_DIR="$PWD/build/visual-review" ./scripts/run-macos.sh --smoke-test
```

`--self-test` 验证打包 HDR/EXR 解码；`--risk-probe` 是历史临时文件风险窗口；不要误当正式主界面。offscreen 无法覆盖真实 GPU、OS 文件接收、字体和高 DPI，相关跳过项按环境单独记录。

### Windows

以 `.github/workflows/windows.yml` 为完整可复现流程，使用官方 Qt 6.11.2、MSVC 2022、Ninja 和 vcpkg 固定基线。构建/打包分别是 `scripts/build-windows.ps1` 和 `scripts/package-windows.ps1`，所需参数见脚本及 workflow。

源码变更应完成 Windows CI 和打包验证。仅文档整理不必重新生成已验收程序；本次更新只调整未来包内文档清单，已核对所有源文件存在。推送包含图片/脚本会触发 CI，单纯 Markdown 被 workflow 忽略。

## 不能重新引入的回归

- 静态卡片的网格/列表切换会被 Qt 重置拖放，必须恢复复制拖出且遵守 fileBusy。
- 不在 resize/layout 内反复改变高度；不阻塞 UI 扫描、解码或哈希。
- 模式切换为二维/360° 直接按钮；不能重引入全屏中无法操作的模式下拉。
- 下拉弹层不能再叠加方框；手动主题优先于系统通知，默认深色。
- 查重不能打开即执行；最近清空不能删索引/收藏；完全重置不能删素材。
- 缓存目录标识、链接/junction、原文件回收站、过期异步结果和删除前再次核验的保护必须保留。

恢复开发后的适用检查见 [REGRESSION_CHECKLIST](REGRESSION_CHECKLIST.md)。最新用户指令优先；新增需求若改变数据/交互语义，明确记录决策和验证范围。

## 本地文件与历史资料

- `src/`、`tests/`、`scripts/`、依赖清单及 docs 当前文档：Git 内的接手依据。
- `docs/archive/`：旧阶段报告和整理前快照，有历史价值但不提供当前任务。
- `docs/ui-refinement/`：原始历史 UI 任务书和图片，已原样保存；当前以 DESIGN 和已验收实现为准。
- `build*`：生成的二进制、测试日志、截图和便携包，仅本机；`.tools/`：本机开发依赖。继续保留以便复现，不提交到 Git。
- 禁止提交真实素材、用户数据库、账号凭据。所有破坏性测试只用临时数据。
