# 当前项目状态

更新于 2026-12-10

## Windows 便携包 0.5.14

- **实现**。目录扫描可取消和超时退出，解码时核对源文件版本。公用素材复用带元数据的缩略图缓存，界面报告未读取的目录和复制后仍需清理的临时文件。预览复用窗口，分批向 GPU 上传原图，CPU 缩小预览在线性光空间采样。[更新日志](CHANGELOG.md#0514--2026-12-07)
- **自动化**。Windows Server 2022 上通过 25/25 组 CTest（101.03 秒），便携包在隔离环境通过启动、解码和扫描子进程自检。macOS Release CTest 通过 23/23 组（68.64 秒）。[Windows CI](https://github.com/RollingL/HDR_preview/actions/runs/47769329285) · [Mac 专项和性能记录](archive/VALIDATION_2026-12.md#0514-审查修复与性能)
- **发行**。`v0.5.14` 对应 `main` 的构建提交 `a9b81fda4425e9d568b4fb648f7f290fd9055664`。ZIP 为 32,547,857 字节，已核对 CRC、x64 程序和包内版本及源码提交。公开下载的 SHA-256 为 `fd201baee50a4c82ce639525c799c0d69f75ff51ecb54f589226b8734d4757e4`。[Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.14) · [Windows x64 便携包](https://github.com/RollingL/HDR_preview/releases/download/v0.5.14/HDRShelf-0.5.14-windows-x64.zip) · [校验文件](https://github.com/RollingL/HDR_preview/releases/download/v0.5.14/HDRShelf-0.5.14-windows-x64.zip.sha256)

## Windows 11 实机验收

- 最近有用户实机确认的版本为 **0.5.10**。
- **0.5.14 待验收**。在真实 UNC/SMB 共享上复测扫描断开及复制权限。在目标 Windows 11 上复测 F11、二维/360° 切换与多轮关闭后的内存和显存。卡巴斯基环境的复测结果也待记录。[实机复测步骤](REGRESSION_CHECKLIST.md#0514-windows-11-实机复测)

## 历史发行

| 版本 | 构建与验收 | 归档 |
|---|---|---|
| 0.5.10 | 用户于 2026-10-08 确认实机验收通过。源码 `b079df1c6b629fcfcfed2084c39a6508dd4efcdb`，Mac 和 Windows CI 各 22 组通过。Windows 三项临时 ACL 场景实际执行通过。 | [v0.5.10 Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.10) |
| 0.5.11 | Windows 原生 Shell 文件定位、审计修复和性能优化。源码 `52cfab10769c136c8979104201af65b7c28f6048`，Mac CTest 22 组、Windows CI 24 组通过，用户实机验收待确认。 | [v0.5.11 Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.11)、[发布验证](RELEASE_0.5.11.md) |

0.5.10 的原始 ZIP 为 `HDRShelf-0.5.10-windows-x64.zip`，32,496,313 字节，SHA-256 为 `220f0f4db306cd6b1b3558c20f066e3309963f5f17b32a325a8500dedd1e1373`。验收对应上表源码和包，拖放、资源管理器、高 DPI、回收站与目标机性能的后续验收记录按对应版本维护。

### Windows 便携包 0.5.13

0.5.13 以 GitHub Actions 验证包交付。包的构建提交、校验值和旧更新功能移除记录见 [2026 年 12 月验证记录](archive/VALIDATION_2026-12.md#windows-便携包-0513)。

## 维护与交接

- 本次交接自 `a2fe2c6` 核对工作区、`main`、发行版和 Windows CI，验证文档链接与引用。接手步骤与源码地图见 [交接文档](HANDOFF.md)。
- 按 [文档索引](README.md) 查回归、恢复和历史验证。较早的文件整理记录见 [历史项目状态](https://github.com/RollingL/HDR_preview/blob/6d8884e/docs/PROJECT_STATUS.md)。
