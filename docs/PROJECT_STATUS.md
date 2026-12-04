# 当前项目状态

更新日期：2026-12-04

## Windows 便携包 0.5.13

- 0.5.12 验证版的软件更新触发用户实机卡巴斯基告警 `PDM:Trojan.Win32.Generic`。按用户要求移除软件更新入口、运行时脚本、自动安装和更新清单生成。
- 已收藏素材的图库缩略图和详情都显示黄色实心五角星。macOS 原生界面点击收藏验证通过。
- 提交 `b6fcb8f` 的 [Windows CI](https://github.com/RollingL/HDR_preview/actions/runs/47301510813) 通过 24 组测试、隔离环境便携启动和解码自检，完成打包。
- [Windows x64 便携包](https://github.com/RollingL/HDR_preview/actions/runs/47301510813/artifacts/15824528580) 已下载校验 ZIP 完整性、x64 程序、版本和构建提交。包内未发现旧更新脚本和清单。ZIP 的 SHA-256 为 `c039875cfdcdb51b735365055cd673f92a7bb3089adfb02dbab12d3bf99bd363`。
- Windows 实机上的卡巴斯基复测待确认。

## 公用素材与收藏按钮

- 实现：左侧“公用素材”位于“文件查重”上方。设置可保存共享目录，图库支持浏览、筛选和双击预览目录及子目录中的 HDR/EXR。从本地素材右键复制后自动刷新，同名文件保留在共享目录。
- 素材详情的收藏按钮在已收藏时显示黄色实心星。已在 macOS 界面点击验证。
- 自动化：macOS Release 构建成功，CTest 22/22 组通过。新增临时目录测试验证路径保存与切换、离线状态、预览和缩略图、复制后刷新，以及并发同名复制只保留一个完整目标。原生 Cocoa 公用素材、二维预览及环视测试通过。
- Windows 自动化：`c3352bb` 的 [Windows CI](https://github.com/RollingL/HDR_preview/actions/runs/47265066965) 通过 24/24 组测试，完成便携启动、解码和打包。公用素材的四个新增用例均通过。
- [Windows x64 便携包](https://github.com/RollingL/HDR_preview/actions/runs/47265066965/artifacts/15809168255) 已下载核对 ZIP 完整性、x64 程序和 `BUILD_INFO.txt` 提交号。包内 ZIP 的 SHA-256 为 `b109212b830966e19d4b9270dacd75c5e0f8389d2416a5e4113b63821f47c77f`。
- 实机验收：真实服务器共享目录仍待验证。

## macOS 开发基线验证（2026-12-03）

- 从 GitHub `main` 全新克隆，验证提交 `f6713a184dc0264b55d0dc6af67ffc6c43f56d49`。程序和构建配置与 `v0.5.11` 一致。
- 本机为原生 arm64、macOS 27.2.1（26B131）、Apple Clang 21.0.0、SDK 27.2。恢复项目内 `.tools/env`，131 个包的 URL 和 MD5 与锁文件一致。沙箱内下载因 DNS 失败，正常权限下恢复成功；依赖安装后重建了 `gdk-pixbuf` 加载器缓存。
- `scripts/build-macos.sh` 的 Release 构建成功，CTest **22/22** 组通过（104.65 秒）。CTest 跳过 7 个 Windows junction 用例和 4 个需要原生窗口的 GPU 用例。原生 Cocoa 补跑二维预览 15 项和环视 7 项，均通过，覆盖了 4 个 GPU 用例。
- 基线提交 `f6713a1` 的 [Windows CI](https://github.com/RollingL/HDR_preview/actions/runs/46461762619) 在编译前取消。[v0.5.11 发布 CI](https://github.com/RollingL/HDR_preview/actions/runs/39363374667) 的 24/24 组为发布包的自动化证据，0.5.11 仍待 Windows 实机验收。

## Claude Code 交接

- 从 GitHub 私有仓库 `main` 接手。[CLAUDE.md](../CLAUDE.md) 导入共享约定，[HANDOFF](HANDOFF.md) 提供首次接手步骤、提示词、开发验证入口和源码地图。
- 交接前的文档基线为 `6627df8`。本轮整理交接入口和文档引用，发布与实机证据仍见下文。执行文档链接、导入目标及 Git 差异检查。

## 当前发布：0.5.11

- **实现：**已合入 GitHub main。Windows 右键“打开所在文件夹”使用原生 Shell API、后台解析路径；包含审计修复、收藏切换最近页修复和实测性能优化。
- **自动化：**发布源码 `52cfab1` 的 Mac CTest 22/22（64.09 秒）、[Windows CI 39363374667](https://github.com/RollingL/HDR_preview/actions/runs/39363374667) 24/24（95.30 秒），新增路径回归 8/8 无跳过。隔离 PATH 启动/解码、ZIP CRC、版本与提交核对通过。其他跳过项和首轮编译失败的修正见 [发布记录](RELEASE_0.5.11.md)。
- **发布：**[v0.5.11](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.11) 保存 Windows 便携 ZIP、SHA-256 与验证归档；源码标签 `52cfab10769c136c8979104201af65b7c28f6048`。后续文档提交 `196dd98` 的 [main CI 39364149649](https://github.com/RollingL/HDR_preview/actions/runs/39364149649) 构建、测试和打包也已通过，没有替换已发布包。
- **实机验收：**尚无用户对 0.5.11 的确认；CI 路径测试拦截最终打开文件夹接口，不能代替 Windows 11 的真实 Explorer 窗口验收。用户 E 盘、网络盘、DPI、拖放、回收站及 Windows/外置盘性能均无本版新增实机结论。
- **后续：**等待用户实机反馈或新需求，不自动执行历史 TODO 或 Phase 6。接手与新需求流程见 [HANDOFF](HANDOFF.md)。

## 最后用户实机验收：0.5.10

用户于 **2026-10-08** 确认 0.5.10 实机验收通过，程序源码为 `b079df1c6b629fcfcfed2084c39a6508dd4efcdb`。原 [v0.5.10 Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.10) 的程序包、校验及验证归档保留，具体清单见 [HANDOFF](HANDOFF.md)。该确认不延伸到 0.5.11。

当时 Mac CTest 22/22（60.60 秒）、[Windows CI 37746394788](https://github.com/RollingL/HDR_preview/actions/runs/37746394788) 22/22（87.86 秒）；Windows 三项临时 ACL 场景实际执行通过，既有平台/GPU 跳过保留于验证归档。没有补造未提供的 DPI、驱动或性能数值。

## 证据与维护入口

| 记录 | 范围与时间边界 |
|---|---|
| [RELEASE_0.5.11](RELEASE_0.5.11.md) | 2026-10-20 发布源码、Mac/Windows 自动化、包大小/哈希、实机待验收边界 |
| [AUDIT_FIXES_2026-10-09](AUDIT_FIXES_2026-10-09.md) | 审计修复、Windows 内存核验及最近页导航修复；当时是未发布修复分支，现已纳入 0.5.11 |
| [PERFORMANCE_2026-10-09](PERFORMANCE_2026-10-09.md) | 本机 SSD 合成素材的前后测量、原始文本与复现步骤；无外置盘或 Windows 性能测量 |
| [NEW_MAC_VALIDATION_2026-10-09](NEW_MAC_VALIDATION_2026-10-09.md) | 新 Mac mini M6 环境、CTest 22/22（55.07 秒）、原生 Cocoa 专项、首轮沙箱失败与跳过 |
| [NEW_MAC_SETUP](NEW_MAC_SETUP.md) | 其他新机器的工具/锁定依赖恢复和独立验证入口 |
| [REGRESSION_CHECKLIST](REGRESSION_CHECKLIST.md) / [RECOVERY](RECOVERY.md) | 后续回归选择、文件安全和用户数据恢复 |

更早交接与整理细节保存在 [整理前状态记录 196dd98](https://github.com/RollingL/HDR_preview/blob/196dd98/docs/PROJECT_STATUS.md)；旧阶段文档与参考图可从 [cc33325](https://github.com/RollingL/HDR_preview/tree/cc33325/docs) 恢复。历史命令与“下一步”不构成新任务。

当前删除与扫描规则以 [PROJECT_CONTEXT](../PROJECT_CONTEXT.md) 和 [HANDOFF](HANDOFF.md) 为准：主动清理仅影响授权范围内的软件记录/缩略图，源素材、根目录配置和独立历史按约定保留；被动发现离线不清理。

## 工作区与文档整理（2026-10-21）

- 移除五个已忽略的旧实验目录：`build-audit-cache`、`build-audit-duplicates`、`build-audit-validation`、`build-new-mac-validation`、`build-performance`。删除前确认无跟踪文件、符号链接或用户数据库；实验源码副本可由 Git、现有基准源码和已保存的计时补丁还原，合成素材标识及哈希已核对。
- 五目录的 `du -sk` 合计从 **393,884 KiB** 降至 **0**；其内部 `.DS_Store` 随目录清理，其他三个 `.DS_Store` 另清理 **60 KiB**。这是删除前的目录占用统计，不承诺 APFS 实际可用空间增加相同数值。
- 保留当前 `build/`、`.tools/`、源码、测试、脚本、依赖锁、性能原始文本/补丁、用户数据及凭据；未改程序版本或重新发布包。
- 删除已过时的独立计划文档，保留的新需求流程合并至 HANDOFF，产品范围合并至 PRODUCT。当前状态集中于本文件，历史测试细节由上表对应记录保存。
- 本轮仅执行文档链接、入口/打包引用、差异范围及 `git diff --check` 静态检查；没有重新构建或运行程序回归，也没有新增用户实机验收。
