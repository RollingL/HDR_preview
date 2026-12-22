# HDR Shelf 开发约定

Windows 11 x64 上的 HDR/EXR 素材预览与管理工具。正在从 0.5.x 完全重写为 2.0：C++20、Qt 6 Quick、OpenImageIO、SQLite。在 Apple Silicon Mac 上开发，Windows 包由 GitHub Actions 构建。

## 和用户协作

- 用户是编程初学者。用简单直白的中文沟通，少用术语，讲清楚“做了什么、为什么、对使用有什么影响”。
- 用户把这个软件交给 Claude 全权负责，设计和方案可以自己定。会丢数据或不可撤销的操作（删用户文件、删 Release、强推）仍然先问。
- 改动走分支和 PR，不直接推 `main`。每个阶段结束给用户一份直白的汇报。

## 常用命令

```sh
./scripts/bootstrap-macos.sh   # 首次：按锁文件把依赖装到 .tools/（需联网）
./scripts/build-macos.sh       # 配置 + 构建 + 跑全部测试
./scripts/run-macos.sh         # 启动应用，可带一个图片路径
```

跑单组测试：`QT_PLUGIN_PATH="$PWD/.tools/env/plugins" .tools/env/bin/ctest --test-dir build -R decode --output-on-failure`

Windows 构建只在 CI 里跑，PR 会自动触发。详见 [开发指南](docs/DEVELOPMENT.md)。

## 动手前先读

- [架构说明](docs/ARCHITECTURE.md)：分层、加载管线、不可破坏的规则、还没从旧版搬过来的行为。
- [项目状态](docs/STATUS.md)：先看开头的阶段表，那是当前进度；后面是按日期的改动和验证记录，要查某次改动时再读。
- [界面规范](docs/DESIGN.md)：2.0 的配色、布局和交互约定，改界面前先读。
- `legacy/`：旧版源码和测试，只作移植参考，不构建、不修改，功能搬完后删除。

## 代码约定

- 每个文件只做一件事，尽量不超过三四百行；每行一条语句，正常缩进和空行。
- 注释写“为什么”和约束，不复述代码。界面上的文字用中文，代码和注释用英文。
- 分层依赖只能从下往上，见架构说明。界面线程不做解码、哈希、扫描这类重活。
- 有风险的行为要配测试。新增的显卡或系统交互要能通过命令行自检（参考 `--render-test`）。

## 验证和记录

- 区分三种状态，不能混着说：**已实现**、**自动化通过**（Mac 或 Linux 上的全部 CTest + Windows CI，两样都要过）、**实机验收**（用户在真实 Windows 11 上确认）。
- 性能只写实际测到的数值，并写明机器和素材。
- 阶段结束更新 [项目状态](docs/STATUS.md)；设计有变就改 [架构说明](docs/ARCHITECTURE.md)。
- 测试只用临时数据，不在真实素材上测删除、重置或故障注入。
- 不提交真实素材、凭据、`.tools/`、`build*/`、用户数据库。
