# 当前项目状态

更新日期：2026-10-09

## 收藏切换最近预览修复（未发布）

- **复现与根因：**先进入“收藏”会启用“仅收藏”，切换最近页未清除它；最近记录没有收藏时显示为空。新增 `favoritesToRecentClearsFavoriteFilter` 在修复前复现 0 行（应为 1 行）。
- **实现：**`61ca26c` 进入最近页时取消“仅收藏”；进入后仍可手动开启。仅调整导航状态，不修改素材、收藏或历史数据，仍在 `fix/audit-regressions`。
- **自动化：**Mac Release 构建和 CTest 22/22（57.57 秒）；原生 Cocoa 最近页导航与清空历史专项 5/5，无跳过。[Windows CI 37910542425](https://github.com/RollingL/HDR_preview/actions/runs/37910542425) 23/23（93.21 秒），图库 46 项包含新增复现回归全部通过。Mac/Windows 内部平台、权限及 GPU 跳过范围与前轮相同；本次 Cocoa 专项无跳过。便携包隔离启动/解码、ZIP CRC、版本 0.5.10 与源码 `61ca26c` 核对通过。
- **验证包：**32,500,914 字节、97 条文件；SHA-256 `a9c8ba471bd99b32d4baff19d5d7e0561f1b487104a34c64ab92133f0ea2d89c`。仅为修复分支 CI 产物，未替换 Release。
- **实机验收：**尚无新增用户确认；0.5.10 原验收包与 main 保留。

## 本轮审计修复（未发布）

用户于 2026-10-09 授权按 ponytail full 修复审计问题。工作位于 `fix/audit-regressions`，原 main 和 v0.5.10 验收包保留，未推进历史计划。详细复现与边界见 [AUDIT_FIXES_2026-10-09](AUDIT_FIXES_2026-10-09.md)。

- **实现：**源码 `990918d` 修复扫描/选中刷新竞争、最近历史保护、目录配置与索引事务、孤儿任务回收、重复缓存检查和维护、查重删除缓存及坏 PNG 重建。无新依赖、schema 或版本变化。
- **Windows 内存限制：**未改生产实现的基线 CI 已验证实际 Job Object 预算及超限分配被拒绝；按用户要求不修复 Mac 特有的限制失败。
- **自动化：**Mac Release 构建、CTest 22/22（60.51 秒）；Cocoa 扫描/缓存专项 5/5、完整预览 15/15、截图 18 帧通过。[Windows CI 37908950391](https://github.com/RollingL/HDR_preview/actions/runs/37908950391) CTest 23/23（86.26 秒），便携包隔离启动/解码、ZIP CRC 和源码版本核对通过。平台/GPU/权限跳过及包哈希见审计修复记录。
- **实机验收：**本轮修复尚无新增用户验收；不沿用 0.5.10 的确认作为修复分支的验收。
- **下一步：**本轮实现及自动化已完成，等待用户新指令，不自动合入 main 或发布。

## 已验收基线：0.5.10，开发暂停

用户确认：“本轮修改实机验收通过。”当前需求已完成，后续在新 Mac 上从 GitHub 接手，不依赖旧电脑。

- **实现：**0.5.10，程序提交 `b079df1c6b629fcfcfed2084c39a6508dd4efcdb`。
- **自动化：**Mac CTest 22/22（60.60 秒）；原生 Cocoa 扫描专项 7/7、文件操作 16/16。Windows CTest 22/22（87.86 秒），图库 39 通过、文件操作 15 通过/1 Unix 链接跳过。
- **Windows 权限：**文件无读取权限、父目录无读取权限、主动刷新无权限目录三项临时 ACL 用例均执行通过。
- **实机验收：**用户确认 0.5.10 通过；不补造未提供的 DPI、驱动、性能测量值。
- **下一步：**新 agent 按 HANDOFF / NEW_MAC_SETUP 建立环境，等待新需求。其余开发继续暂停。

## 已验收程序与长期证据

| 项目 | 内容 |
|---|---|
| Release / 源码标签 | [v0.5.10](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.10)，私有仓库 |
| 原 Windows CI | [37746394788](https://github.com/RollingL/HDR_preview/actions/runs/37746394788) |
| 原始便携包 | `HDRShelf-0.5.10-windows-x64.zip`，32,496,313 字节、97 条文件 |
| SHA-256 | `220f0f4db306cd6b1b3558c20f066e3309963f5f17b32a325a8500dedd1e1373` |
| 验证归档 | Release 的 `HDRShelf-0.5.10-validation.zip`、`HDRShelf-0.5.10-mac-rebuild-validation.zip`、`SHA256SUMS.txt` |
| 包检查 | 隔离 PATH 启动/解码、ZIP CRC、版本和源码提交核对通过 |

Windows 原有平台/GPU 限制共 10 项跳过，详情保存在验证归档。截图为合成素材的自动化应用截图，不冒充用户实机证据。Release 保存原始已验收 ZIP，包内文档保留构建时状态；最新接手/验收结论看 main。本次整理没有重新编译或替换 Windows 验收程序。

## 当前必须保留的行为

显式“删除文件”可清离线/无权限素材的索引及缩略图；主动全库或选定目录刷新可清不可访问目录的记录。源文件、根目录配置、独立收藏/最近历史保留。取消、排除目录及扫描范围外不清理；缓存清理失败保留记录供重试。被动发现离线不会自动清理。

## 新 Mac 实际验证（2026-10-09）

- 从 GitHub main `0078fec` 全新克隆；Mac mini M6 / 16 GiB、原生 arm64、macOS 27.0.1、Apple Clang 21.0.0 / SDK 27.0。
- 按 NEW_MAC_SETUP 恢复 131 个锁定包，Qt 6.11.2 / OIIO 3.1.17.0；Release 编译、CTest **22/22（55.07 秒）**通过。
- 原生 Cocoa：二维预览 15/15、环视 7/7、扫描专项 7/7、文件操作 16/16，无跳过；真实界面截图夹具 18 帧成功。
- CTest 内部 7 项 Windows junction、4 项 offscreen GPU 跳过；4 项 GPU 已原生补验。首轮沙箱 socket 限制导致的 6 组失败及正常权限重跑结果均保留。
- 独立记录见 [NEW_MAC_VALIDATION_2026-10-09](NEW_MAC_VALIDATION_2026-10-09.md)。本次无源码或依赖变更，无新增用户实机验收，未触发 Windows CI 或替换 Release。接手完成，开发继续暂停，等待新需求。

## 新 Mac 交接整理

- 当前树仅保留源码、测试、资源、构建/环境脚本、依赖锁和有效文档；旧阶段报告与参考图从当前树移除，Git 历史 `cc33325` 可恢复。
- 修正 Apple Silicon 依赖锁为标准 `@EXPLICIT`，131 个固定包均带校验值；移除旧电脑路径。安装脚本检查 CLT 和锁文件，缺锁不静默重新求解不同依赖。
- GitHub 已保留 v0.5.10 Release 与对应 CI，删除 37 条被替代的 Actions 记录及其产物、旧 v0.5.8 草稿；保留当前有效的 vcpkg 依赖缓存。main 和 Git 历史保留。
- 旧 Mac 的 build 目录和 .tools 为可重建生成物；远端存档已核对，本轮清理全部 33 个生成目录（含独立迁移验证目录）。实际用户图库/设置位于工作区之外，不属于本次开发目录清理。
- **迁移验证：**从 GitHub 全新克隆 `31e3b80`，安装 131 个锁定包，以独立 Qt/OIIO 路径完成编译、CTest 22/22（95.48 秒）。本机新目录验证通过，新 Mac 硬件尚未实际运行，不将此结果当作新机验收。
- **整理检查：**本地 Markdown 链接与脚本语法通过；src/tests/Windows 构建依赖不变。Release 三份 ZIP 重新下载后 SHA-256 全部一致。程序包不依赖 Actions 保留期，旧文档可从 Git 历史恢复。
