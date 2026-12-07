# 当前项目状态

更新于 2026-12-07

## Windows 便携包 0.5.14

- **发行**。Windows Release x64 由 `main` 的 `a9b81fda4425e9d568b4fb648f7f290fd9055664` 构建。Windows CI 的 25/25 组 CTest、隔离环境便携启动、解码和扫描子进程自检通过。[Windows CI](https://github.com/RollingL/HDR_preview/actions/runs/47769329285) · [v0.5.14 Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.14)
- `HDRShelf-0.5.14-windows-x64.zip` 为 32,547,857 字节，已核对 ZIP CRC、x64 程序和包内版本及源码提交。SHA-256 为 `fd201baee50a4c82ce639525c799c0d69f75ff51ecb54f589226b8734d4757e4`。[Windows x64 便携包](https://github.com/RollingL/HDR_preview/releases/download/v0.5.14/HDRShelf-0.5.14-windows-x64.zip) · [校验文件](https://github.com/RollingL/HDR_preview/releases/download/v0.5.14/HDRShelf-0.5.14-windows-x64.zip.sha256)

### 审查修复

- **实现**。基于 `8f8b691`。启动使用已保存的目录显示路径。目录扫描可取消，解码进程负责源版本检查。已替换的素材按新版本刷新缩略图。公用素材复用带元数据的缓存，并报告扫描和复制清理错误。预览复用窗口，分批提交 GPU 上传，CPU 缩小预览在线性光空间采样。
- **自动化**。macOS 27.2.1 arm64、Qt 6.11.2、OpenImageIO 3.1.17.0，0.5.14 Release CTest 23/23 通过，耗时 68.64 秒。现有自检入口同时检查解码和扫描进程。Cocoa 环视和图库专项分别报告 8、8 项通过。直接命令行启动的全屏键盘用例在原提交与修复版均未能取得窗口激活，其余 15 项 Cocoa 预览用例通过。
- **本地性能**。Mac mini M6、16 GB、APFS，1280×800 Cocoa 窗口、DPR 2，使用合成素材。注入 2.4 秒目录枚举等待后，切换到可用目录由 2.42 秒降至 46 ms。每轮 48 张素材，共三轮热缓存测试，解码次数由 48 次降至 0 次，图库就绪中位时间由 2.62 秒降至 169 ms。丢弃预热轮后，8K EXR 打开至首帧的五轮中位数由 458 ms 降至 421 ms，10 ms 事件探针的最大间隔中位数由 200 ms 降至 120 ms。
- **本地内存**。交替开关 4K HDR 和 8K EXR 预览共 12 次，前台 RSS 峰值由 5.61 GiB 降至 1.00 GiB。关闭最后一张图并空闲 20 秒后的 macOS `phys_footprint` 由 5.85 GiB 降至 1.69 GiB，两组启动值均约 115 MiB。修复版延长到 36 次，关闭第 12、24、36 次时分别为 1.79、1.80、1.80 GiB，最后空闲 20 秒后为 1.53 GiB。
- **实机待验收**。真实 Windows UNC/SMB 的超时与复制权限、窗口交互及显存回收仍需在目标机验证。

## Windows 便携包 0.5.13

- 0.5.13 包含公用素材，图库缩略图与详情在已收藏时显示黄色实心星。用户报告 0.5.12 验证版的软件更新触发卡巴斯基 `PDM:Trojan.Win32.Generic` 告警后，已移除更新入口、脚本、自动安装和清单生成。通过便携 ZIP 手动更换版本。
- 构建源码为 `b6fcb8f029312c4e9a2570b5fb89f8e9ce78195a`。Windows CI 通过 24 组 CTest、隔离环境便携启动及解码自检。macOS 构建、解码自检和原生窗口点击收藏检查通过。[Windows CI](https://github.com/RollingL/HDR_preview/actions/runs/47301510813)
- `HDRShelf-0.5.13-windows-x64.zip` 已下载核对 ZIP 完整性、x64 程序、版本及源码提交。包内未发现旧更新器文件。内部便携 ZIP 的 SHA-256 为 `c039875cfdcdb51b735365055cd673f92a7bb3089adfb02dbab12d3bf99bd363`。[Windows x64 便携包](https://github.com/RollingL/HDR_preview/actions/runs/47301510813/artifacts/15824528580)
- 此 Actions 产物有效期至 2027-03-04。通过有权限的账号下载。需要构建新包时，从 `main` 运行 Windows 工作流并记录相应源码提交。[构建与包入口](NEW_MAC_SETUP.md#5-获取-windows-包)
- **实机待确认**。真实服务器共享目录的访问、复制以及 Windows 上卡巴斯基复测尚待用户实机结果。

## 公用素材首轮验证

- `c3352bb` 实现共享目录保存、HDR/EXR 浏览和预览、右键复制后刷新。macOS CTest 22/22 组通过，原生 Cocoa 公用素材、二维预览及环视检查通过。临时目录测试覆盖设置持久化与切换、离线状态、缩略图、复制后刷新以及并发同名复制。
- Windows CI 在该提交通过 24/24 组测试，公用素材四个新增用例通过。该次 ZIP 的源码提交、CRC 与 x64 程序已核对，SHA-256 为 `b109212b830966e19d4b9270dacd75c5e0f8389d2416a5e4113b63821f47c77f`。[首轮 Windows CI](https://github.com/RollingL/HDR_preview/actions/runs/47265066965)

## 历史发行

| 版本 | 构建与验收 | 归档 |
|---|---|---|
| 0.5.10 | 用户于 2026-10-08 确认实机验收通过。源码 `b079df1c6b629fcfcfed2084c39a6508dd4efcdb`，Mac 和 Windows CI 各 22 组通过。Windows 三项临时 ACL 场景实际执行通过。 | [v0.5.10 Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.10) |
| 0.5.11 | Windows 原生 Shell 文件定位、审计修复和性能优化。源码 `52cfab10769c136c8979104201af65b7c28f6048`，Mac CTest 22 组、Windows CI 24 组通过，用户实机验收待确认。 | [v0.5.11 Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.11)、[发布验证](RELEASE_0.5.11.md) |

0.5.10 的原始 ZIP 为 `HDRShelf-0.5.10-windows-x64.zip`，32,496,313 字节，SHA-256 为 `220f0f4db306cd6b1b3558c20f066e3309963f5f17b32a325a8500dedd1e1373`。验收对应上表源码和包，拖放、资源管理器、高 DPI、回收站与目标机性能的后续验收记录按对应版本维护。

## macOS 开发基线（2026-12-03）

- 从 GitHub `main` 全新克隆，验证提交 `f6713a184dc0264b55d0dc6af67ffc6c43f56d49`。当时程序和构建配置与 `v0.5.11` 一致。
- 使用原生 arm64、macOS 27.2.1（26B131）、Apple Clang 21.0.0、SDK 27.2，按锁文件恢复 131 个包并核对 URL 与 MD5。正常权限下解决受限网络下载失败后，重建了 `gdk-pixbuf` 加载器缓存。
- Release 构建通过，CTest 22/22 组通过（104.65 秒）。用例中有 7 项 Windows junction 和 4 项原生窗口 GPU 跳过。另补跑 Cocoa 二维预览 15 项、环视 7 项，覆盖 4 个 GPU 用例。
- 同提交的 Windows CI 在编译前取消。0.5.11 的发布包依据其原始构建记录。[取消的 CI](https://github.com/RollingL/HDR_preview/actions/runs/46461762619) · [0.5.11 发布验证](RELEASE_0.5.11.md)

## 维护与交接

- 从 GitHub `main` 接手，按首轮提示核对本地状态、构建与验收。开发入口和源码地图见 [交接文档](HANDOFF.md)。
- 审计、性能和历史 Mac 验证报告归档在 `docs/archive/`。回归、恢复、历次验证的入口汇总见 [文档索引](README.md)。
- 更早的文件整理记录可查阅 [历史项目状态](https://github.com/RollingL/HDR_preview/blob/6d8884e/docs/PROJECT_STATUS.md)。收到新需求后再选择相应的验证项。
