# Agent 接手说明

## 当前状态

**当前发布版本 0.5.11，已合入 main，尚待用户实机验收。** 发布、自动化与包校验见 [0.5.11 记录](RELEASE_0.5.11.md)。0.5.10 已验收原包保留。当前没有自动接续的功能任务。接手、恢复环境与整理文档不代表允许实施历史 TODO 或 Phase 6。

唯一交接来源为私有仓库 [RollingL/HDR_preview](https://github.com/RollingL/HDR_preview)。不依赖旧 Mac、旧聊天或本地构建目录。新 Mac 初始化见 [NEW_MAC_SETUP.md](NEW_MAC_SETUP.md)；仓库可克隆到任意合适目录。

## 接手顺序

1. 阅读根目录 [AGENTS.md](../AGENTS.md)。
2. 阅读 [PROJECT_CONTEXT.md](../PROJECT_CONTEXT.md)、[PROJECT_STATUS.md](PROJECT_STATUS.md)。
3. 阅读本文件和 [NEW_MAC_SETUP.md](NEW_MAC_SETUP.md)，需要了解用户操作时查 [USER_GUIDE.md](USER_GUIDE.md)。
4. 检查 `git status --short`、当前分支、`git log -5 --oneline`，保留未提交工作；不得自动 reset 或覆盖其他 agent 修改。
5. 向用户简要说明基线和环境现状，等待新需求。获得新需求后再按范围读源码和 [REGRESSION_CHECKLIST.md](REGRESSION_CHECKLIST.md)。UI 工作另读 [DESIGN.md](../DESIGN.md)、[PRODUCT.md](../PRODUCT.md)。

## 收到新需求后

1. 确定范围、验收标准和文件所有权，保护源素材与既有交互；产品范围见 [PRODUCT](../PRODUCT.md)。
2. 新机器先按 NEW_MAC_SETUP 建立环境并运行基线回归，单独记录机器与结果；旧机器的通过结果不能代替新机验证。
3. 按影响范围实施并运行必要行为测试；源码变更执行 Windows CI、检查便携包，再交用户实机验收。
4. 更新 PROJECT_STATUS、CHANGELOG；架构或交互语义变化同步 PROJECT_CONTEXT。分清实现、自动化通过与用户实机验收，外置盘和目标 Windows 性能需独立测量。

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

源码与自动化用例、依赖锁、脚本、当前文档由 Git 保存；已验收二进制和验证记录由私有 Release 保存。`.tools/`、`build*`、运行数据库、缓存、日志、凭据与真实素材不迁移入仓库。

版本与包内说明保持一致；不以 Mac 或 offscreen 测试代替 Windows 实机结论。等待用户新需求，不自动执行历史计划。
