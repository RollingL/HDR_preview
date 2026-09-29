# 项目上下文

## 用户目标

在 Windows 电脑方便地预览、搜索与管理分散在不同目录的 HDR/EXR 素材，识别完全相同的副本，避免单个坏文件拖垮图库。

## 已确定的产品选择

- Windows 11 x64；约 1 万文件，典型 4K–16K HDRI。
- 首版二维预览；普通 RGB/RGBA 或单通道、单 part、非 Deep EXR。
- 个人/内部、中文、离线；便携 ZIP；无账号、自动更新或素材上传。
- 查找完全重复并人工清理；视觉相似、360°、材质球、OCIO 工作流后置。
- 不写入源图；只索引路径；删除默认回收站。

## 实现决策

- C++20 + Qt 6 Widgets + OpenImageIO + SQLite，CMake/Ninja。
- 独立工作进程处理解码；主进程负责图库、调度和交互。
- Phase 3.1 按用户反馈改为完整浮点原图；独立进程按扫描线/分块读取，GPU 完整原图纹理数组曝光/缩放/平移；OpenGL 不可用时回退完整 CPU 图像。仅同时打开一个预览。
- 线性浮点曝光 → Reinhard/线性截断 → sRGB。缺少色度信息时明确标注线性 Rec.709 假设。
- 用户目标机：64 核 CPU、RTX 5090、64 GB RAM、3840×2160。完整原图替代代理/区域切换，删除上一张/下一张。16K×8K RGBA32F 约 2 GiB RAM + 2 GiB VRAM；Phase 3.2 最大边长 65536，浮点数据最大 16 GiB；32K×16K 原图约 8 GiB RAM + 8 GiB VRAM。首次读取和上传仍需等待。
- Phase 3.3 缩略图固定 4 路并行，无并行数选项；一个暂停/继续按钮控制全部自动读取，可见优先；GPU 负责显示，不负责文件解压。
- 深色三栏界面、22 DIP 滚动条、素材子目录导航、最近预览最多 200 条（独立 JSON；在最近列表内重复预览不改顺序）、丢失/离线警示。
- Phase 3.2 增加全部缩略图/信息读取暂停按钮。缓存位置可配置并即时切换；专用标记目录 HDRShelf-cache-v1 管理 thumbnails 与 work/job-*，等待任务退出后后台清理，清理后保持暂停。索引与用户数据仍放 LocalAppData。
- Phase 3.3 手动“刷新所选”可在暂停状态执行，完成后仍暂停；目录树右键可取消管理。显示名称保留原始大小写，Windows 内部路径键仍不区分大小写，索引 schema 2 升级前备份。
- 收藏以独立 JSON 原子保存，SQLite 为索引，PNG 为可重建缩略图缓存。

- Phase 4 查重与清理在后台线程执行：大小筛选、完整 SHA-256、逐字节核验；显示物理身份/硬链接，清理前重新核验。哈希每轮重新计算，不复用数据库旧值。删除仅回收站；保留索引和收藏以便还原后恢复。

## 环境事实（2026-09-28）

Mac mini M1 / 16 GB / macOS 27 / Xcode 27。原目录为空。Homebrew 标准目录需要管理员授权，本会话没有免密 sudo，因此使用项目 `.tools` 下的 micromamba/conda-forge 环境进行 Mac 验证。Qt 6.11.2，OpenImageIO 3.1.17，CMake 4.4.3。Windows 仍采用官方 Qt 和固定 vcpkg 基线，Mac 依赖来源差异要在验证记录中保留。

## GitHub

账号 RollingL 已通过连接器及 GitHub CLI 设备流程验证。经用户指定创建私有仓库 https://github.com/RollingL/HDR_preview ，本地 origin 使用 HTTPS。Git 提交使用 GitHub noreply 邮箱，不改全局 Git 身份。不得在日志、文档或聊天中记录访问令牌。

## 协作要求

用户要求：环境配置后按 phase 执行，并维护 README.md、AGENTS.md、docs/PROJECT_PLAN.md、docs/PROJECT_STATUS.md、PROJECT_CONTEXT.md，连接其 GitHub。

用户后续已授权自动建立其他聊天或派生代理；当前优先使用派生代理处理独立子任务，避免共享文件冲突。

用户确认有 Windows 11 电脑，已按 `docs/WINDOWS_ACCEPTANCE.md` 完成 Phase 1 HDR/EXR 曝光、复制拖放源文件保留、回收站三项实机检查，结果均成功。用户随后确认 Phase 2 图库十项检查全成功，包括移动盘离线重连与收藏保留，详见 `docs/PHASE_2_ACCEPTANCE.md`。用户现已确认 Phase 3 全部验收成功；Phase 3.1 已交付测试包；用户提出大图限制、目录重加、暂停、缓存设置和最近排序五项修正，Phase 3.2 已交付；Phase 3.3 已交付。用户现要求开始下一阶段，进入 Phase 4；未明确反馈的新版本实机项仍标为待验收。

完整状态及具体测试证据只在 `docs/PROJECT_STATUS.md` 更新，避免多个文档结论冲突。
