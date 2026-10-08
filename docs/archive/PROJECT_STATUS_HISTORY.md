> 整理前的历史快照（2026-10-08）。其中“待验收”“下一步”仅代表当时记录，当前以 [项目状态](../PROJECT_STATUS.md) 为准。

# 项目状态

更新时间：2026-10-08

## 0.5.8 向外拖拽修复

- 已复现：Qt 网格/列表切换根据 Static 布局关闭 dragEnabled。修复为切换后恢复仅复制拖出，并保留真实 fileBusy 禁用保护。
- 新回归旧实现失败，修复后 Mac 22/22（59.12 秒）、原生与 offscreen 专项各 3/3；Windows [CI 37732738773](https://github.com/RollingL/HDR_preview/actions/runs/37732738773) 22/22（82.17 秒），图库 34 项通过，9 项原有平台用例跳过。
- 包：`build-windows-drag-058/package/HDRShelf-0.5.8-windows-x64.zip`，源码 `cab82e71c76e0efba33af1ba1eafcff508304fc2`；112 条文件、32,513,437 字节，隔离自检/CRC 通过。SHA-256 `ae4923b0df4d2ef327865d1313733158aa6aa74449690b261c84a8ccab570e25`。详见 [修复报告](DRAG_FIX_0_5_8.md)。
- Windows 资源管理器与第三方软件实际接收待实机验收。

## 0.5.7 主题与下拉框

- 实现：下拉弹层移除外层方框；设置支持深色/浅色/随系统，默认深色、即时保存；深色背景改为中性深灰。
- Mac 完整 CTest 22/22（58.65 秒），原生主题 8/8、弹层 4/4 通过；最终定向及 Windows 构建记录见 [本轮报告](UI_THEME_REPORT_0_5_7.md)。
- Windows [CI 37727963740](https://github.com/RollingL/HDR_preview/actions/runs/37727963740) 22/22（86.26 秒），主题 8、弹层 4、图库 33 项通过，9 项平台相关用例按条件跳过；隔离启动/解码和 ZIP CRC 通过。
- 包：`build-windows-ui-theme-057/package/HDRShelf-0.5.7-windows-x64.zip`；源码 `f3144e5785cf1658e2caf62e7c85ec93bb57739c`，111 条文件、32,511,781 字节；SHA-256 `18f2f5d6d9a89a72f5b61c35b157d633b9ab3f86ae9ccada1502f3681a358b63`。
- 实机：真实 Cocoa 两轮截图已检查，模拟 150/200% 弹层各 4/4。Windows 11 原生弹层和高 DPI 待 [验收](UI_THEME_ACCEPTANCE_0_5_7.md)。

## 0.5.6 设置与交互

- 实现：完全重置、最近预览清空、文件菜单调整、查重手动启动、EV 去箭头与统一下拉列表。
- 自动化：Mac CTest 21/21 通过；完整重置退出保护冲突已修正，最终专项 0.89 秒通过。Windows 第二轮 [CI 37725045003](https://github.com/RollingL/HDR_preview/actions/runs/37725045003) CTest 21/21（91.50 秒）；首轮新增测试的 Windows 路径夹具错误已修正。
- 实机：已运行 Cocoa 主应用及真实控件截图；Windows 11 原生窗口、DPI 和回收站待用户验收，不沿用旧版确认。
- 包：`build-windows-ui-settings-056/package/HDRShelf-0.5.6-windows-x64.zip`，源码 `1b1c7addaf078d0d602a7533c130c616f6576eca`；110 条文件、32,509,333 字节，CRC/隔离启动与解码通过。SHA-256 `b76f8953b96430c456b9fb5b07f10faffa11fcae2774d98951fcc7d2ec711f91`。
- 本机原生 F11 用例因无法取得窗口焦点未完成；Windows 共 9 项平台相关用例跳过，不算实机通过。详见 [报告](UI_SETTINGS_REPORT_0_5_6.md) 与 [验收](UI_SETTINGS_ACCEPTANCE_0_5_6.md)。

## 0.5.5 全屏交互与界面样式

- 实现：F11 预览模式改为直接可点击的分段按钮，品牌间距/左对齐、新参考图配色、微软雅黑优先字体及文字节奏；保留系统浅深主题和已有操作。
- 本机 CTest 19/19（56.51 秒）；原生 Preview 15/15，无跳过。关闭主窗口 smoke 的定时检查竞态已修正并专项连续 10 次通过；不改变正常运行行为。
- 真实 Cocoa 主程序两轮截图，各 18 帧；用户随后要求品牌偏左，最终截图更新在 `build/ui-style-055/final-left/`，图库/截图回归再次通过。真实全屏预览图位于 `build/ui-style-055/fullscreen-panorama.png`。
- Windows [CI 37719311796](https://github.com/RollingL/HDR_preview/actions/runs/37719311796) 成功，源码 `247655488e6a12ca7604aa25f5c9c49ec12bb79b`；CTest 19/19（76.74 秒），图库 30、主题 6 项通过。7 项用例按环境跳过：ACL 2、Unix symlink 1、原生 GPU 4。
- 便携包隔离 PATH 的启动/解码及 ZIP CRC 核验通过：`build-windows-ui-style-055/package/HDRShelf-0.5.5-windows-x64.zip`，109 条文件、32,496,053 字节；SHA-256：`e235287544ac925217d736e7205b157e24e1d62ae211c7b24e6164734b45deee`。
- Windows offscreen 字体缺失，截图仅验证布局/状态；Windows 11 全屏点击、微软雅黑、4K DPI 仍待实机复验。详细记录见 [0.5.5 报告](UI_STYLE_REPORT_0_5_5.md)，步骤见 [验收清单](UI_STYLE_ACCEPTANCE_0_5_5.md)。

## 0.5.4 界面反馈与统一回归

- 实现：搜索图标/搜索框居中，系统浅深主题实时切换，暂停/继续以颜色区分；图片、文本和统计行改为稳定的宽度驱动布局，移除反复缩放的高度反馈链。上轮五项审查修复一起纳入本版。
- 本机统一构建与 CTest 19/19 通过（57.55 秒）；图库 30 项、主题 5 项通过。原生 Preview 14/14、Panorama 7/7，无跳过。初次主题测试发现 headless 平台忽略系统主题覆盖，明确模拟通知后测试实际浅/深渲染；原生走 Qt 主题覆盖路径。
- 原生图库定向 5/5：浅深两种主题各 100 次最小/大窗口交替，长信息、缩略图和视图切换后布局收敛。150%/200% 模拟缩放各 5/5，不代替目标 Windows DPI 验收。
- 真实 Cocoa 主应用 18 张截图与几何记录：`build/ui-feedback/final/`；窗口 1672/1280/960 DIP，DPR 2，正常扫描/解码 27 个临时 RGBE 素材，另完成 40 次连续缩放。两轮检查修正下拉箭头资源/位置；未用静态页面代替程序。
- Windows [CI 37713416010](https://github.com/RollingL/HDR_preview/actions/runs/37713416010) 成功，源码 `ebc4bbaa5408d162acaad47c5f93f3e2b3f63bbc`；CTest 19/19（73.26 秒），缓存 junction 7 个数据行通过。7 项用例跳过：ACL 2、Unix symlink 1、原生 GPU 4；GPU 已在 Mac 原生补测。Windows offscreen 缺字体，其截图不作为原生字体验收证据。
- 便携包隔离 PATH 的启动/解码自检及 ZIP CRC 通过，108 条文件、32,493,601 字节。包：`build-windows-ui-feedback/package/HDRShelf-0.5.4-windows-x64.zip`；SHA-256：`0aa03e9c1e5cf21eac88e41347eaf45911da1f9364ba12f3e95d7a22f6d8850d`。Windows 11 原生系统主题、4K DPI、手动反复缩放和目标 GPU 性能仍待实机。
- 详细实现、文件范围和截图说明见 [0.5.4 报告](UI_FEEDBACK_REPORT_0_5_4.md)，实机步骤见 [验收清单](UI_FEEDBACK_ACCEPTANCE.md)。

## 当前阶段

0.5.8 向外拖拽修复已完成实现、自动化和便携包交付，等待 Windows 实际接收复验。品牌保持偏左，0.5.1 为已确认功能基线；历史版本证据仅适用于对应提交，本轮记录见上方。

**Phase 5.1（0.5.1）功能已由用户于 2026-09-30 确认全部实机验收通过。0.5.2 界面重构已交付；0.5.3 视觉校准已实现，Mac真实窗口截图与本地自动化通过，Windows构建/18项回归/打包通过，新界面实机验收待用户执行。Phase 6 发行验收尚未开始。**

| Phase | 状态 | 验收证据 |
|---|---|---|
| 1 环境与风险原型 | 通过 | 隔离依赖安装完成；Mac 构建、3 项 CTest 通过；Windows 构建、CTest、隔离环境打包自检通过；用户实机确认预览/曝光、拖拽复制且源文件保留、测试文件进入回收站 |
| 2 索引与图库 | 通过 | 多目录图库、搜索筛选排序、收藏和扫描交互已实现；Mac/Windows CTest 各 5/5 通过 |
| 3 预览 | 通过（历史版本） | 缩放、平移、区域预览、导航、全屏与异步曝光已实现；Mac/Windows 各 7/7 CTest 通过 |
| 3.1 体验改进 | 已实现，两端自动化通过，待实机 | 完整原图/GPU、并行缩略图、子目录、最近预览、丢失提示、4K 界面；Mac/Windows CTest 各 8/8 |
| 3.2 反馈修正 | 已实现，两端自动化通过，待实机 | 大图纹理数组、任务恢复、暂停和缓存管理；Mac/Windows CTest 各 9/9 |
| 3.3 交互修正 | 已实现，两端自动化通过，待实机 | 读取控制、目录菜单、手动刷新、显示大小写 |
| 4 管理与查重 | 已实现，两端自动化通过，待实机 | 文件操作、重复核验及人工清理；Mac/Windows CTest 各 12/12 |
| 4.1 交互调整 | 已实现，两端自动化通过，待实机 | 手动刷新、索引移除、主窗口分组缩略图查重；Mac/Windows CTest 各 14/14 |
| 4.2 单实例与窗口 | 通过 | 用户确认本轮验收全部成功； 单实例保护、丢失跳转、查重窗口/右键/路径可读性、筛选标签 |
| 5 恢复与性能、360° | 通过 | 用户确认本轮实机验收成功；两端 17/17 CTest；未提供具体性能计时，不推断达到数值目标 |
| 5.1 预览与图库体验 | 通过 | 2026-09-30 用户确认功能全部实机验收通过；两端各 17/17 |
| 界面重构 0.5.2 | 已实现，两端自动化通过，便携包已交付；实机待验收 | 以 0.5.1 为功能基线；用户参考图三栏布局 |
| 视觉校准 0.5.3 | 已实现，两端自动化通过，便携包已交付；实机待验收 | 三行工具区、卡片与详情校准；原生截图复核与多尺寸回归 |
| 界面反馈 0.5.4 | 已实现，两端自动化通过，便携包已交付；实机待验收 | 搜索居中、系统主题、暂停配色、反复缩放稳定性与上轮五项修复；两端 CTest 19/19 |
| 全屏与样式 0.5.5 | 已实现，两端自动化通过，便携包已交付；实机待验收 | F11 模式按钮、品牌偏左、新配色与字体；两端 CTest 19/19、Mac 原生 Preview 15/15 |
| 6 Windows 发行 | 待开始 | — |

## 已完成

- 检查 Mac 硬件、Xcode/SDK 和空项目目录。
- 安装项目隔离工具链；不需要 sudo，不修改系统 Python。
- 创建五份项目文档和 .gitignore。
- GitHub 连接器及 CLI 登录成功；已创建私有仓库 https://github.com/RollingL/HDR_preview 。

## Phase 1 历史验证

- 新增 `HDRShelf --self-test`：生成临时 HDR/EXR，经自身独立解码子进程读取并核验像素；Mac 通过。便携包已隔离开发环境路径执行该自检并通过。

- Mac Release 编译通过；CTest 3/3 通过（核心测试含 19 个功能用例/数据行，另有 init/cleanup）。
- 已验证：HDR、half/float EXR、扫描线/分块、非零窗口/区域、损坏文件隔离、16K 图、索引持久化/变更失效、目录重叠与排除。
- Cocoa 原生窗口 `scripts/run-macos.sh --smoke-test` 退出码 0。
- 16K 合成均匀 EXR 单项回归约 2.81 秒，`time -l` 报告最大 RSS 116,817,920 字节；这是该样本测试进程树的观测值，不代表真实复杂素材/全部应用内存验收。
- 首次 Windows CI 在 Qt 下载步骤失败：aqt 3.3.0 不适配 Qt 6.11 按编译器拆分的新仓库目录。已改为校验 SHA-1 后安装 Qt 官方包；第二轮修复 PowerShell 校验文本读取；第三轮确认 Qt 6.11 压缩包直接以 bin/lib 为根目录，已修正安装前缀，重新验证。
- Mac conda HEIF 包引用错误的 Homebrew 绝对路径，已通过可复现的本地环境修复脚本改为隔离环境中的同名库。
- 修复测试发现的 SQLite 初始化游标未释放和 macOS 排除路径规范化问题。

- 并行审查发现并修复：不可读收藏备份的保护、EXR 预乘 alpha 显示、缓存写失败的结构化错误；补充渐变区域像素和运行中取消回归。Mac 测试通过，Windows ACL 用例仍未覆盖。

## Windows 原型交付

- 验证提交：`20ab175fa0cdadd43e55934e14689891d5648ec9`。
- Windows CTest 3/3 通过：core 11.29 秒，packaged_decode 0.21 秒，gui_smoke 0.40 秒。
- ZIP：31,685,945 字节，92 条文件，完整性检查通过；本机副本位于被忽略的 `build-windows-artifact/HDRShelf-windows-x64.zip`。
- ZIP SHA-256：`0b4a4327e3cb141045bb84f44e3565c762bf7550c64aaab301dae5f26bfe0a6f`。
- [成功的 Windows 构建与下载入口](https://github.com/RollingL/HDR_preview/actions/runs/36381007020)：构建、CTest、打包、产物上传均通过。
- 登录 RollingL 的 GitHub，在页面底部 Artifacts 下载 `HDRShelf-windows-x64`，解开产物压缩包及内部便携 ZIP，运行 `HDRShelf.exe`。
- 便携包包含运行 DLL、Qt 插件、第三方说明、测试指南和 `BUILD_INFO.txt`。隔离开发环境 PATH 后，窗口冒烟和 HDR/EXR 子进程解码自检通过。
- 原型提供打开图片、曝光滑块，以及专门生成临时文本的拖拽复制/回收站测试区。图库和完整管理交互尚未交付。

## Phase 2 实现与验证

- 多目录列表、排除管理、扫描取消、手动刷新及可关闭的每 5 分钟增量扫描。
- 缩略图网格只绘制可见项；图像内存缓存 64 MiB；解码每次派发一项，可见区域优先，后台逐项读取元数据。
- 名称/路径搜索，格式、目录、分辨率、收藏、状态组合筛选；名称、像素总数、大小、修改时间排序；缩略图尺寸可调。
- 多选收藏、信息详情、双击简易曝光预览；窗口位置、缩略图尺寸和后台选项持久化。
- 目录不可访问保留索引与收藏；目录链接/junction 不递归；批量状态更新。扫描结果变更使相关缩略图版本失效。
- Mac Release 构建和 CTest 5/5 通过：core 4.41 s、catalog 0.54 s、gallery 3.32 s、packaged_decode 0.77 s、gui_smoke 0.53 s。
- 新增索引 7 项与图库 4 项功能回归；另补取消后立即重请求同一缩略图的回归，防止队列等待已取消任务。
- 1 万条合成索引：批量写入 48 ms、读取 9 ms；模型 30 次组合筛选 p95 约 2.50 ms。环境为本机 M1，数值不包含真实图片首解码、Windows 交互延迟或完整启动，不能代替正式性能验收。
- 已检查图库渲染截图，修复卡片高度不足导致的缩略图文字重叠；目录编辑期间禁止自动扫描，避免移除索引后被旧扫描恢复。
- 中文和空格目录下的真实后台 HDR 解码、坏 EXR 后继续工作已纳入图库测试。Mac Cocoa 原生图库窗口冒烟退出码 0。
- Windows [运行 36384526202](https://github.com/RollingL/HDR_preview/actions/runs/36384526202) 全部通过，提交 `a2b35f4dc7991d35ed9c118d12a2ea55a56de64d`。
- Windows CTest 5/5：core 11.21 s、catalog 1.13 s、gallery 3.01 s、packaged_decode 0.38 s、gui_smoke 0.86 s。便携包隔离 PATH 的启动/解码自检通过。Windows ACL 权限回归仍明确跳过，Windows 性能分位数未测。
- 下载上述页面 Artifacts 的 `HDRShelf-windows-x64`，解压内部便携 ZIP。包共 31,753,930 字节、93 条文件，完整性检查通过，内含 `PHASE_2_ACCEPTANCE.md`。
- ZIP SHA-256：`ca0de2e2419360697bd5059f68765229935556f8adb228304cbc577b83488746`。
- 本机包：`build-windows-phase2/HDRShelf-windows-x64/HDRShelf-windows-x64.zip`；用户已确认十项 Windows 11 图库交互检查全部成功。

## Phase 3 实现与验证

- 打开时先显示已缓存缩略图，再读取浮点全图代理；放大/平移停留后读取可见区域，坐标相对 data window。
- 鼠标锚点缩放、拖动平移、适应、100%、全屏与恢复、按打开时筛选排序快照上一张/下一张。
- ±10 EV 滑块和数值输入、自动曝光、重置、Reinhard/线性截断；透明棋盘格与颜色处理说明。
- 后台仅运行一个色调映射任务，合并最新参数并按行取消过期计算；解码 ID/路径/版本及渲染 generation/revision 防止旧结果覆盖。
- 新增 3 组逐像素 ROI 回归（扫描线与分块、非零原点、跨块/边缘/降采样），4 项预览交互回归（缩放/平移/曝光/映射/自动曝光/全屏、透明区域单次合成、快速切图、坏图恢复）。
- Mac Release CTest 7/7 通过：core 5.41 s、catalog 0.96 s、gallery 3.29 s、preview_math 1.07 s、preview 3.25 s、packaged_decode 0.92 s、gui_smoke 0.55 s。Cocoa 窗口冒烟退出码 0，预览渲染截图已检查。
- M1 合成 2048×1024 输入、1536 代理，快速改变三次曝光后的最终像素反馈单次观测为 120 ms；取消过期计算前观测最高约 279 ms。该数据含测试轮询和截图开销，非 Windows 性能验收或 p95 承诺。
- 已修复：渲染 finished 排队时重复 setFuture 的竞态、输出尺寸上限导致同一区域无限解码、ROI 更新丢失自动曝光意图，以及透明 proxy/detail 重复合成风险。
- **显示边界**：100% 为源坐标与物理屏幕像素的比例；单次代理/区域最长边 1536 像素，大窗口或高 DPI 时区域可能仍降采样。状态栏显示实际采样比例；继续放大可查看更小区域的逐像素细节，整个 4K 全屏逐像素显示仍需后续优化。
- Windows [运行 36392949394](https://github.com/RollingL/HDR_preview/actions/runs/36392949394) 全部成功，源码提交 `c7376219cf74a35f93ac6cd5c039aaac6c93b678`。
- Windows CTest 7/7：core 11.46 s、catalog 1.08 s、gallery 2.80 s、preview_math 0.48 s、preview 5.15 s、packaged_decode 0.20 s、gui_smoke 0.39 s；便携包隔离环境启动和解码自检通过。
- 从该运行 Artifacts 下载 `HDRShelf-windows-x64`。内部 ZIP 31,772,923 字节、94 条文件，完整性检查通过，包含 Phase 3 验收指南。
- ZIP SHA-256：`dfd42657ac2755561c4ee74ee602647f183ec71125d83fd54119f58a5887e35f`；本地副本：`build-windows-phase3/HDRShelf-windows-x64/HDRShelf-windows-x64.zip`。
- 用户已确认 Windows 11 本阶段验收项全部成功，并提出八项改进，转入 Phase 3.1。

## Phase 3.1 实现与验证

- 八项改进与设计参考详见 `UX_PERFORMANCE_REVISION.md`，架构调整已同步 `PROJECT_CONTEXT.md`。
- Mac Release CTest 8/8 通过：core 4.53 s、catalog 0.53 s、gallery 5.19 s、preview_math 0.58 s、preview 2.46 s、full_decode 2.31 s、packaged_decode 0.30 s、gui_smoke 0.54 s。
- Mac 原生 Cocoa GPU 像素测试通过：曝光/截断、透明边缘、纹理上传次数及尺寸失败处理；offscreen 自动化明确跳过 GPU，不替代真实显卡。
- 8 张合成 256×128 EXR 首次缩略图，M1 单路约 1390 ms、4 路约 931 ms，实际并发峰值 1/4。仅用于验证调度生效，不代表 16K 或 Windows 性能。
- 完整解码新增非零窗口、扫描线/分块边缘、透明、取消后重新请求回归；最近预览新增持久化/丢失保留/清空回归。
- 检查 3840×2160、100/150/200% 的图库渲染截图；这属于布局检查，Windows 100/150/200% 交互和 RTX 驱动仍待用户验收。
- 修复整合发现的 full reader finished 空 future 重入问题，以及 Mac 临时目录规范化导致的子目录测试差异。

### Windows 新包验证

- [成功运行 36400261561 / 下载入口](https://github.com/RollingL/HDR_preview/actions/runs/36400261561)，源码提交 `59c180c9d128556818a7bb3821f35ba4c2bcfef1`。
- CTest 8/8：core 10.83 s、catalog 1.80 s、gallery 11.89 s、preview_math 5.14 s、preview 7.18 s、full_decode 2.31 s、packaged_decode 0.22 s、gui_smoke 0.57 s。隔离 PATH 后便携包启动/解码自检通过。
- 细项明确跳过：两项 Windows ACL 权限场景、offscreen GPU 像素检查。GPU 数值验证来自 Mac 原生窗口；RTX 5090 尚未实测。
- Windows CI 的 8 张微型 EXR：单路 1786 ms、4 路 2286 ms，并发峰值 1/4；进程启动/调度会使小图或低核机器并行更慢，因此保留并发数选择，不承诺固定加速倍数。
- 首轮 Windows 编译通过、图库测试失败；统一目录键的 Windows 大小写并补齐逐组 Qt 日志后，重跑全部通过。
- ZIP 32,280,541 字节、97 条文件，完整性检查通过，含 Qt6OpenGL/Qt6OpenGLWidgets DLL 和 `UX_PERFORMANCE_REVISION.md`。
- SHA-256：`baebc59f977e9e98510c90f795df9d50f758e130ea4e6a05a7e829a9193f439c`。
- 本地副本：`build-windows-phase31/HDRShelf-windows-x64/HDRShelf-windows-x64.zip`。GitHub 页面底部 Artifacts 下载 `HDRShelf-windows-x64`，解开两层 ZIP 后启动。

## Phase 3.2 实现与验证

- 修正固定 16K /4 GiB 上限，改为 65536 边长 /16 GiB 浮点总量；GPU 所有原图块一次载入纹理数组，跨块插值，无 ROI 切换。
- 缓存 PNG 存在不再跳过 pending 元数据；重加目录清除过期 attempted 状态。暂停阻止可见和后台任务，恢复仅继续未完成任务。
- 专用缓存标记/路径设置/后台清空/默认旧缓存迁移；源素材、收藏、索引、最近记录及无关文件不参与清理。最近列表内重复预览不刷新排序。
- 新增大于 16K 的扫描线/分块完整解码、GPU 图块边界透明像素、缓存切换/清空/链接保护/迁移、目录重加、暂停恢复、最近排序回归。
- Mac Release CTest 9/9 通过：core 6.34 s、catalog 1.00 s、gallery 9.12 s、preview_math 2.08 s、preview 5.70 s、full_decode 8.33 s、cache_store 1.94 s、packaged_decode 1.36 s、gui_smoke 1.35 s。
- 缓存设置 200% 缩放截图已检查；清理后暂停、设置切换、源文件和用户数据保留均有界面回归。
- Mac 原生 Cocoa GPU 回归 3/3（含初始化/清理），检查 32768 宽纹理数组、跨图块透明插值及曝光；实际 32K×16K 内存/RTX 性能仍未测。

### Phase 3.2 Windows 验证与交付

- [成功运行 36509508326 / 下载入口](https://github.com/RollingL/HDR_preview/actions/runs/36509508326)，源码提交 `643f9fe69fd8cf58f2a876f8d0a42368666ebd4e`。
- Windows CTest 9/9：core 13.55 s、catalog 1.93 s、gallery 10.15 s、preview_math 0.54 s、preview 5.21 s、full_decode 5.66 s、cache_store 0.11 s、packaged_decode 0.22 s、gui_smoke 0.41 s。便携包隔离环境启动/解码自检通过。
- Windows 明确跳过两项 ACL、原生 GPU 像素和 Unix 符号链接夹具；Mac 原生 GPU 及链接保护已测，Windows RTX/目录链接仍待实机。
- ZIP 32,305,736 字节、98 条文件，完整性检查通过，包含 `PHASE_3_2_ACCEPTANCE.md`。
- SHA-256：`500d21ac118e1109ed59052ef823c82fcc8f63ed6974109f681f5df73e010266`。
- 本地副本：`build-windows-phase32/HDRShelf-windows-x64/HDRShelf-windows-x64.zip`。下载 GitHub Artifacts 的 `HDRShelf-windows-x64`，解开两层 ZIP 后运行。

## Phase 3.3 实现与验证

- 单一暂停/继续控制，固定 4 路；独立手动刷新队列在暂停时也可运行，更新变更文件版本/尺寸/显示路径，完成后仍暂停。
- 目录树右键移除与工具栏共享流程；子目录及受其他根目录覆盖的路径用排除实现，源文件保留。扫描中禁止移除；再次添加可解除对应精确排除。
- 路径身份键保持不变，文件/目录显示字段保留实际大小写，大小写变化会更新现有卡片和目录树。Windows 系统文件句柄获取真实拼写，离线保留既有显示。
- schema 1→2 前用 VACUUM INTO 备份包含 WAL 的完整索引；新增 display_path 与路径标签，收藏和最近记录的键不变。
- Mac Release CTest 9/9：core 4.53 s、catalog 0.58 s、gallery 8.24 s、preview_math 0.59 s、preview 2.87 s、full_decode 4.92 s、cache_store 0.12 s、packaged_decode 0.74 s、gui_smoke 0.56 s。
- 回归覆盖固定并发峰值 4、暂停状态刷新未变与已变素材、筛选切换不丢手动任务、目录菜单实际确认与源文件保护、显示大小写更新、旧索引备份及收藏/最近关联。首轮菜单测试模拟 done() 未代表点击确认，改为点击真实“是”按钮后通过。
- 已检查 3840×2160 /200% 图库截图；Windows 大小写 API 已由 CI 验证，实际 4K 菜单交互仍待用户测试。

### Phase 3.3 Windows 验证与交付

- [成功运行 36513089759 / 下载入口](https://github.com/RollingL/HDR_preview/actions/runs/36513089759)，源码提交 `4721af43bb6ee1e35082aac09906c20f262a95bf`。
- Windows CTest 9/9：core 10.86 s、catalog 1.69 s、gallery 10.23 s、preview_math 0.50 s、preview 5.22 s、full_decode 6.84 s、cache_store 0.11 s、packaged_decode 0.22 s、gui_smoke 0.45 s。便携包隔离环境启动/解码自检通过。
- Windows 混合大小写路径、不同大小写去重、收藏/历史关联、旧索引备份迁移、暂停时刷新、右键确认移除全部通过。延续跳过两项 ACL、offscreen GPU 像素、Unix 链接夹具；菜单出现 offscreen 字体警告，原生 4K 菜单仍需实机检查。
- ZIP 32,313,798 字节、99 条文件，完整性检查通过，含 `PHASE_3_3_ACCEPTANCE.md`。
- SHA-256：`329a506dc295d596f7faf7163c4cdf9c9e3ff2f4c5a2be9ec4dac77b36d11939`。
- 本地副本：`build-windows-phase33/HDRShelf-windows-x64/HDRShelf-windows-x64.zip`。下载 Artifacts 的 `HDRShelf-windows-x64`，解开两层 ZIP 后运行。

## Phase 4 实现与验证

- 新增文件操作菜单和图库右键菜单：复制所选路径、定位第一项、批量移入回收站；多选原生拖出只提供复制。
- 确认窗口包含数量与可滚动完整路径，默认取消；后台逐项回收、版本复核、取消剩余项和结果报告。成功项保留索引/收藏/历史，标为丢失，恢复后可重新扫描。
- 新增完全重复窗口：按大小筛选→完整 SHA-256→逐字节核验；明确选择保留项和待清理项；硬链接标记与保守空间估算；清理前核验整组，每项前后检查保留项。
- 查重和清理均可取消，关闭窗口异步等待取消结束；每次清理尝试后丢弃分组，要求重新检查。无持久化哈希复用，窗口打开期间暂停图库扫描/缩略图以避免竞争。
- 修复审查发现的旧扫描批次竞态：被文件操作取消的扫描，即使文件操作先结束，其剩余批次也不能覆盖删除状态。
- Mac Release CTest 12/12：core 4.49 s、catalog 0.69 s、gallery 8.44 s、preview_math 0.59 s、preview 3.11 s、full_decode 4.76 s、cache_store 0.12 s、duplicates 0.32 s、file_operations 0.31 s、duplicate_dialog 0.50 s、packaged_decode 0.74 s、gui_smoke 0.57 s。
- 新增查重测试 9 个功能用例、文件操作 6 个、查重界面 3 个（不含 init/cleanup）。覆盖内容与名称无关、硬链接、同尺寸内容变化、取消、整组复核、保留项失联、部分失败、默认取消和异步关闭；仅临时夹具及模拟回收，不对用户素材删除。
- 已检查图库 3840×2160 /200% 与查重窗口 /200% 截图；调整保留列宽和路径中间省略，保留文件名可辨。布局检查不替代 Windows 原生 DPI。
- 实现边界见 [Phase 4 说明](PHASE_4_IMPLEMENTATION.md)，实机步骤见 [Phase 4 验收](PHASE_4_ACCEPTANCE.md)。

### Phase 4 Windows 验证与交付

- [成功运行 36515334031 / 下载入口](https://github.com/RollingL/HDR_preview/actions/runs/36515334031)，源码提交 `9907c4eac90e0f19e4c9855289bd0111f844a399`。
- Windows CTest 12/12：core 10.95 s、catalog 1.57 s、gallery 9.54 s、preview_math 0.49 s、preview 5.00 s、full_decode 5.66 s、cache_store 0.10 s、duplicates 0.11 s、file_operations 0.21 s、duplicate_dialog 0.59 s、packaged_decode 0.21 s、gui_smoke 0.39 s。隔离 PATH 的便携包窗口启动和解码自检通过。
- Phase 4 新增的 18 个功能用例均通过、无跳过，包括 NTFS 硬链接测试。既有两项 ACL、offscreen GPU 和 Unix 链接夹具继续明确跳过，不视为实机通过。
- ZIP 32,368,374 字节、100 条文件，完整性检查通过，含 `PHASE_4_ACCEPTANCE.md`。
- SHA-256：`4aa53c4f9359908089e57a64fdc0f86065aaaca00fd4d3409ef4870145cb3fdf`。
- 本地副本：`build-windows-phase4/HDRShelf-windows-x64/HDRShelf-windows-x64.zip`。下载 Artifacts 的 `HDRShelf-windows-x64`，解开两层 ZIP 后运行。

## Phase 4.1 实现与验证

- 删除取消扫描和每 5 分钟刷新，取消启动时扫描；已管理目录由用户手动刷新，新加目录保留首次扫描。信息/缩略图暂停与手动刷新所选保持原行为。
- 删除工具栏“文件操作”、目录和状态筛选下拉框。保留右键操作、目录树导航；“全部素材”成为明显的独立按钮，可清除搜索/筛选与最近/目录导航。
- 普通回收站及重复清理成功后批量移除图库索引，不再制造丢失提示；失败项保留。已丢失/离线记录可右键“从图库移除”，确认后后台再次检查，已恢复文件保留。仅移除记录，收藏与最近记录独立备份保留。
- “文件查重”内嵌主窗口，所有分组展开显示缩略图、文件名和路径；可跨组勾选清理，每组选中全部时禁止操作。确认窗口列出保留与删除路径，再后台逐组完整核验。
- 查重缩略图仅处理可见项，固定 4 路独立进程，内存缓存 32 MiB；清理或返回前取消并异步等待解码退出。查重页面下关闭主窗口会先取消并等待任务结束，再正常退出。
- Catalog::removeFiles 使用批量事务，错误整批回滚；旧扫描结果抑制保持，防止已移除记录被迟到结果重新插入。
- Mac Release CTest 14/14：core 4.59 s、catalog 0.61 s、gallery 7.63 s、preview_math 0.60 s、preview 2.97 s、full_decode 4.79 s、cache_store 0.12 s、duplicates 0.41 s、file_operations 0.90 s、duplicate_dialog 1.65 s、packaged_decode 0.78 s、gui_duplicate_smoke 0.37 s、gui_duplicate_close_smoke 0.38 s、gui_smoke 0.59 s。
- 回归覆盖批量移除/事务回滚/收藏恢复、不启动自动扫描、缺失记录确认/恢复保护、右键选择、分组缓存缩略图、真实 HDR 独立进程缩略图、跨组模拟清理成功与部分失败、禁止整组删除、嵌入返回与主窗口关闭。清理测试仅重命名临时夹具，不执行系统回收站。
- 已检查图库 3840×2160 /200% 与分组查重页面 /200% 截图，缩略图、文件名/路径、全部素材入口和滚动条无重叠。Windows 原生 4K 行为待实机。

### Phase 4.1 Windows 验证与交付

- [成功运行 36531607527 / 下载入口](https://github.com/RollingL/HDR_preview/actions/runs/36531607527)，源码提交 `96398d23f5de2d686fb508e4a79c4647b0125378`。
- Windows CTest 14/14：core 10.61 s、catalog 1.89 s、gallery 9.39 s、preview_math 0.48 s、preview 5.09 s、full_decode 5.54 s、cache_store 0.11 s、duplicates 0.11 s、file_operations 0.39 s、duplicate_dialog 1.68 s、packaged_decode 0.24 s、gui_duplicate_smoke 0.22 s、gui_duplicate_close_smoke 0.19 s、gui_smoke 0.39 s。便携包隔离环境窗口启动与解码自检通过。
- 新增索引批量移除/回滚、图库简化、丢失记录移除、分组缩略图、跨组模拟清理、嵌入页面返回/退出全部通过。延续跳过两项 Windows ACL、offscreen GPU 和 Unix 链接夹具。
- ZIP 32,385,960 字节、101 条文件，完整性检查通过，包含 `PHASE_4_1_ACCEPTANCE.md`。
- SHA-256：`5500dc8cc35c0445c488e438bf3518bb36d590b2d9271e54bf6d9c9234153173`。
- 本地副本：`build-windows-phase41/HDRShelf-windows-x64/HDRShelf-windows-x64.zip`。GitHub 页面 Artifacts 下载 `HDRShelf-windows-x64`，解开两层 ZIP 后运行。

## Phase 4.2 实现与验证

- 主程序在打开数据库前建立单实例锁；重复启动通过本地通信激活已有主窗口或模态窗口。独立解码/自检进程不受影响。活跃锁不因时间过久被夺取，异常退出后由 Qt 检测旧进程并恢复。
- 点击丢失提示清除其他筛选并查看全部丢失/离线记录；全部素材、目录与最近预览可退出此模式；加入“筛选方式”“排序方式”标签。
- 查重改为可缩放/最大化的独立窗口，关闭时异步等待后台退出。路径使用明亮灰蓝色；右键支持单项与多项勾选/取消，硬链接和每组保留约束保持。
- 删除底部日志区域；异常/清理结果通过顶部“查看详情”按需打开，最多保留最近 1000 条，重扫清空。
- Mac Release CTest 15/15 通过（调整 Windows 测试夹具后复跑 28.01 s）。新增多进程同时启动、已有实例激活、正常退出重启、强制结束恢复、百日活跃锁保护、不可用目录回归；丢失跳转/导航退出、右键批量勾选、详情及独立窗口开关检查通过。
- 已检查查重 /200% 与图库 3840×2160 /200% 截图，路径文字清晰、筛选标签无重叠；不替代 Windows 原生 DPI、窗口激活和回收站验收。测试文件操作仅使用临时夹具和模拟回收。

- Windows 首轮编译及其余 14 项测试通过，单实例测试有两处夹具平台差异：父进程阻塞事件循环妨碍 Windows 命名管道连接；持有中的 Windows 锁文件不允许改写时间。测试改为事件循环等待、构造真实活跃 PID 的旧锁记录，保持检查范围。Mac 原生查重窗口打开/关闭冒烟退出码 0。

- Windows 第二轮旧锁夹具通过，激活测试仍失败；复核 Qt Windows 管道实现，服务端提前断开可能令客户端写入完成等待失败。改为发送端完成写入后断开，服务端保留超时回收；Mac 全量 15/15 再次通过（32.21 s）。

- 第三轮 Windows 激活仍未通过，单独延后关闭不足以解决。改用双向请求/确认，收到服务端确认才视为激活成功，不再依赖同步写入通知；Mac 15/15 通过（34.14 s）。

### Phase 4.2 Windows 验证与交付

- [成功运行 36537667237 / 下载入口](https://github.com/RollingL/HDR_preview/actions/runs/36537667237)，源码提交 `ecd5870e3765c4a98639f74a9f7b6c46b8bfdcdc`。
- Windows CTest 15/15：core 9.67 s、catalog 1.53 s、gallery 9.34 s、preview_math 0.75 s、preview 4.62 s、full_decode 5.92 s、cache_store 0.08 s、single_instance 2.54 s、duplicates 0.08 s、file_operations 0.32 s、duplicate_dialog 1.71 s、packaged_decode 0.18 s、gui_duplicate_smoke 0.18 s、gui_duplicate_close_smoke 0.16 s、gui_smoke 0.37 s。便携包隔离 PATH 的启动和解码自检通过。
- 单实例激活、并发启动、正常/异常退出恢复、活跃旧锁保护全部通过，无跳过。既有两项 ACL、offscreen GPU 和 Unix 链接夹具仍明确跳过。
- ZIP 32,396,386 字节、102 条文件，完整性检查通过，含 Qt6Network.dll、本次验收指南和匹配源码的 BUILD_INFO。
- SHA-256：`128cfd631336539e681dbcb09fa34507a3ac45dae40f74df6b20d5eb072e5d1d`。
- 本地副本：`build-windows-phase42/HDRShelf-windows-x64/HDRShelf-windows-x64.zip`。下载 Artifacts 的 `HDRShelf-windows-x64`，解开两层 ZIP；升级前先退出旧版。

## Phase 5 实现与验证

- 用户明确确认 Phase 4.2 本轮 Windows 实机验收成功。仅记录本轮清单通过，不将尚未测量的历史性能数据视为通过。
- 新增 GPU 2:1 经纬度全景环视，拖动旋转、FOV 30°–110°、重置与二维切换；共用完整浮点纹理、曝光和映射，无 ROI 或重复上传。GPU 不可用或图像非 2:1 时禁用环视并说明原因。
- 缩略图限额后台检查，标识与命名保护；清空/切换缓存等待维护任务完成。解码响应限制 1 MiB 并校验，超时后继续后续任务；启动时不删除可能仍被其他实例使用的浮点临时目录。
- 两份各 1 MiB 诊断日志，记录版本、Qt 警告及解码异常；导出在线程中执行，仅导出环境信息与日志，不附带图像/数据库。索引恢复采用保留全部文件后手动重建，见 RECOVERY.md。
- Mac Release CTest 17/17 通过（38.24 s），涵盖超时→非法响应→正常解码、已有崩溃/取消恢复、缓存限额与原文件保护、日志轮换与失败导出。
- Mac Cocoa 原生 GPU 环视测试 5/5（含 init/cleanup）通过，数值覆盖方向、极点、水平接缝混合、曝光、窗口比例和纹理上传次数；原生预览模式/二维纹理回归 4/4 通过。200% 截图检查通过，Windows RTX 5090/4K 性能仍待实机。
- 本机合成 1 万索引写入 46 ms、读取 9 ms；模型筛选 p95 约 4.11 ms；8 张微型 EXR 四路 373 ms。不能替代真实大图、完整启动、Windows 性能验收。

- Windows 首轮编译及环视/诊断等 16 项通过，core 恢复测试发现非法响应的早返回仍持有 response.json 句柄，导致 Windows 不能删除临时目录；修复为解析/交付前关闭文件，并补充超大响应的同类回归；Mac 全量 17/17 再次通过（37.32 s）。

- Windows 第二轮 core 恢复测试通过；full_decode 的旧测试在维护任务尚未结束时同步断言空闲，已改为等待后台维护真正完成，再继续验证缓存位置恢复。

### Phase 5 Windows 验证与交付

- [成功运行 36542359833 / 下载入口](https://github.com/RollingL/HDR_preview/actions/runs/36542359833)，源码提交 `57ff9aa9d313fc60ee72719eb540db9fa00dacc7`。
- Windows CTest 17/17 通过，便携包隔离 PATH 启动与解码自检通过。超时、非法/超大响应、临时目录清理和缓存恢复均通过。
- 无显示服务器的 CI 明确跳过两项原生 GPU 检查；原有两项 Windows ACL、Unix 链接夹具继续跳过。Mac 原生 GPU 数值测试通过，不能代替 Windows RTX 驱动实测。
- Windows 合成 1 万索引：写入 103 ms、读取 24 ms、模型筛选 p95 约 5.23 ms；8 张微型 EXR 四路 602 ms。仅供回归，不代表完整启动或真实 16K 环视性能。
- ZIP 32,411,201 字节、104 条文件，完整性检查通过，包含 PHASE_5_ACCEPTANCE.md、RECOVERY.md 及匹配源码的 BUILD_INFO。
- SHA-256：`ba9b0dc1eb2091d5b17c2dd2552a5f09656b500e276fd4db93ac0d093a835d87`。
- 本地副本：`build-windows-phase5/HDRShelf-windows-x64/HDRShelf-windows-x64.zip`。GitHub Artifacts 下载 `HDRShelf-windows-x64`，解开两层 ZIP 后运行；先退出旧版。

## Phase 5.1 实现与验证

- 用户确认 Phase 5 本轮实机验收全部成功，新增八项反馈在本阶段处理。
- 自动曝光为可切换的选中按钮：关闭恢复手动 EV，手动调节退出自动模式，切换映射保留开关；移除曝光重置。开关快速切换、加载时开启与切图的过期结果均有回归。
- Ctrl + 滚轮调节缩略图，与持久化滑块同步；右键收藏/取消及刷新所选，保留原工具栏入口；右上角金色星标；目录右键“刷新扫描选定目录”遵循排除规则，仅核对所选子树；↑／↓ 互斥按钮切换排序，在最近预览中禁用。
- 完整预览最多 32 解码线程、64 MiB 输入批次及 512 扫描线；复用输入和 RGBA 输出缓冲区，避免初始化后立刻覆盖，连续条带一次写入。工作进程仍流式输出，不展开完整原图；缩略图并行预算不变。颜色转换保持原算法，未采用可能改变低位数值的恒等转换跳过。
- 诊断包含工作进程总耗时、读取/解压、颜色处理、临时写入、主进程浮点读取与 GPU 纹理准备/上传提交（不含 GPU 完成等待）。
- M1 本机 8192×4096 half ZIP EXR，旧版与新版交替各 4 次热读取：扫描线中位 0.4005→0.4025 秒，分块 0.3865→0.3435 秒（约快 11%），显式 Rec.709 色度扫描线 0.4255→0.4270 秒。三种样本的 512 MiB 输出 SHA-256 与旧版完全一致。扫描线工作进程峰值 RSS 68→217 MiB，分块 67→76 MiB；以有界额外内存换较大的并行批次。主进程 512 MiB 读取微基准 215.5→211.5 ms，变化较小。不包含 GPU/界面，不代表目标 Windows 或真实 16K/32K 的固定提速。
- Mac Release CTest 17/17 通过（39.06 s）；Mac 原生 GPU 自动曝光/模式切换/完整纹理 5/5（含 init/cleanup），无跳过。图库 3840×2160 /200% 与预览 /200% 截图已检查，星标、排序箭头和曝光行清晰。高 DPI 鼠标锚点测试夹具改为按物理像素扩大，避免 100% 图像小于视口而无法平移；该项重新通过。Windows 结果如下；用户随后确认本阶段功能全部实机验收通过。

### Phase 5.1 Windows 验证与交付

- [成功运行 36546842656 / 下载入口](https://github.com/RollingL/HDR_preview/actions/runs/36546842656)，源码提交 `0292587d315cf70bbadf0ec1d6d2d80d6f2686f3`，版本 0.5.1。
- Windows CTest 17/17 通过（49.11 s）；图库 21 个、预览 8 个、完整解码 9 个通过（含 init/cleanup），新增八项交互及全像素/色度回归均通过。隔离 PATH 的便携包窗口和 HDR/EXR 解码自检通过。
- CI 继续明确跳过两项 Windows ACL、Unix 链接夹具及两项原生 GPU 检查；Mac 原生 GPU 已测，本轮功能已由用户确认实机通过；尚无真实大图具体计时，不推断数值性能目标已达成。
- ZIP 32,416,692 字节、105 条文件，完整性通过；BUILD_INFO 源码匹配，内含 PHASE_5_1_ACCEPTANCE.md。
- SHA-256：`46cb1a0ecb21170fc48905216b5fb555a30f565baa3b831719f9bc1f2fd75db0`。
- 本地副本：`build-windows-phase51/HDRShelf-windows-x64/HDRShelf-windows-x64.zip`。登录 GitHub 下载 Artifacts 的 `HDRShelf-windows-x64`，解开两层 ZIP，先退出旧版再运行。

## 2026-09-30 验收与交接

- 用户确认本阶段功能全部验收，下一步界面重构交给另一 Codex 对话。
- 新增 [界面重构交接](UI_REFACTOR_HANDOFF.md)。本轮仅修改文档，未重跑构建测试。
- 保留历史验收原始记录，不将本次确认扩展为全部性能数值或 Phase 6 发行验证通过。

## 界面重构 0.5.2

### 目标与实现

- 用户参考图作为视觉标准：贯穿侧栏、搜索顶栏、中间操作/筛选/排序与网格、右侧图文详情。独立 GalleryShell/FlowLayout、AssetDelegate、AssetInspector 与统一 ui_tokens/Lucide 图标。
- 保留0.5.1全部操作与底层数据结构。新增网格/列表切换、卡片勾选与收藏导航；原收藏/取消/刷新工具区入口继续可用。详情使用已缓存缩略图，不触发源图解码。
- 移除旧内嵌TileDelegate、顶部跨三栏的堆叠布局及纯文本详情拼装，保留状态、颜色、错误等真实信息。标签/备注未实现持久化，因此不展示虚假输入框。
- 预览、查重、缓存设置同步紧凑主题；Qt Svg新增动态链接依赖，图标与许可证随便携包部署。

### 自动化与视觉验证

- Mac Release CTest 17/17通过（39.83秒）；新增图库回归覆盖导航、独立多选、视图切换、图标资源、窄窗控件边界与源文件保留。
- 原生Cocoa GPU：预览5/5、全景5/5通过（含初始化/清理），无跳过。原有取消、过期结果与文件保护继续由完整回归覆盖。
- 已完成实施→运行截图→对照→修正→复查。1672/1280/960 DIP截图检查通过；修正侧栏/详情比例、图标压缩、缺失图标、长路径纯文本与日期换行、窄窗卡片裁切；补充任意字符路径换行及高度断言。截图只使用临时测试素材，保存在忽略的build/ui-review。
- Windows构建与便携包通过（见下）；Windows 4K 100/150/200%实机待验收。未据本机结果推断目标机性能。

### Windows验证与交付

- [成功运行36665033202 / 下载](https://github.com/RollingL/HDR_preview/actions/runs/36665033202)，源码提交 `90521815a574dfa907a2895ffe98e7fe2acc286d`，版本0.5.2。
- Windows CTest 17/17通过（51.53秒），图库22个检查通过且无跳过（含初始化/清理）。便携包隔离PATH窗口启动与HDR/EXR解码自检通过。
- 原有两项Windows ACL、一项Unix链接夹具及两项原生GPU检查明确跳过。Mac原生GPU通过；Windows目标机DPI、驱动和交互仍待实机。
- ZIP 32,448,582字节，107条文件，完整性检查通过；BUILD_INFO源码匹配，Qt6Svg.dll、新版使用说明、UI_REFACTOR_ACCEPTANCE.md与Lucide许可证齐全，未发现素材、用户数据库或开发工具目录。
- SHA-256：`a06f083b27d28b5642e2698d9e1cad5705caa741cd123c9cf8efb3f17d9efd10`。
- 本地：`build-windows-ui/HDRShelf-windows-x64/HDRShelf-windows-x64.zip`。GitHub Artifacts下载HDRShelf-windows-x64后解开两层ZIP，先退出旧版再运行。
- 较早运行36664727495和36664858484因后续界面边界修正/使用说明更新主动取消；最终交付仅以上述成功运行与源码为准。

### 遗留与差异

- 保留Windows原生标题栏；品牌使用Lucide光圈图标，未仿制参考图彩色标志或macOS交通灯。
- 为保留全部功能，排序/批量收藏有独立紧凑行；右侧显示现有颜色与读取信息，无标签/备注。卡片显示实际素材，测试截图为合成夹具。
- 新版验收见 [UI_REFACTOR_ACCEPTANCE.md](UI_REFACTOR_ACCEPTANCE.md)。

## 下一步

1. 按UI_REFACTOR_ACCEPTANCE.md完成0.5.2 Windows高DPI实机验收。
2. 根据实机反馈处理问题。
3. 随后推进Phase 6发行验收。

## 已知限制/外部依赖

- 本机无 Windows x64 环境；用户已确认 Windows 11 基础预览、拖放与回收站成功；高 DPI、超长路径、系统具体版本与硬件信息尚未记录。
- macOS 27 超出 Qt 当前支持表明确列举版本，需要运行验证。
- Mac 验证依赖来自 conda-forge，Windows 发行依赖来自官方 Qt/vcpkg，两端来源差异需测试。
- 本机 Git 已完成认证和推送；远程为私有仓库，尚未发布 Release。

## 0.5.3 视觉校准

- 按用户UI_VISUAL_SPEC/target/current保留三栏，调整顶部搜索、三行工具区、侧栏节奏、卡片与详情信息密度。保留所有直接操作、真实暂停状态和文件安全约束，无标签/备注业务新增。
- 已执行真实Cocoa主应用截图、五项差异修正及再次截图；1672×940、1280×800、960×680逻辑客户区，DPR2。27个临时HDR通过正常扫描/独立解码；13张状态截图与几何记录位于被忽略的build/ui-refinement/final。
- Mac CTest18/18通过（新增真实主程序截图回归），最后布局调整后图库与截图两项再次通过；原生GPU预览5/5、全景5/5通过。详情内容自适应导致的窄窗递归刷新已在运行中发现并修复；增加路径、批量状态、布局与动态计数回归。
- Windows首轮CI 36669165818编译成功，图库中发现Windows复制分隔符测试预期和详情窄窗最小宽度两项问题，已修正并新增真实主程序截图CTest。第二轮CI 36670035349成功，Windows CTest18/18通过（图库24个结果行全部通过，无跳过），隔离环境启动/解码自检与打包通过；Windows 11 DPI、拖放/回收站及性能实机验收未宣称完成。
- 详细文件清单、五项修正、残留差异及复现方法见[视觉校准报告](UI_REFINEMENT_REPORT.md)。

### 0.5.3 Windows交付证据

- 程序提交：`fe6e4c8febd83ccb2eded0cd5340545d3e2e3825`。
- [成功构建与下载入口](https://github.com/RollingL/HDR_preview/actions/runs/36670035349)。18/18 CTest通过；原有两项Windows ACL、一项Unix链接夹具及两项原生GPU检查明确跳过，未当作通过用例。
- 便携包本地路径：`build-windows-ui-refinement/package/HDRShelf-0.5.3-windows-x64.zip`。32,472,342字节、107个条目，ZIP完整性校验通过；版本、程序提交、Qt6Svg及qwindows插件已核对，无素材/数据库。
- SHA-256：`a7ed6d275438ffe6092fe0839cb1625c89124515b71b45dc201645433bcbf927`。
- Windows CI主程序额外完成13张多尺寸截图，边界检查通过。但offscreen字体后端无字体，文字显示为缺字框，只能用于布局/状态检查，不作为Windows文字观感验收。Mac Cocoa原生截图正常；Windows 11原生字体、100/150/200% DPI及实际操作按0.5.3验收清单执行。
