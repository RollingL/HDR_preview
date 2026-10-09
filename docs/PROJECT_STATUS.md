# 当前项目状态

更新日期：2026-10-09

## 0.5.10 已验收，开发暂停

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
