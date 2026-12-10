# HDR Shelf 开发约定

Windows 11 x64 上的 HDR/EXR 素材预览与管理工具。C++20、Qt 6 Widgets、OpenImageIO、SQLite。在 Apple Silicon Mac 上开发，Windows 包由 GitHub Actions 构建。

## 和用户协作

- 用户是编程初学者。用简单直白的中文沟通，少用术语，讲清楚“做了什么、为什么、对使用有什么影响”。
- 常规开发不用反复请示。会丢数据或不可撤销的操作（删用户文件、删 Release、强推）先问。
- 改动走分支和 PR，不直接推 `main`。

## 常用命令

```sh
./scripts/bootstrap-macos.sh   # 首次：按锁文件把依赖装到 .tools/（需联网）
./scripts/build-macos.sh       # 配置 + 构建 + 跑全部测试
./scripts/run-macos.sh         # 启动应用
```

跑单组测试：`QT_PLUGIN_PATH="$PWD/.tools/env/plugins" .tools/env/bin/ctest --test-dir build -R gallery --output-on-failure`

Windows 构建只在 CI 里跑，PR 会自动触发。详见 [开发指南](docs/DEVELOPMENT.md)。

## 动手前先读

- 改程序：[架构说明](docs/ARCHITECTURE.md)，里面有源码地图和不能破坏的设计决定。
- 改界面：[界面规范](docs/DESIGN.md)。
- 当前版本和未验收项：[项目状态](docs/STATUS.md)。

## 必须遵守的规则

这些规则保护用户的素材文件，任何改动都不能破坏。

1. **不写源文件**。预览、索引、缩略图都不能修改素材原文件。
2. **删除只走回收站**。失败时不能退化成永久删除。移除库目录不删原文件。
3. **主线程不做重活**。大文件解码、哈希、逐字节比较、递归扫描都放后台。
4. **解码在独立子进程里**，可终止，限制内存、并发和超时。过期的异步结果必须丢弃。
5. **查重必须核验内容**。硬链接不算可释放空间，删除前重新核验，每组至少留一份。
6. **离线不等于丢失**。被动发现目录离线时不清理记录，只有用户主动刷新或显式删除才清理索引和缩略图，收藏和最近历史保留。
7. **测试只用临时数据**。不在真实素材上测删除、重置或故障注入。
8. **不提交**真实素材、凭据、`.tools/`、`build*/`、用户数据库。

## 验证和记录

- 有风险的新行为要配回归测试。
- 区分三种状态，不能混着说：**已实现**、**自动化通过**（Mac CTest + Windows CI）、**实机验收**（用户在真实 Windows 11 上确认）。拖放、回收站、高 DPI、性能没有实机证据就不能说已验收。
- 发新版本时更新 [更新日志](docs/CHANGELOG.md) 和 [项目状态](docs/STATUS.md)，用户能看到的变化同步到 [使用说明](docs/USER_GUIDE.md)。架构决定有变就改 [架构说明](docs/ARCHITECTURE.md)。
- 提交信息写清行为和实际跑过的验证，不写没跑过的测试。
