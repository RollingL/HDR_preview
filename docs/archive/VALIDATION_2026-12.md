# 2026 年 12 月验证记录

当前发布和实机验收状态见 [当前项目状态](../PROJECT_STATUS.md)。

## 0.5.14 审查修复与性能

对照基线为 `8f8b691`，修复组使用 0.5.14 发布前的实现。两组在 Mac mini M6、16 GB、APFS 上用合成素材测量，Cocoa 窗口为 1280×800，DPR 为 2。

| 测量项目 | 修复前 | 修复后 |
|---|---:|---:|
| 注入 2.4 秒目录枚举阻塞后，切换到可用目录并完成扫描 | 2.42 秒 | 46 ms |
| 公用素材热缓存，每轮 48 张，共三轮，后台解码次数 | 48 | 0 |
| 同组热缓存测试的图库就绪中位数 | 2.62 秒 | 169 ms |
| 8K EXR 打开至首帧，丢弃预热轮后的五轮中位数 | 458 ms | 421 ms |
| 同组首帧测试中，10 ms 事件探针各轮最大间隔的中位数 | 200 ms | 120 ms |
| 交替开关 4K HDR 与 8K EXR 共 12 次的前台 RSS 峰值 | 5.61 GiB | 1.00 GiB |
| 上述第 12 次关闭并空闲 20 秒后的 `phys_footprint` | 5.85 GiB | 1.69 GiB |

两组启动时的 `phys_footprint` 均约 115 MiB。修复组延长至 36 次开关，关闭第 12、24、36 次时分别为 1.79、1.80、1.80 GiB，最后空闲 20 秒后为 1.53 GiB。这组测量只覆盖 Mac 本地数据。

macOS 27.2.1 arm64、Qt 6.11.2、OpenImageIO 3.1.17.0 上，0.5.14 Release CTest 23/23 通过，耗时 68.64 秒。Cocoa 环视和图库专项各 8 项通过。直接命令行启动的全屏键盘用例在原提交与修复版均未能取得窗口激活，其余 15 项 Cocoa 预览用例通过。

## Windows 便携包 0.5.13

- 0.5.13 包含公用素材。已收藏素材在图库缩略图和详情中显示黄色实心星。用户报告 0.5.12 验证版的软件更新触发卡巴斯基 `PDM:Trojan.Win32.Generic` 告警后，0.5.13 移除了更新入口、脚本、自动安装和清单生成，后续由便携 ZIP 手动更换版本。
- 构建提交为 `b6fcb8f029312c4e9a2570b5fb89f8e9ce78195a`。Windows CI 通过 24/24 组 CTest、隔离环境便携启动及解码自检。Mac 构建、解码自检和原生窗口点击收藏检查通过。[Windows CI](https://github.com/RollingL/HDR_preview/actions/runs/47301510813)
- 已核对 `HDRShelf-0.5.13-windows-x64.zip` 的 ZIP 完整性、x64 程序、版本及源码提交，确认移除了旧更新器文件。包的 SHA-256 为 `c039875cfdcdb51b735365055cd673f92a7bb3089adfb02dbab12d3bf99bd363`。Actions 产物到期日为 2027-03-04。[Actions 验证包](https://github.com/RollingL/HDR_preview/actions/runs/47301510813/artifacts/15824528580)
- 当时待验收的场景为真实共享目录访问、复制和 Windows 卡巴斯基复测。

## 公用素材首轮验证

- `c3352bb` 实现共享目录保存、HDR/EXR 浏览和预览、右键复制后刷新。macOS CTest 22/22 通过，原生 Cocoa 公用素材、二维预览及环视检查通过。临时目录测试覆盖设置持久化与切换、离线状态、缩略图、复制后刷新以及并发同名复制。
- Windows CI 通过 24/24 组测试，公用素材四个新增用例通过。该次 ZIP 的提交、CRC 与 x64 程序已核对，SHA-256 为 `b109212b830966e19d4b9270dacd75c5e0f8389d2416a5e4113b63821f47c77f`。[首轮 Windows CI](https://github.com/RollingL/HDR_preview/actions/runs/47265066965)

## 2026-12-03 macOS 开发基线

- 从 GitHub `main` 全新克隆，验证提交 `f6713a184dc0264b55d0dc6af67ffc6c43f56d49`。当时程序与构建配置与 `v0.5.11` 一致。
- 使用原生 arm64、macOS 27.2.1（26B131）、Apple Clang 21.0.0、SDK 27.2，按锁文件恢复 131 个包并核对 URL 与 MD5。用可联网的环境完成下载，重建 `gdk-pixbuf` 加载器缓存。
- Release 构建通过，CTest 22/22 组通过（104.65 秒）。其中 7 个 Windows junction 用例和 4 个原生窗口 GPU 用例跳过。另补跑 Cocoa 二维预览 15 项、环视 7 项，覆盖其中 4 个 GPU 用例。
- 同提交的 Windows CI 在编译前取消。0.5.11 发布包的证据来自原始构建。[取消的 CI](https://github.com/RollingL/HDR_preview/actions/runs/46461762619) · [0.5.11 发布验证](../RELEASE_0.5.11.md)
