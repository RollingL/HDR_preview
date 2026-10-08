> 历史记录：保留当时的实现、指令和验收状态，不代表当前任务。当前状态见 [PROJECT_STATUS](../PROJECT_STATUS.md)，接手见 [HANDOFF](../HANDOFF.md)。

# 0.5.4 界面反馈与统一回归

日期：2026-10-08。功能基线仍为用户实机验收通过的 0.5.1，本轮从 0.5.3 提交 40c7109 及其后的五项未提交审查修复继续。

## 四项反馈

| 反馈 | 修改与证据 |
|---|---|
| 搜索图标偏下、搜索框未居中 | SearchField 直接按高度绘制图标，移除受全局按钮样式影响的 leading QAction；顶栏垂直居中。960/1280/1672 宽度几何断言与原生截图通过 |
| 跟随系统主题 | 监听 Qt 系统浅深主题通知，更新 palette、QSS、卡片、图标及详情；无须重启。不改变 HDR 像素、曝光或文件数据 |
| 暂停/继续颜色区别 | 正常读取为普通按钮；暂停后“继续读取”为暖色。状态仍来自 readingPaused，焦点、禁用和文字/图标保留 |
| 反复缩至最小再放大卡死 | 移除图片/文字 resize 中改最小或固定高度的反馈链；统计行不再在布局请求中移动控件；改用 heightForWidth，图库尺寸变化合并且幂等。深浅各 100 次交替、长错误信息、网格/列表/缩略图切换测试通过 |

已保留上轮缓存 junction、批量收藏、自动曝光、GPU 缩小滤波和批量刷新修复，统一纳入回归。数据库 schema、文件删除约束和所有操作入口不变。

## 主要文件

- 布局与详情：`gallery_shell.cpp/.h`、`asset_widgets.cpp/.h`、`gallery.cpp`。
- 主题与图标：`theme.cpp`、`ui_tokens.h`、`ui_icons.cpp/.h`、下拉箭头资源；查重自绘文字也改为主题色。
- 上轮五项：`cache_store.cpp/.h`、`catalog.cpp/.h`、`preview.cpp`、`gpu_view.cpp/.h`。
- 回归：gallery/theme/preview/panorama/cache_store/catalog 测试及真实主程序 `visual_capture.cpp`。
- 版本与交付：CMake、main、打包脚本、使用说明、验收清单和阶段文档。

## 实际截图

运行真实 `build/HDRShelf --smoke-test`，Qt Cocoa，逻辑客户区 1672×940、1280×800、960×680，DPR 2。正常扫描和独立解码 27 个临时 RGBE 图案；不使用真实用户素材。

- 第一轮：`build/ui-feedback/round1/`。
- 确认轮：`build/ui-feedback/final/`，18 张原始窗口截图与 geometry.json。
- `light-running.png`、`light-paused.png`：浅色的读取/暂停状态。
- `dark-running.png`、`dark-paused.png`：深色的读取/暂停状态。
- `light-after-resize.png`：真实主应用另外连续缩放 40 次后的窗口。
- 其他截图覆盖窄窗、网格/列表、缩略图档位、长路径和详情滚动。

第二轮修正了下拉箭头资源注册与显示。无窗口平台不能切换操作系统主题，测试明确模拟 colorSchemeChanged；原生 Cocoa 使用 Qt 的主题覆盖路径。两者都不代替 Windows 设置中的实际系统通知验收。

## 自动化记录

- 本机完整 CTest：见 PROJECT_STATUS.md 的最终结果。
- 原生 Gallery 定向检查 5/5，包含两主题各 100 次缩放及搜索/按钮对齐，无跳过。
- 150%/200% 模拟缩放定向检查各 5/5；不是 Windows 4K 实机验收。
- 原生 Preview 全套 14/14、Panorama 全套 7/7，无跳过。原生首轮发现测试抓取隐藏 CPU 控件及未等待 mip 首帧的问题；改为操作实际可见渲染器，并将 GPU 准备纳入真实 busy 状态后通过。
- 主题专项 5/5，包含浅深色图标缓存、暂停/禁用及下拉箭头可见性。
- 机械样式扫描未报告问题，不能替代 Qt 真实运行检查。

## 未验证事项

Windows 11 目标机的系统主题实时通知、4K 100/150/200% DPI、连续手工拖动窗口及 RTX 5090 大图性能仍需用户验收。本机消除了已识别布局反馈路径并通过压力回归，不能将其表述为 Windows 实机已经复验。

GPU mip 会增加显存和首帧准备成本；普通方形纹理约增加基础纹理的三分之一，狭长/填充情况可能更多。全景极区仍可能偏软。缓存路径检查仍不能完全抵御外部并发替换路径。详见上轮修复记录。

## Windows 构建与便携包

- [Windows CI 37713416010](https://github.com/RollingL/HDR_preview/actions/runs/37713416010) 成功，源码提交 `ebc4bbaa5408d162acaad47c5f93f3e2b3f63bbc`，Qt 6.11.2。CTest 19/19 通过（73.26 秒）；图库 30 项、主题 5 项及缓存 junction 7 个数据行全部通过。
- 仍有 7 项用例跳过：2 项 Windows ACL、1 项 Unix symlink、4 项原生 GPU。GPU 已在 Mac 原生窗口补测；Windows 原生 GPU/权限场景仍未验证。
- 打包阶段隔离开发环境 PATH 后，启动与独立 HDR/EXR 解码自检通过。ZIP CRC 通过，108 条文件、32,493,601 字节；版本、源码提交、Qt 插件、运行 DLL、许可证和本轮验收清单已核对。
- 本机包：`build-windows-ui-feedback/package/HDRShelf-0.5.4-windows-x64.zip`。
- SHA-256：`0aa03e9c1e5cf21eac88e41347eaf45911da1f9364ba12f3e95d7a22f6d8850d`。
- Windows 真实主程序 offscreen 生成 18 帧及几何记录，位于 `build-windows-ui-feedback/logs/visual-capture/`。该后端未找到字体，文字显示缺字框；仅用于布局/状态检查，不作为 Windows 原生字体视觉验收证据。可读的原生截图见上方 Cocoa 记录。
- 此次依赖缓存未恢复任何包，重新编译 22 个依赖是约 34 分钟 CI 耗时的主要原因；测试本身未发生超时。实机步骤见 UI_FEEDBACK_ACCEPTANCE.md。
