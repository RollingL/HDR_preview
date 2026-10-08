# HDR Shelf 产品约束

<!-- impeccable:product-schema 1 -->

## Platform

Windows 11 原生桌面应用（Qt Widgets）；macOS 为开发与回归环境。

## 用户与用途

个人/内部用户离线预览、搜索与管理分散的 HDR/EXR 素材。目标约一万文件、4K–16K HDRI；目标机 3840×2160、64 核 CPU、RTX 5090、64 GB RAM。

## 已确认约束

当前以用户于 2026-10-08 实机验收通过的 0.5.8 为基线，需求已满足、开发暂停。C++20、Qt 6 Widgets、OpenImageIO、SQLite。保留完整浮点原图预览、360°、收藏、最近、查重与全部操作；不改数据库和后台逻辑。预览不写源图、删除只走回收站、离线保留用户数据。详细约束以 PROJECT_CONTEXT.md 和 docs/HANDOFF.md 为准。

## 视觉权威

用户于 2026-09-30 提供的 `/Users/abc/Downloads/界面.png` 决定三栏骨架；2026-10-08 新提供的两张 Eagle 截图决定当前配色、按钮与文字间距。后续用户已要求默认中性深灰、手动主题等修正，当前以 DESIGN.md 与已验收实现为准。旧任务书不提供继续开发授权。图片中的标签/备注、AI 功能未成为产品持久化功能。
