# 项目状态

更新时间：2026-09-28

## 当前阶段

**Phase 1 — 进行中。环境已经安装，工程与风险测试正在实现，Mac 构建与测试通过，Windows CI 编译验证中。**

| Phase | 状态 | 验收证据 |
|---|---|---|
| 1 环境与风险原型 | 进行中 | 隔离依赖安装完成；Mac 构建、2 项 CTest 通过；Windows Qt/vcpkg 准备通过，构建测试进行中 |
| 2 索引与图库 | 未验收 | 已写入索引/扫描基础代码，未编译验证 |
| 3 预览 | 未验收 | 已写入分块解码/调度基础代码，未编译验证 |
| 4 管理与查重 | 待开始 | — |
| 5 恢复与性能 | 待开始 | — |
| 6 Windows 发行 | 待开始 | — |

## 已完成

- 检查 Mac 硬件、Xcode/SDK 和空项目目录。
- 安装项目隔离工具链；不需要 sudo，不修改系统 Python。
- 创建五份项目文档和 .gitignore。
- GitHub 连接器及 CLI 登录成功；已创建私有仓库 https://github.com/RollingL/HDR_preview 。

## 当前验证

- Mac Release 编译通过；CTest 2/2 通过（核心测试含 15 个功能用例/数据行，另有 init/cleanup）。
- 已验证：HDR、half/float EXR、扫描线/分块、非零窗口/区域、损坏文件隔离、16K 图、索引持久化/变更失效、目录重叠与排除。
- Cocoa 原生窗口 `scripts/run-macos.sh --smoke-test` 退出码 0。
- 16K 合成均匀 EXR 单项回归约 2.81 秒，`time -l` 报告最大 RSS 116,817,920 字节；这是该样本测试进程树的观测值，不代表真实复杂素材/全部应用内存验收。
- 首次 Windows CI 在 Qt 下载步骤失败：aqt 3.3.0 不适配 Qt 6.11 按编译器拆分的新仓库目录。已改为校验 SHA-1 后安装 Qt 官方包；第二轮修复 PowerShell 校验文本读取；第三轮确认 Qt 6.11 压缩包直接以 bin/lib 为根目录，已修正安装前缀，重新验证。
- Mac conda HEIF 包引用错误的 Homebrew 绝对路径，已通过可复现的本地环境修复脚本改为隔离环境中的同名库。
- 修复测试发现的 SQLite 初始化游标未释放和 macOS 排除路径规范化问题。

## 下一步

1. 完成最小可构建原型及核心样本测试。
2. 编译、修复、记录 Mac 测试结果与真实窗口启动。
3. 推送已创建的私有 GitHub 仓库，运行 Windows CI。
4. 提交 Phase 1，运行 Windows CI，记录仍需实机验证的项目。
5. 依据 Phase 1 检查结果推进后续阶段。

## 已知限制/外部依赖

- 本机无 Windows x64 环境；Windows 原生拖放/回收站/高 DPI 无法在 Mac 直接验收。
- macOS 27 超出 Qt 当前支持表明确列举版本，需要运行验证。
- Mac 验证依赖来自 conda-forge，Windows 发行依赖来自官方 Qt/vcpkg，两端来源差异需测试。
- 本机 Git 已完成认证和推送；远程为私有仓库，尚未发布 Release。
