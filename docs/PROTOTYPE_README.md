# HDR Shelf · Phase 2 图库测试包

面向 Windows 11 x64。完整解压便携 ZIP 后，双击 HDRShelf.exe。请保留旁边的 DLL、platforms、sqldrivers 等文件夹。

## 本阶段使用

1. 添加含 HDR/EXR 的文件夹，等待扫描结果逐步出现。
2. 搜索文件名/路径，使用格式、目录、分辨率、收藏、状态筛选和排序。
3. 调整缩略图尺寸，选择素材查看详情；支持多选收藏。
4. 双击素材打开简易曝光预览。完整缩放/平移等交互在 Phase 3 开发。
5. 目录变化后刷新；可以取消扫描、排除子目录、移除扫描目录。移除目录不删除磁盘文件。

详见 PHASE_2_ACCEPTANCE.md。Phase 2 测试包尚需 Windows 11 用户交互验收；重复查找和真实素材删除不在此包交付范围。

## 数据

素材保留在原路径。索引、收藏备份和缩略图放在当前用户 LocalAppData 下的 HDRShelf 应用目录；曝光不修改源图。应用离线运行，不上传素材。

## 诊断

反馈时提供 BUILD_INFO.txt、Windows 版本、操作步骤及错误提示。命令行运行 `HDRShelf.exe --self-test` 会在临时目录生成并验证 HDR/EXR，不访问用户素材；返回 0 为成功。

Phase 1 的独立风险测试窗口仍可通过 `HDRShelf.exe --risk-probe` 打开，其中拖放和回收站按钮只处理程序生成的临时文本。

此内部测试包未签名。第三方许可和依赖说明见 licenses 与 THIRD_PARTY.md。
