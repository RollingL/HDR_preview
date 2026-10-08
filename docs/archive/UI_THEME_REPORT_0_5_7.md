> 历史记录：保留当时的实现、指令和验收状态，不代表当前任务。当前状态见 [PROJECT_STATUS](../PROJECT_STATUS.md)，接手见 [HANDOFF](../HANDOFF.md)。

# 0.5.7 主题与下拉框报告

## 修改

- 双层框来自圆角列表之外的 Qt 弹出容器。新增 combo_popup helper 保留原生选择、键盘及滚动，去掉容器边框与平台矩形阴影，透明背景配合圆角裁切；列表边框为唯一可见轮廓。
- 设置提供深色、浅色、随系统，即时应用并保存。没有偏好时默认深色，手动选择不受系统切换干扰。
- 深色主背景、侧栏、卡片、输入框、普通边框和选中底色改为中性深灰；蓝色主操作和选中描边保留。
- 品牌图标按当前主题绘制，修复手动切换仍使用旧蓝色的问题。

## 文件

src/theme.{h,cpp}、ui_tokens.h、combo_popup.{h,cpp}（新增）、cache_settings.cpp、main.cpp、gallery.cpp；tests/test_theme.cpp、test_combo_popup.cpp（新增）、test_gallery.cpp、visual_capture.cpp；CMake、Windows 打包脚本、DESIGN 和阶段/验收/使用文档。没有变更数据库、扫描、解码、搜索或文件管理逻辑。

## 验证

- 本机完整 CTest 22/22 通过（58.65 秒）；品牌绘制小修后图库、主题、弹层和主程序截图定向 4/4（25.23 秒）通过。
- 第一轮 Cocoa 真实截图：build/ui-057/pass1；下拉框只剩单层边框，四角外背景透明；设置页三种选择可用，无文字溢出。
- 原生主题 8/8、弹层 4/4 通过。覆盖默认值、保存恢复、系统与手动优先级、禁用项跳过、Enter/Escape、长列表滚动和尺寸变化。
- 第二轮真实截图：`build/ui-057/final`（主程序 18 帧、浅深弹层、三种设置状态）。150%/200% 模拟缩放弹层各 4/4 通过；设置主题界面定向 3/3。
- Windows 22/22 CTest（86.26 秒），新增主题 8/8、弹层 4/4、图库 33/33 结果通过；原有 9 项平台条件用例跳过，未计作实机验收。

## 待实机

Windows 11 的原生窗口、100/150/200% DPI、多显示器和屏幕边缘弹层仍须按验收清单复核；本机模拟缩放不能替代目标机器结果。平台阴影已移除，弹层保留清晰单层边线。

## Windows 交付

- [成功 CI 37727963740](https://github.com/RollingL/HDR_preview/actions/runs/37727963740)，源码 `f3144e5785cf1658e2caf62e7c85ec93bb57739c`。
- 隔离 PATH 便携包启动/解码自检通过。ZIP CRC、版本、提交、验收文件检查通过，无素材、用户数据库或开发源文件。
- 包：`build-windows-ui-theme-057/package/HDRShelf-0.5.7-windows-x64.zip`，111 条文件、32,511,781 字节。
- SHA-256：`18f2f5d6d9a89a72f5b61c35b157d633b9ab3f86ae9ccada1502f3681a358b63`。

实现、自动化与便携包交付完成；Windows 11 原生弹层与 DPI 实机验收待用户执行。
