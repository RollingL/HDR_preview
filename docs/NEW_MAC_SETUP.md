# 新 Mac 环境初始化

本项目以 GitHub 为交接来源，不需要旧 Mac 的 `.tools`、`build*`、用户数据库或本地路径。当前发布版本 **0.5.11 尚待用户实机验收**，0.5.10 原验收包保留；环境恢复后按 [HANDOFF](HANDOFF.md) 等待用户新需求。

## 1. 确认平台与工具

现有脚本与依赖锁只支持 **Apple Silicon Mac 的原生 arm64 终端**。Intel Mac / Rosetta x86_64 环境没有已验证的初始化路径，不要直接改掉架构检查后继续构建。2026-10-09 已在 Mac mini M6 / macOS 27.0.1 完成[新机验证](NEW_MAC_VALIDATION_2026-10-09.md)；其他新机器的系统、编译器和 GPU 仍需独立验证，没有承诺最低 macOS 版本。

```sh
uname -sm
xcode-select -p
xcrun --find clang++
git --version
```

第一条应输出 `Darwin arm64`。如果未安装 Xcode Command Line Tools，执行下面命令，在系统界面完成安装后再运行上面的检查：

```sh
xcode-select --install
```

完整 Xcode 并非仓库脚本的必需条件；需要可用的 Apple Clang、SDK、`otool`、`install_name_tool` 和 `codesign`。初始化依赖需要联网；软件正常运行离线。

## 2. 登录 GitHub 并克隆

仓库 [RollingL/HDR_preview](https://github.com/RollingL/HDR_preview) 是私有仓库。使用新 Mac 自己的有权限账号与 SSH / HTTPS 认证；不要复制旧 Mac 的令牌、SSH 私钥、钥匙串或 agent 会话。

以下示例假设本机 SSH 认证已配置；也可以用 GitHub 页面提供的 HTTPS 克隆地址及本机凭据管理器。不要把令牌写进 URL、脚本或文档。

```sh
mkdir -p ~/Projects
cd ~/Projects
git clone git@github.com:RollingL/HDR_preview.git
cd HDR_preview
git status --short
git log -5 --oneline
```

从 `main` 的最新源码和交接文档建立上下文。`v0.5.11` 指向当前发布源码，`v0.5.10` 指向最后用户验收包的源码；后续文档提交不会改变原包，无需切回 tag 才能开发。

## 3. 初始化隔离依赖

在仓库根目录执行：

```sh
./scripts/bootstrap-macos.sh
```

脚本先检查 Command Line Tools，下载 arm64 micromamba，根据 [environment-osx-arm64.lock](environment-osx-arm64.lock) 恢复 `.tools/env`，并执行 [repair-macos-environment.sh](../scripts/repair-macos-environment.sh)。依赖锁采用 `@EXPLICIT` 格式，固定 131 个包 URL 与 MD5；锁文件缺失会停止，不会自动求解另一套版本。主要版本为 Qt 6.11.2、OpenImageIO 3.1.17.0。修复脚本处理已锁定 libheif 包中的 Homebrew 绝对链接，改用同一隔离环境里的库，并进行本地签名；不需要为此另装 Homebrew 图像库。

`.tools/` 和 `build*` 均不入 Git。不要从旧机器拷贝这些目录，不要复用旧 CMakeCache 中的绝对路径。不要随意更新依赖锁：包下载失败时记录具体 URL / 错误，先排查网络和源文件，不以静默升级依赖代替恢复。

## 4. 构建与回归

```sh
./scripts/build-macos.sh
```

该脚本设置依赖路径，完成 Release 配置、四路构建、CTest。0.5.11 的 Mac 验证为 22 组测试，见 [发布记录](RELEASE_0.5.11.md)。新机器实际结果应单独记录，包括失败与跳过项；历史 22/22 不等于该机器验证完成。

按需重跑图库/文件操作专项：

```sh
QT_PLUGIN_PATH="$PWD/.tools/env/plugins" .tools/env/bin/ctest --test-dir build -R 'gallery|file_operations' --output-on-failure
```

运行真实界面：

```sh
./scripts/run-macos.sh
```

测试构建支持使用临时数据的真实界面截图夹具：

```sh
HDRSHELF_VISUAL_CAPTURE_DIR="$PWD/build/visual-review" ./scripts/run-macos.sh --smoke-test
```

在正常桌面会话中运行，检查实际窗口与输出图片。CTest 的 offscreen 环境不能替代原生 GPU、系统拖放、回收站或高 DPI 验收。删除、离线与权限场景只用临时素材；不要导入真实素材做破坏性测试。

## 5. 获取 Windows 包

[0.5.11 Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.11) 保存当前发布便携包、校验文件与验证记录，尚待用户实机验收。[0.5.10 Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.10) 保留最后用户验收的原包。通过有权限账号下载，不依赖 Actions 临时产物保留期。

初始化后也可用隔离环境自带的 GitHub CLI。若未登录，执行第一条并按提示在新机器授权：

```sh
.tools/env/bin/gh auth login
.tools/env/bin/gh release download v0.5.11 --repo RollingL/HDR_preview --dir build-download-0511
(cd build-download-0511 && shasum -a 256 -c SHA256SUMS.txt)
```

当前发布 ZIP 应为 `HDRShelf-0.5.11-windows-x64.zip`，SHA-256：

```text
d8e70c8df7d00bf8bbc9992f84450f562d7d5b008c535edb6914a203a1fe10e2
```

这是 Windows x64 包，不能当作 Mac 应用运行；新 Mac 开发环境使用上面的源码构建。不要重打包覆盖已发布 ZIP。

## 6. Windows 验证入口

Mac 通过不代表 Windows 通过。Windows 构建依据 [.github/workflows/windows.yml](../.github/workflows/windows.yml)：MSVC 2022、官方 Qt 6.11.2、固定 vcpkg 基线。执行入口为 [build-windows.ps1](../scripts/build-windows.ps1) 和 [package-windows.ps1](../scripts/package-windows.ps1)。

获得新需求并完成代码修改后，按影响范围执行 Windows CI、便携启动/解码及实机验收；记录对应提交。源码变更的 `main` 推送会触发当前 workflow，也支持手动运行：

```sh
.tools/env/bin/gh workflow run windows.yml --repo RollingL/HDR_preview --ref main
```

仅接手阅读无需触发新构建或重新生成验收包。

## 验证边界

2026-10-08 曾在旧 Mac 全新克隆 `31e3b80`、独立恢复 131 个锁定包并通过 22/22 回归（95.48 秒），记录保存在 v0.5.10 Release 的 mac-rebuild-validation.zip；它只证明当时的迁移恢复流程。2026-10-09 已在新 Mac mini M6 全新克隆 `0078fec`，通过构建、22/22 回归（55.07 秒）与原生 Cocoa 专项，详见 [独立记录](NEW_MAC_VALIDATION_2026-10-09.md)。

这些历史结果不能代替其他新机器或新版本的验证。每次首次恢复都将机器架构、系统/编译器版本、构建和测试结果记入 [PROJECT_STATUS.md](PROJECT_STATUS.md)，然后按 [HANDOFF.md](HANDOFF.md) 等待或处理用户的新需求。文档整理不代表重新运行上述检查。
