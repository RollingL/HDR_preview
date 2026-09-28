# HDR Shelf · Phase 3 预览测试包

面向 Windows 11 x64。完整解压便携 ZIP 后双击 HDRShelf.exe，保留旁边的 DLL 和插件目录。

## 使用

1. 添加 HDR/EXR 素材目录，使用搜索、组合筛选、排序、缩略图大小和收藏管理图库。
2. 双击素材进入预览：滚轮缩放、拖动平移、适应窗口、100%、全屏、上一张/下一张。
3. 调整曝光数值或滑块，选择自动曝光、重置，以及 Reinhard/线性截断。曝光只影响当前预览显示。
4. 放大后自动读取可见区域细节；颜色处理说明显示在预览窗口。透明图像使用棋盘格背景。

Phase 1、2 已由用户完成实机检查；本包 Phase 3 验收步骤见 PHASE_3_ACCEPTANCE.md。重复查找与真实素材删除将在后续阶段提供。

## 数据与诊断

素材保留原路径。索引、收藏备份和缩略图放在当前用户 LocalAppData 的 HDRShelf 应用目录；应用离线运行，不上传素材。

反馈请提供 BUILD_INFO.txt、Windows 版本、显示缩放比例、操作步骤和错误提示。`HDRShelf.exe --self-test` 在临时目录生成并验证 HDR/EXR，返回 0 表示成功。

`HDRShelf.exe --risk-probe` 保留 Phase 1 风险测试窗口，文件操作按钮仅处理其生成的临时文本。内部测试包未签名；第三方说明与许可见 THIRD_PARTY.md 和 licenses。
