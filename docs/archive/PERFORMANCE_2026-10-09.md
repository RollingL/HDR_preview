# 性能测量与最小优化 — 2026-10-09

本文件记录 2026-10-09 的测量与验证。当时在修复分支先测量、确认瓶颈，再作最小优化，原 0.5.10 Release 和 main 未改动；该优化现已随 [0.5.11](../RELEASE_0.5.11.md) 合入 main 并发布，并发和内存预算不变。使用场景偏外置硬盘，但该盘当时未连接；**以下是本机 SSD 合成素材测量，不是外置盘或 Windows 性能结论**。

## 条件与方法

- 基线 `0c43303`，优化源码 `3747557`；同一台 Apple M6、12 逻辑核、16 GiB、macOS 27.0.1 (26A434)，Qt 6.11.2、OpenImageIO 3.1.17，Release 构建。
- 生产改动限于 UTC 时间戳读取、未变化筛选的短路、缩略图扫描线批次和普通 RGB 完整解码。新增的独立基准目标为 `EXCLUDE_FROM_ALL`，不混入常规 CTest 或应用包。
- 基线只额外加了[缩略图阶段计时补丁](../performance/2026-10-09/baseline-timing.patch)，没有优化逻辑。前后使用相同基准源码，编译和其他基准不与测量并行。
- 固定合成图：4096×2048 RGB half ZIP 扫描线 EXR（30,992,978 字节）、同尺寸 Radiance HDR（31,021,018 字节）、8192×4096 RGB half ZIP EXR（124,647,811 字节）。像素由固定整数公式生成，含空间变化，不使用常量色图。前后复用同一文件，[文件 SHA-256](../performance/2026-10-09/fixtures.json)已保存。
- 扫描使用 100 子目录、10,000 个 49 字节 HDR；测元数据/目录枚举，不把小文件扫描冒充大图解码。扫描入库保持生产 64 项一批、每轮全新临时 SQLite。
- 每项 1 次预热＋5 次测量，报告中位数。原生预览额外交换顺序复测，按 A→B→B→A 运行两组，前后各 10 个有效样本；每组预热均排除。
- OS 文件缓存未清空，因此不是冷盘测试。生成素材、创建服务和数据库、校验输出不计入对应流水线计时；预览首帧计时则从构造窗口开始。每张缩略图使用空应用缓存；完整解码保留真实子进程、浮点临时文件和主进程载入。
- 原生预览固定 Cocoa GPU、1280×800 DIP、DPR 2，直到 `imageDisplayed` 且 `!renderBusy`；这是应用首帧通知时间，不是显示器或驱动延迟测量。拒绝静默 CPU 回退，10 ms 心跳记录主线程最大间隔。

## 相同条件下的前后数据

| 项目 | 优化前中位数 | 优化后中位数 | 耗时降低 |
|---|---:|---:|---:|
| 扫描 10,000 文件，不入库 | 2,288.74 ms | 343.85 ms | 85.0% |
| 扫描并入库 10,000 文件 | 2,277.46 ms | 350.65 ms | 84.6% |
| 4K EXR 单张缩略图到 PNG 就绪 | 119.23 ms | 111.93 ms | 6.1% |
| 8K EXR 单张缩略图到 PNG 就绪 | 240.28 ms | 226.78 ms | 5.6% |
| 4K HDR 单张缩略图到 PNG 就绪 | 147.07 ms | 146.40 ms | 0.5%，视为基本不变 |
| 4K EXR 完整解码到主进程就绪 | 94.63 ms | 81.16 ms | 14.2% |
| 8K EXR 完整解码到主进程就绪 | 218.25 ms | 159.05 ms | 27.1% |
| 4K HDR 完整解码到主进程就绪 | 144.94 ms | 130.40 ms | 10.0% |
| 8K EXR 原生预览首帧，前后各 10 样本 | 618.92 ms | 505.95 ms | 18.3% |
| 一万条模型更新后的重复筛选/排序阶段 | 52.07 ms | <0.001 ms | 省掉无变化的重排 |

最后一行是独立阶段，不是完整图库重载或全部缩略图加载时间：每轮对一万条记录单条更新 50 次，模型更新本身约 0.24 ms；优化去掉其后重复设置导致的额外全表重排。单张解码测量也不是四路并发吞吐测试。

原生首帧有明显系统波动：前 509.15–840.99 ms，后 457.21–757.31 ms，范围有重叠；不把中位数收益承诺给每一次打开。每轮最大心跳间隔的中位数从 190.11 降到 173.50 ms，仍有 GPU 准备阶段的主线程停顿，不能宣称达到 60 FPS 或全部卡顿消除。

## 瓶颈证据与对应改动

1. **扫描时间转换。** 对同一万路径独立测量：`QFileInfo::lastModified()` 本地时间读取 959.12 ms，UTC 读取 17.36 ms；文件身份仅 15.53 ms。版本计算和扫描条目都重复付出本地时区转换代价，但最终只取 epoch 毫秒。`types.cpp`、`scan.cpp` 和选中刷新改为 UTC 读取，版本格式、高精度时间、物理身份和文件变化检查不变。SQLite 累计入库时间前后 95.83/95.91 ms，故没有扩大事务批次或调整数据库策略。
2. **图库重复排序。** 三个 Filter setter 每次参数相同仍筛选/排序。新增相同参数早退，并保存普通排序方向，使最近页仍按最近顺序、返回后恢复原方向。修复前新回归观察到 6/12 次多余布局通知，修复后为 0；模型变化仍触发动态筛选/排序。
3. **EXR 缩略图读取。** 扫描线批次由最多 32 行改为 128 行，仍受原 16 MiB 预算限制。8K EXR 的 worker 读取中位数 65.15→52.55 ms，像素汇总 123.29→122.71 ms，后者未改。HDR 解码没有明显收益，未宣称其缩略图提速。
4. **完整 RGB 解码转换。** 8K EXR worker 像素转换 71.07→14.53 ms。仅对标准三通道、无 alpha、无需色域转换的完整图采用顺序 RGB→RGBA 循环；保留负值、NaN/Inf 清理，其他输入继续走原路径。临时写入有波动（该组 68.07→101.94 ms），故最终收益以完整服务和首帧测量为准，没有移除安全临时提交或版本核验。

不调整 GPU mip 分帧预算、线程/进程数、原图精度、缩略图面积平均、色调映射、缓存协议或 SQLite schema；没有无关重构。

## 原始数据与复现

- [流水线前](../performance/2026-10-09/pipeline-before-final.json) / [后](../performance/2026-10-09/pipeline-after.json)：每一轮及 worker 读取、转换、写入时间。
- [元数据定位](../performance/2026-10-09/metadata-before.json)，[图库前](../performance/2026-10-09/gallery-before.json) / [后](../performance/2026-10-09/gallery-after.json)。
- 原生预览：[A1](../performance/2026-10-09/preview-before-final.jsonl)、[B1](../performance/2026-10-09/preview-after.jsonl)、[B2](../performance/2026-10-09/preview-after-repeat.jsonl)、[A2](../performance/2026-10-09/preview-before-repeat.jsonl)。

按项目脚本配置 Release 后，显式构建基准。下列目录只用于新建合成素材，不指向真实素材目录；已有真实图片的只读测量可用 pipeline 的 `--image` 参数，工具生成数据仍位于独立 fixture 目录。

```sh
mkdir -p build-performance
PATH="$PWD/.tools/env/bin:$PATH" cmake --build build --target hdr_pipeline_benchmark hdr_gallery_benchmark hdr_preview_benchmark --parallel 4
QT_PLUGIN_PATH="$PWD/.tools/env/plugins" QT_QPA_PLATFORM=offscreen build/hdr_pipeline_benchmark "$PWD/build-performance" > build-performance/pipeline.json
QT_PLUGIN_PATH="$PWD/.tools/env/plugins" QT_QPA_PLATFORM=offscreen build/hdr_gallery_benchmark > build-performance/gallery.json
QT_PLUGIN_PATH="$PWD/.tools/env/plugins" QT_QPA_PLATFORM=cocoa build/hdr_preview_benchmark "$PWD/build-performance/pipeline-fixtures-v1/deterministic-8k.exr" > build-performance/preview.jsonl
```

复建基线使用 `0c43303` 的独立源码目录，复制本次三个 `benchmark_*.cpp` 和 CMake 中三个独立 benchmark target，再应用上述 timing-only 补丁。使用相同依赖、Release 参数、fixture 绝对路径，串行执行同一命令。首帧工具本轮只在 Cocoa 上验证；外置盘、Windows 实际性能和其它 EXR 压缩方式需另测。

## 验证与边界

- Mac 标准构建、CTest **22/22（61.04 秒）**；核心 29、图库 48 项通过。增加超宽 RGB 分块边界回归后单独完整解码组 **13/13** 再次通过。
- 原生 Cocoa 预览 **15/15**、环视 **7/7**，无跳过。常规 offscreen 内部平台/GPU 跳过与上一轮相同，不冒充 Windows 实机验收。
- 回归覆盖本地/UTC epoch 一致及版本身份保留、动态筛选与最近顺序、128 行尾批、非零图像窗口、透明/非有限值/负值、超宽分块及 RGB 与原通用路径逐像素一致；原有取消、超时、过期结果、缓存和源文件保护回归通过。
- [Windows CI 37913858851](https://github.com/RollingL/HDR_preview/actions/runs/37913858851)：构建和 CTest **23/23（95.39 秒）**，图库 48、完整解码 13 项通过；内部仍有 11 项平台/权限/GPU 跳过。此项为功能与打包检查，不是 Windows 性能比较。
- 验证包隔离 PATH 启动/解码通过，下载 ZIP CRC 全通过，32,502,686 字节、97 条文件；`BUILD_INFO.txt` 为 0.5.10、Qt 6.11.2、源码 `3747557f537261f5422986882320c5f188b4a8f1`。SHA-256：`6011a3056ec5b5939de6c3bbf576a2499e1c9dc9b9509aafa8887f9eeeae71b4`。
- 当时没有新增用户实机验收，原 v0.5.10 验收包未替换。旧本机日志、二进制和合成素材所在的 `build-performance/` 已于 2026-10-21 清理；Git 保留基准源码、回归、原始测量文本、fixture 哈希和计时补丁，可按上文重新生成实验目录。清理与文档更新没有重跑测量，不保证旧 CI 临时产物仍可下载。
