# 开发指南

日常开发在 Apple Silicon Mac 上进行，Windows 包由 GitHub Actions 构建。Mac 上测试通过不代表 Windows 通过，两边都要看。

## Mac 环境

只支持 Apple Silicon（`uname -sm` 输出 `Darwin arm64`），需要 Xcode Command Line Tools（没装就运行 `xcode-select --install`）。

```sh
git clone https://github.com/RollingL/HDR_preview.git
cd HDR_preview
./scripts/bootstrap-macos.sh
```

`bootstrap-macos.sh` 会下载 micromamba，并按 [依赖锁文件](../scripts/environment-osx-arm64.lock) 把 Qt 6.11.2、OpenImageIO 3.1 等 131 个固定版本的包装进仓库下的 `.tools/`（约 1.6 GB，需要联网）。它不会改动系统，也不需要 Homebrew。

`.tools/` 和 `build*/` 不进 Git，也不要从别的机器拷贝过来，换机器就重新运行脚本。不要随手升级锁文件里的版本。

## 构建、测试、运行

```sh
./scripts/build-macos.sh    # Release 配置 + 构建 + 全部 CTest
./scripts/run-macos.sh      # 启动应用
```

只跑某几组测试：

```sh
QT_PLUGIN_PATH="$PWD/.tools/env/plugins" .tools/env/bin/ctest --test-dir build -R 'decode|gpu_image' --output-on-failure
```

常用的自检和测量（都要在正常桌面会话里运行）：

```sh
./scripts/run-macos.sh --render-test                      # 屏幕渲染结果与 CPU 参照对比
QT_QPA_PLATFORM=offscreen ./scripts/run-macos.sh --interface-test   # 用鼠标键盘事件操作窗口，检查布局、手势和焦点
./scripts/run-macos.sh --load-test 某张图.exr              # 打印各加载阶段耗时
./scripts/run-macos.sh 某张图.exr --screenshot 窗口.png     # 保存界面截图后退出
```

## Windows 构建

[CI 工作流](../.github/workflows/windows.yml) 在 Windows Server 2022 上用 MSVC 2022、官方 Qt 6.11.2 和固定基线的 vcpkg 构建。每个 PR 和推到 `main` 的非文档改动都会触发，也可以手动运行：

```sh
gh workflow run windows.yml --ref <分支名>
```

流程是：[安装 Qt](../scripts/install-qt-windows.ps1) → [构建并跑 CTest](../scripts/build-windows.ps1) → [打包](../scripts/package-windows.ps1)。打包脚本会用隔离的 PATH 启动便携包做一次启动和解码自检，然后生成 `HDRShelf-<版本>-windows-x64.zip`，作为 Actions 产物上传。

第一次构建或改了 `vcpkg.json` 后要重新编译 OpenImageIO 等依赖，会比较慢，之后有缓存。

## 发布新版本

1. 改 [CMakeLists.txt](../CMakeLists.txt) 里的 `project(HDRShelf VERSION x.y.z)`。
2. 更新 [更新日志](CHANGELOG.md)；用户看得到的变化同步到 [使用说明](USER_GUIDE.md)。
3. PR 合并到 `main`，等 Windows CI 通过，下载产物里的 ZIP。
4. 核对 ZIP 里 `BUILD_INFO.txt` 的版本和提交，计算 SHA-256。
5. 在 `main` 的对应提交上打标签 `vx.y.z`，创建 GitHub Release 并上传 ZIP 和校验文件。
6. 更新 [项目状态](STATUS.md) 和 [README](../README.md) 里的下载链接。
7. 请用户在真实 Windows 11 上按 [测试清单](TESTING.md) 验收，结果记到项目状态里。

## 目录结构

```
src/        程序源码（core、decode、app、qml、shaders）
tests/      自动化测试
legacy/     0.5.x 旧版源码和测试，只作移植参考，不构建
assets/     arc/ 是应用图标和色盘图，icons/ 是旧版用的 Lucide 图标（ISC 许可）
scripts/    构建、打包脚本和 Mac 依赖锁
docs/       文档
.github/    Windows CI
```
