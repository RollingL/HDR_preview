# HDR Shelf 产品约束

<!-- impeccable:product-schema 1 -->

## Platform

Windows 11 原生桌面应用（Qt Widgets）；macOS 为开发与回归环境。

## 用户与用途

个人/内部用户离线预览、搜索与管理分散的 HDR/EXR 素材。目标约一万文件、4K–16K HDRI；目标机 3840×2160、64 核 CPU、RTX 5090、64 GB RAM。

## 已确认约束

当前发布版本为 0.5.11，已合入 main，尚待用户实机验收；最后一次用户实机验收为 2026-10-08 的 0.5.10，原包保留。当前没有自动接续的功能任务。C++20、Qt 6 Widgets、OpenImageIO、SQLite。保留完整浮点原图预览、360°、收藏、最近、查重与全部操作；新增需求之外不改变数据库和后台逻辑。预览不写源图、可访问原文件删除只走回收站；0.5.10 的显式删除/主动刷新可清理不可访问记录，保留源文件和独立用户历史。详细约束以 [PROJECT_CONTEXT](PROJECT_CONTEXT.md) 和 [HANDOFF](docs/HANDOFF.md) 为准。

公开发行、签名、安装器、自动更新、NAS 优化、复杂 EXR、标签/备注、材质球、视觉相似、OCIO、格式转换均不在当前范围。

## 视觉权威

当前以 DESIGN.md、已验收源码及 Release 验证包中的合成素材界面截图为依据。历史参考图可从 Git 提交 cc33325 的 docs/ui-refinement 中查阅，不能覆盖后续已确认修改。标签、备注与 AI 功能未实现，不创建假输入入口。
