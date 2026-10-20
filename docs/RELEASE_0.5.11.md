# 0.5.11 发布验证 — 2026-10-20

## 修复与范围

用户报告 `E:\Assets\HDR\Dutch Skies 360\DS360_3DWorld_06\DL360_3DWorld_06_Ref.hdr` 右键打开所在文件夹无法正确定位。旧实现将 `/select,完整路径` 作为普通 argv 交给 QProcess；含空格时整体引号与 Explorer 特殊参数解析存在冲突。此根因来自源码分析，未在用户的 E 盘实机复现。

Windows 现用 `SHParseDisplayName` 解析绝对文件路径，再调用 `SHOpenFolderAndSelectItems` 打开父目录并选中文件，不再拼接 Explorer 参数。存在性检查和 Shell 调用均移至后台线程；失败仍提示用户。源素材不写入，不改变数据库或缓存格式。

参考：[Qt 参数处理](https://doc.qt.io/qt-6/qprocess.html)、[Windows 文件选择接口](https://learn.microsoft.com/en-us/windows/win32/api/shlobj_core/nf-shlobj_core-shopenfolderandselectitems)、[后台解析建议](https://learn.microsoft.com/en-us/windows/win32/api/shlobj_core/nf-shlobj_core-shparsedisplayname)。

本版同时收录此前修复分支的审计修复、收藏切换最近页修复和实测性能优化，详情见 CHANGELOG、AUDIT_FIXES_2026-10-09 与 PERFORMANCE_2026-10-09。无新依赖。继续提供 Windows x64 便携 ZIP，完整解压后运行 HDRShelf.exe。

## 验证

- Mac Release 构建与 CTest：22/22 组通过（64.09 秒）；文件操作 16/16。Mac 下跳过 7 个 Windows junction 场景与 4 个 offscreen GPU 场景。
- Windows CI：待执行编译、原生路径回归及便携包隔离启动/解码。

## 验收边界

Windows 回归使用真实路径解析并拦截最终打开文件夹接口，检查路径和参数；CI 不等于 Windows 11 真实 Explorer 窗口验收。用户 E 盘、网络盘、DPI、拖放、回收站与 Windows 性能未新增实机验证。0.5.10 的用户验收不延伸到本版；原 Release 保留。
