# 0.5.11 发布验证 — 2026-10-20

## 修复与范围

用户报告 `E:\Assets\HDR\Dutch Skies 360\DS360_3DWorld_06\DL360_3DWorld_06_Ref.hdr` 右键打开所在文件夹无法正确定位。旧实现将 `/select,完整路径` 作为普通 argv 交给 QProcess；含空格时整体引号与 Explorer 特殊参数解析存在冲突。此根因来自源码分析，未在用户的 E 盘实机复现。

Windows 现用 `SHParseDisplayName` 解析绝对文件路径，再调用 `SHOpenFolderAndSelectItems` 打开父目录并选中文件，不再拼接 Explorer 参数。存在性检查和 Shell 调用均移至后台线程；失败仍提示用户。源素材不写入，不改变数据库或缓存格式。

参考：[Qt 参数处理](https://doc.qt.io/qt-6/qprocess.html)、[Windows 文件选择接口](https://learn.microsoft.com/en-us/windows/win32/api/shlobj_core/nf-shlobj_core-shopenfolderandselectitems)、[后台解析建议](https://learn.microsoft.com/en-us/windows/win32/api/shlobj_core/nf-shlobj_core-shparsedisplayname)。

本版同时收录审计修复、收藏切换最近页修复和实测性能优化。继续提供 Windows x64 便携 ZIP，完整解压后运行 `HDRShelf.exe`。[版本改动](CHANGELOG.md) · [审计记录](archive/AUDIT_FIXES_2026-10-09.md) · [性能记录](archive/PERFORMANCE_2026-10-09.md)

## 验证

- Mac Release 构建与 CTest：22/22 组通过（64.09 秒）；文件操作 16/16。Mac 下跳过 7 个 Windows junction 场景与 4 个 offscreen GPU 场景。
- [Windows CI 39363374667](https://github.com/RollingL/HDR_preview/actions/runs/39363374667)：CTest 24/24 组通过（95.30 秒）；新增 reveal_file 8/8、无跳过，图库 48/48。Windows Server 2022、MSVC 2022、Qt 6.11.2。
- Windows 既有跳过：3 个权限用例、4 个 Unix 链接/权限用例、4 个 offscreen GPU 用例；新增路径用例全部执行。原生 worker 内存预算组通过。
- 便携包隔离 PATH 的启动和解码检查通过；下载后 ZIP CRC、97 条文件、README 版本及 BUILD_INFO 源码提交核对通过。
- 首轮 [CI 39360357932](https://github.com/RollingL/HDR_preview/actions/runs/39360357932) 因新增测试使用 `findChild<QFutureWatcher<bool>*>` 编译失败；已改为带 Q_OBJECT 的 `QFutureWatcherBase`，第二轮通过。首轮依赖缓存为空，重建 OpenImageIO 等依赖导致较长等待。

## 发布产物

- [v0.5.11 Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.11)。
- 程序源码与标签：`52cfab10769c136c8979104201af65b7c28f6048`；之后的发布记录更新仅修改文档。
- 文件：`HDRShelf-0.5.11-windows-x64.zip`，32,506,098 字节。
- SHA-256：`d8e70c8df7d00bf8bbc9992f84450f562d7d5b008c535edb6914a203a1fe10e2`。
- 同时提供 `SHA256SUMS.txt` 与 `HDRShelf-0.5.11-validation.zip`，保留 Mac/Windows 日志和验证记录。

## 验收边界

Windows 回归使用真实路径解析并拦截最终打开文件夹接口，检查路径和参数；CI 不等于 Windows 11 真实 Explorer 窗口验收。用户 E 盘、网络盘、DPI、拖放、回收站与 Windows 性能未新增实机验证。0.5.10 的用户验收不延伸到本版；原 Release 保留。
