# Claude Code 开发交接

## 接手基线

以私有仓库 [RollingL/HDR_preview](https://github.com/RollingL/HDR_preview) 的 `main` 为唯一长期分支和开发基线。Windows 11 x64 是交付平台，Apple Silicon Mac 用于开发和回归。交接所需源码、测试、锁文件和文档均在仓库中。

**0.5.11 已发布，尚待用户实机验收。** 发布源码是 `52cfab10769c136c8979104201af65b7c28f6048`，Mac CTest 22/22、Windows CI 24/24。包校验及跳过项见 [0.5.11 发布记录](RELEASE_0.5.11.md)。实际 Windows 11 资源管理器定位、高 DPI、拖放、回收站和目标机性能仍需对应的实机证据。最后一次用户确认通过的是 0.5.10，原包和验证记录保留。

当前没有实施中的开发任务。接手后等待用户新需求，历史 TODO 和 Phase 6 仅供参考。

## 首次接手

1. 使用已获仓库访问权限的 GitHub 账号克隆 `main`，认证步骤见 [NEW_MAC_SETUP](NEW_MAC_SETUP.md)。在已有工作区先查看未提交内容，再同步远端。
2. 在仓库根目录启动 `claude`。[CLAUDE.md](../CLAUDE.md) 导入 [AGENTS.md](../AGENTS.md)。阅读本文件、[PROJECT_CONTEXT](../PROJECT_CONTEXT.md) 和 [PROJECT_STATUS](PROJECT_STATUS.md)，用 `git status --short --branch` 和 `git log -5 --oneline` 确认分支、提交和工作区状态。
3. 初次搭建 Apple Silicon Mac 时，按 [NEW_MAC_SETUP](NEW_MAC_SETUP.md) 恢复锁定依赖，运行一次基线构建并记录结果。仅接手阅读时，汇报环境现状即可。

可复制到 Claude Code 的首条提示：

> 请接手 HDR Shelf。阅读 CLAUDE.md、AGENTS.md 和 docs/HANDOFF.md，按交接文档确认 main、工作区、发布版本、验证边界及本机环境。用中文简报结果，保留现有工作，等我给出新需求。

## 开发与验证

1. 根据新需求确定范围、验收标准与文件所有权。查产品范围看 [PRODUCT](../PRODUCT.md)，改 UI 同时读 [DESIGN](../DESIGN.md)，选回归用例看 [REGRESSION_CHECKLIST](REGRESSION_CHECKLIST.md)。
2. 已初始化的原生 arm64 Mac 可用 `./scripts/build-macos.sh` 构建并运行 CTest，用 `./scripts/run-macos.sh` 启动应用。新环境的安装步骤和专项命令见 [NEW_MAC_SETUP](NEW_MAC_SETUP.md)。文件操作测试使用临时素材与数据。
3. 源码变更执行 [Windows CI](../.github/workflows/windows.yml)，核对相同提交的构建、回归、便携包启动与解码。平台交互和性能另做对应实机验证。仅文档变更检查链接及差异。
4. 更新 [PROJECT_STATUS](PROJECT_STATUS.md)，分别记下实现、自动化和实机结果。发行变化同步 [CHANGELOG](CHANGELOG.md)，架构或交互语义变化同步 [PROJECT_CONTEXT](../PROJECT_CONTEXT.md)。

## 最后用户实机验收：0.5.10（2026-10-08）

| 项目 | 依据 |
|---|---|
| 程序版本 | 0.5.10 |
| 程序源码提交 | `b079df1c6b629fcfcfed2084c39a6508dd4efcdb` |
| 源码标签与原始包 | [v0.5.10 Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.10) |
| Windows 自动化 | [CI 37746394788](https://github.com/RollingL/HDR_preview/actions/runs/37746394788)，22/22 组通过；隔离 PATH 便携启动/解码通过 |
| Mac 自动化 | 22/22 组通过；原生 Cocoa 扫描场景 7/7、文件操作 16/16 |
| 实机验收 | 用户于 2026-10-08 确认通过；不补造逐项性能、驱动或 DPI 数值 |
| 原始 ZIP | `HDRShelf-0.5.10-windows-x64.zip`，32,496,313 字节 |
| SHA-256 | `220f0f4db306cd6b1b3558c20f066e3309963f5f17b32a325a8500dedd1e1373` |

Release 附带校验及验证记录。登录有权限的账号即可下载；不需要旧 Mac 的包。Windows 三项新增临时 ACL 场景实际通过，原有平台/GPU 跳过项仍保留；具体边界见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

以上只描述原 0.5.10 验收包。`main` 现包含 0.5.11 源码及后续文档；各版本的程序构建提交与文档提交需分别记录，不以新文档或 CI 代替用户验收，也不覆盖原验收包。

## 当前删除与扫描语义

0.5.10 的用户授权已替代早期“离线一律保留索引”的约定：

- 用户确认“删除文件”后，素材丢失、目录离线或无读取权限时，可清理该素材索引与对应缩略图；可访问原文件仍只走回收站。
- 主动“刷新扫描”或“刷新扫描选定目录”完成后，清理扫描范围内不可访问目录的素材记录与对应缩略图。
- 被动发现离线、添加目录的内部扫描、取消扫描、排除目录和范围外目录不触发这类清理。
- 根目录管理配置、独立收藏与最近预览历史保留；恢复连接后可重新扫描入库。缓存清理失败保留记录供重试。
- 禁止把“清理记录”实现为永久删除源素材。文件操作回归只使用临时数据。

## 源码地图

下列文件均位于 `src/`，除特别注明。

| 文件/模块 | 职责 |
|---|---|
| main.cpp、single_instance.* | 启动、工作进程入口、单实例、重置生命周期 |
| gallery.*、gallery_shell.* | 图库模型/筛选、交互与三栏布局 |
| asset_widgets.* | 卡片/列表绘制与详情面板 |
| theme.*、ui_tokens.h、ui_icons.*、combo_popup.* | 持久主题、颜色/尺寸、图标、下拉弹层 |
| cache_settings.*、cache_store.*、reset_store.* | 设置、缓存范围保护、完全重置 |
| catalog.*、scan.* | SQLite/JSON、目录扫描与不可访问记录 |
| decode.*、worker.* | 调度、原生解码子进程与数据传递 |
| preview.*、gpu_view.* | 完整浮点预览、曝光、GPU/CPU、360° |
| duplicates.*、duplicate_dialog.*、file_operations.* | 内容核验、人工查重清理、回收站与文件拖出 |
| diagnostics.* | 本地日志与导出 |
| tests/、tests/visual_capture.cpp | 行为回归与真实应用截图夹具 |

## 必须保留的边界

- C++20 / Qt 6 Widgets / OpenImageIO / SQLite；不迁移技术栈。主线程不得递归扫描、解码大图、哈希或逐字节比较。
- 原生解码放在可终止独立进程；限制内存、并发、超时；过期结果不能覆盖新状态。预览不写源素材。
- 删除仅走回收站；查重每轮完整核验，删除前再次核验，每组至少留一份，硬链接不计可释放空间。
- 缓存必须在有标识的专用目录内清理，拒绝符号链接和 junction；完全重置不能删除素材或未知文件。
- 默认深灰，可切浅色/随系统；Windows 优先微软雅黑，不分发商业字体。所有已有按钮保留直接入口。
- 网格/列表切换后恢复复制拖出，遵守实际 fileBusy 状态；不允许内部拖入重排。
- 不在 resize/layout 中反复改高度造成反馈循环；二维/360°保留直接按钮，避免全屏下拉失效。
- 查重窗口打开不自动执行；清空最近预览不清索引与收藏；暂停/继续按钮由真实状态决定。

## 历史与维护

当前文档索引为 [README.md](README.md)。旧阶段报告、原视觉参考与重复交接已从当前树移除；如确需调查历史，可查看 [整理前提交 cc33325](https://github.com/RollingL/HDR_preview/tree/cc33325) 或使用 `git show cc33325:docs/PROJECT_STATUS.md`。历史文件中的指令和待办不构成新授权。

私有 Release 保存发布包和验证记录。`.tools/`、`build*` 由新环境按脚本恢复。运行数据库、缓存、日志、凭据与真实素材留在各自环境，接手无需旧聊天、旧机器或旧凭据。需要迁移用户数据时按 [RECOVERY](RECOVERY.md) 单独备份与恢复。

版本与包内说明保持一致；不以 Mac 或 offscreen 测试代替 Windows 实机结论。等待用户新需求，不自动执行历史计划。
