# 项目状态

更新时间：2026-09-28

## 当前阶段

**Phase 1 — 自动化验证通过，等待 Windows 11 实机验收。Mac 与 Windows 构建、测试通过，Windows 便携原型已生成。**

| Phase | 状态 | 验收证据 |
|---|---|---|
| 1 环境与风险原型 | 进行中 | 隔离依赖安装完成；Mac 构建、3 项 CTest 通过；Windows 构建、CTest、隔离环境打包自检通过；拖放/回收站实机待验收 |
| 2 索引与图库 | 未验收 | 索引/扫描基础服务已通过 Mac 测试；图库界面尚未实现 |
| 3 预览 | 未验收 | 风险原型可解码并调曝光；完整预览交互尚未实现 |
| 4 管理与查重 | 待开始 | — |
| 5 恢复与性能 | 未验收 | 进程隔离与收藏保护已有回归；完整性能/恢复流程尚未验收 |
| 6 Windows 发行 | 待开始 | — |

## 已完成

- 检查 Mac 硬件、Xcode/SDK 和空项目目录。
- 安装项目隔离工具链；不需要 sudo，不修改系统 Python。
- 创建五份项目文档和 .gitignore。
- GitHub 连接器及 CLI 登录成功；已创建私有仓库 https://github.com/RollingL/HDR_preview 。

## 当前验证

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

## 下一步

1. 用户在 Windows 11 上按 `WINDOWS_ACCEPTANCE.md` 测试启动、HDR/EXR、临时文本复制拖放和回收站，反馈系统版本及结果。
2. 修复实机检查发现的问题，记录 Phase 1 验收结论。
3. Phase 1 检查通过后，进入 Phase 2 图库界面及索引交互。

## 已知限制/外部依赖

- 本机无 Windows x64 环境；用户确认可在另一台 Windows 11 电脑下载原型手验，拖放/回收站/高 DPI 仍待记录。
- macOS 27 超出 Qt 当前支持表明确列举版本，需要运行验证。
- Mac 验证依赖来自 conda-forge，Windows 发行依赖来自官方 Qt/vcpkg，两端来源差异需测试。
- 本机 Git 已完成认证和推送；远程为私有仓库，尚未发布 Release。
