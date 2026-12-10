# 新 Mac 环境初始化

用 GitHub `main` 和仓库中的依赖锁重建开发环境。当前便携包及验收证据见 [当前项目状态](PROJECT_STATUS.md)，接手步骤见 [交接文档](HANDOFF.md)。

## 1. 确认平台与工具

现有脚本与依赖锁只支持 **Apple Silicon Mac 的原生 arm64 终端**。在新机器上单独核对系统、编译器和 GPU。历史结果见 [Mac 环境验证记录](archive/NEW_MAC_VALIDATION_2026-10-09.md)。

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

## 2. 克隆仓库

从 GitHub 克隆仓库。推送时使用新 Mac 的 GitHub 认证。账号令牌、SSH 私钥和钥匙串留在各自环境中。[RollingL/HDR_preview](https://github.com/RollingL/HDR_preview)

```sh
mkdir -p ~/Projects
cd ~/Projects
git clone --branch main https://github.com/RollingL/HDR_preview.git
cd HDR_preview
git status --short
git log -5 --oneline
```

在 `main` 上开发。需要定位旧版时通过 [历史发行记录](PROJECT_STATUS.md#历史发行) 查对应标签和程序包。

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

该脚本设置依赖路径，完成 Release 配置、四路构建和 CTest。记录新机器实际结果，包括失败和跳过项。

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

从 GitHub Release 获取 Windows x64 便携包。构建提交及 SHA-256 见 [当前项目状态](PROJECT_STATUS.md#windows-便携包-0514)。旧版的标签及原包见 [历史发行记录](PROJECT_STATUS.md#历史发行)。[v0.5.14 Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.14)

```sh
mkdir -p build-download-0514
(
  cd build-download-0514 &&
  curl -fLO 'https://github.com/RollingL/HDR_preview/releases/download/v0.5.14/HDRShelf-0.5.14-windows-x64.zip' &&
  curl -fLO 'https://github.com/RollingL/HDR_preview/releases/download/v0.5.14/HDRShelf-0.5.14-windows-x64.zip.sha256' &&
  shasum -a 256 -c HDRShelf-0.5.14-windows-x64.zip.sha256
)
```

包以文件校验输出 `OK` 为准。Windows 使用下载的便携 ZIP，Mac 使用本页的源码构建。

## 6. Windows 验证入口

Mac 通过不代表 Windows 通过。Windows 构建依据 [.github/workflows/windows.yml](../.github/workflows/windows.yml)：MSVC 2022、官方 Qt 6.11.2、固定 vcpkg 基线。执行入口为 [build-windows.ps1](../scripts/build-windows.ps1) 和 [package-windows.ps1](../scripts/package-windows.ps1)。

改动程序后，在对应提交的 Windows CI 中核对构建、CTest 和便携包启动、解码及扫描自检。实机项目按 [回归清单](REGRESSION_CHECKLIST.md) 选用。源码变更推送到 `main` 会触发 Windows 工作流，也可用以下命令手动运行。

```sh
.tools/env/bin/gh workflow run windows.yml --repo RollingL/HDR_preview --ref main
```

仅接手阅读无需触发新构建或重新生成验收包。

## 验证边界

2026-10-08 在旧 Mac 全新克隆 `31e3b80`，恢复 131 个锁定包并通过 22/22 回归（95.48 秒）。记录在 v0.5.10 Release 的 `mac-rebuild-validation.zip` 内。2026-10-09 在新 Mac mini M6 全新克隆 `0078fec`，通过构建、22/22 回归（55.07 秒）与原生 Cocoa 专项。[独立记录](archive/NEW_MAC_VALIDATION_2026-10-09.md)

这些历史结果不能代替其他新机器或新版本的验证。每次首次恢复都将机器架构、系统/编译器版本、构建和测试结果记入 [PROJECT_STATUS.md](PROJECT_STATUS.md)，然后按 [HANDOFF.md](HANDOFF.md) 等待或处理用户的新需求。文档整理不代表重新运行上述检查。
