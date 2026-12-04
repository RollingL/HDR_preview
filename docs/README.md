# 文档索引

## 使用 HDR Shelf

- Windows 下载入口和启动步骤见 [项目主页](../README.md#使用与下载)。
- 图库、设置和公用素材操作见 [使用说明](USER_GUIDE.md)。
- 数据目录和备份恢复见 [恢复说明](RECOVERY.md)。
- 版本改动和第三方许可见 [更新日志](CHANGELOG.md) 与 [许可说明](THIRD_PARTY.md)。

## 接手与验证

- 首次接手、首轮提示和源码地图见 [交接文档](HANDOFF.md)。Claude Code 通过 [CLAUDE.md](../CLAUDE.md) 导入 [开发约定](../AGENTS.md)。
- Apple Silicon Mac 依赖与运行命令见 [环境初始化](NEW_MAC_SETUP.md)；脚本以 [依赖锁](environment-osx-arm64.lock) 为准。
- 当前便携包、构建提交、SHA-256 和实机验收见 [当前项目状态](PROJECT_STATUS.md)。选择回归用例时参考 [回归清单](REGRESSION_CHECKLIST.md)。
- 修改程序时查看 [产品约束](../PRODUCT.md)、[项目上下文](../PROJECT_CONTEXT.md) 和 [界面规范](../DESIGN.md)。

## 历史记录

| 记录 | 内容 |
|---|---|
| [0.5.11 发布验证](RELEASE_0.5.11.md) | 发布源码、Mac 与 Windows 自动化、包校验和实机验收范围 |
| [审计修复记录](archive/AUDIT_FIXES_2026-10-09.md) | 2026-10-09 的审计修复和针对性验证 |
| [性能测量记录](archive/PERFORMANCE_2026-10-09.md) | 本机 SSD 合成素材测量、原始结果和复现方法 |
| [Mac 环境验证记录](archive/NEW_MAC_VALIDATION_2026-10-09.md) | 2026-10-09 的依赖恢复、自动化和原生 Cocoa 验证 |

更早的阶段报告和界面参考可查阅 [Git 历史 cc33325](https://github.com/RollingL/HDR_preview/tree/cc33325/docs)。
