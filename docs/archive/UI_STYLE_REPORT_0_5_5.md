> 历史记录：保留当时的实现、指令和验收状态，不代表当前任务。当前状态见 [PROJECT_STATUS](../PROJECT_STATUS.md)，接手见 [HANDOFF](../HANDOFF.md)。

# 0.5.5 全屏交互与界面样式

日期：2026-10-08。从已交付的 0.5.4 继续，0.5.1 仍为用户确认的功能基线。

## 本轮修改

1. 预览顶部使用“二维图像 / 360° 环视”互斥分段按钮，直接在预览窗口中接收点击，移除原模式 QComboBox 及其 popup。2:1/GPU 启用条件、曝光、二维缩放、纹理复用及切图重置保持一致。
2. 品牌图标和文字间隔 20 DIP，两行文字间隔 6 DIP；按用户后续指令，组合偏左对齐，距侧栏左缘约 26 DIP。
3. 按用户两张 Eagle 参考图调整为蓝灰画布、深色侧栏/输入、灰色选中、蓝色主操作、柔和边框；保留浅深系统主题与暂停暖色。搜索框圆角统一到 8 DIP。
4. Windows 字体优先 Microsoft YaHei UI、Microsoft YaHei，再回退 Segoe UI；macOS 使用 PingFang SC/Helvetica Neue。正文 14 DIP，字距 0.25 DIP，详情行高为 130%，素材名减轻字重。仅使用系统已安装字体。

保留三栏、全部直接操作和当前数据/文件安全约束。不新增参考图中的 AI、标签、备注业务，不改扫描、数据库或源图处理。

## 文件范围

- `src/preview.cpp`：模式按钮及既有状态迁移；`tests/test_preview.cpp`：真实鼠标/F11/Esc 回归及全屏截图。
- `src/gallery.cpp`：品牌组合；`tests/test_gallery.cpp`：品牌间距/左边距断言，既有长文与反复缩放回归。
- `src/theme.cpp`、`src/ui_tokens.h`、`tests/test_theme.cpp`：主题、字体、状态和对比度。
- `src/asset_widgets.cpp`：标题字重、卡片边框、详情行距及包含段落格式的独立高度测量。
- `src/main.cpp`：版本；另修正关闭主窗口 smoke 检查中的竞态，只影响测试参数路径。原检查在正常隐藏后仍要求图库可见；改为等待正常事件循环退出后验证隐藏、子窗口销毁和忙碌状态解除。
- CMake、打包脚本、产品/设计/阶段文档和使用说明；新增本报告与 `UI_STYLE_ACCEPTANCE_0_5_5.md`。

## 验证与真实截图

- 本机统一构建、CTest 19/19（56.51 秒）通过。首轮发现详情行距处理抑制原更新通知，已恢复为一次通知，批量收藏 1000/10000 项回归通过。首轮另发现关闭 smoke 的时序问题，修正后专项连续运行 10 次通过。
- 原生 Preview 15/15，无跳过，包含带父窗口的 F11、按钮入全屏、鼠标切换、Esc、曝光保留和 GPU 不重复上传。
- 原生图库定向 5/5；150%/200% 模拟缩放各 5/5。覆盖浅深各 100 次最小/大窗口往返、长错误信息、列表/缩略图切换、搜索和品牌几何检查。
- 真实主程序 Cocoa 截图两轮：`build/ui-style-055/round1/`、`build/ui-style-055/final/`，各 18 帧；1672/1280/960 DIP，DPR 2，临时 RGBE 经正常扫描和独立解码。第二轮修正详情内容区域的背景继承。用户随后要求品牌偏左，更新后的最终 18 帧在 `build/ui-style-055/final-left/`，图库/主程序截图回归再次通过。
- 预览截图：`build/ui-style-055/fullscreen-panorama.png`、`preview-panorama.png`。这是实际 PreviewDialog，素材为测试生成的均匀 HDR，因此画面呈均匀灰色。
- 本机字体为苹方回退，不能据此确认 Windows 微软雅黑的最终字形与度量。

## 边界与剩余差异

Windows 的原下拉故障未在 Mac 直接复现；新控件消除了模式切换对独立 popup 的依赖，但仍需目标机复验全屏点击。Windows 11 字体、4K DPI、系统主题通知与目标 GPU 性能也需要实机证据。

本轮按参考图校准配色/文字，保留当前等宽素材卡片和完整信息，没有改成 Eagle 瀑布流；不复制宣传图的玻璃背景与大型字体。预览色调映射仍为下拉选择，实机清单包含其全屏操作。

## Windows 与便携包

- [CI 37719311796](https://github.com/RollingL/HDR_preview/actions/runs/37719311796) 成功，源码 `247655488e6a12ca7604aa25f5c9c49ec12bb79b`，Qt 6.11.2。Windows CTest 19/19（76.74 秒）；图库 30、主题 6 项通过；新增全屏检查的 CPU 路径通过。
- 用例层面仍跳过 ACL 2 项、Unix symlink 1 项、原生 GPU 4 项。Mac 原生 Preview 15/15 不代替 Windows GPU 全屏实机验证。
- Windows offscreen 生成 18 帧及几何记录，但字体后端未找到字体，文字为缺字框；不作为 Windows 原生字体视觉验收证据。
- 便携包隔离开发环境 PATH 后启动/独立解码自检通过，ZIP CRC 通过，版本/源码/Qt 插件/许可/新清单已核对。109 条文件、32,496,053 字节；不含素材、用户数据库或字体文件。
- 本地包：`build-windows-ui-style-055/package/HDRShelf-0.5.5-windows-x64.zip`。
- SHA-256：`e235287544ac925217d736e7205b157e24e1d62ae211c7b24e6164734b45deee`。
- 早先运行 37719175033 因用户随后要求品牌偏左而主动取消，不是交付版本。
