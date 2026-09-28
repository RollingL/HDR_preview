# HDR Shelf · Phase 1 Windows 原型

这是用于验证开发环境和跨平台风险的原型，正式图库、搜索筛选、收藏操作界面和重复清理尚未提供。

目标系统：Windows 11 x64。解压整个 ZIP 到可写的普通用户目录，双击 `HDRShelf.exe`；请保留相邻 DLL、plugins 和 licenses 目录。

## 图像预览

点击“打开 HDR / EXR 样本”，选择普通 HDR 或单 part、非 Deep 的 RGB/RGBA/单通道 EXR。界面显示尺寸和颜色处理说明，底部滑块调整 −10 至 +10 EV 曝光。显示处理不修改原始图像。损坏或暂不支持的文件会显示错误，可继续打开其他文件。

## 文件操作验证

1. 点击“生成测试文件”。
2. 将“拖动测试文件到资源管理器（复制）”按钮拖到资源管理器中的一个空文件夹。
3. 检查目标有 `hdrshelf-file-operation-probe.txt` 副本，并确认界面显示的临时源路径仍有文件。
4. 点击“测试移入回收站”，检查系统回收站中是否出现该测试文本。

测试区只操作应用生成的临时文本，不会删除打开的 HDR/EXR。无法进回收站时应提示失败；关闭程序会清理仍在临时目录中的测试文本，拖出的副本请自行清理。

## 反馈

请记录 Windows 版本、`BUILD_INFO.txt` 中的提交号、启动结果、HDR/EXR 预览结果、拖拽复制和回收站结果。遇到问题保留提示内容或截图。详细检查项见同目录 `WINDOWS_ACCEPTANCE.md`。

私有源码与构建记录：https://github.com/RollingL/HDR_preview

## 自检与数据

从终端运行 `HDRShelf.exe --self-test` 会在临时目录生成 HDR/EXR 并通过子进程核验，退出码 0 表示通过。`--smoke-test` 短暂显示窗口后退出，使用临时数据目录。

正常启动的索引/收藏数据放在 Windows 用户的 LocalAppData 下 HDRShelf 应用目录，预览原型运行时不联网。此包未签名，也未完成 Windows 11 实机和正式发行验收；如果系统阻止启动，请将提示反馈给开发者，不需要关闭系统安全防护。

第三方材料见 `THIRD_PARTY.md` 和 `licenses/`；应用本地 MSVC 运行库无需另运行安装器。
