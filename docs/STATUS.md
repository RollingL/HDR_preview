# 项目状态

更新于 2026-12-10

## 当前版本 0.5.14

- **已实现**：扫描可取消和超时退出；解码时核对源文件版本；公用素材复用带元数据的缩略图缓存；预览复用窗口并分批上传 GPU。详见 [更新日志](CHANGELOG.md)。
- **自动化通过**：Windows CI 25/25 组测试通过，便携包通过启动、解码和扫描自检（[CI 记录](https://github.com/RollingL/HDR_preview/actions/runs/47769329285)）。Mac 23/23 组通过。
- **已发布**：[v0.5.14](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.14)，构建提交 `a9b81fd`，SHA-256 `fd201baee50a4c82ce639525c799c0d69f75ff51ecb54f589226b8734d4757e4`。
- **实机验收：待做**。

## 待用户在 Windows 11 上验收

最近一次用户实机确认通过的版本是 **0.5.10**（2026-10-08）。0.5.11 到 0.5.14 的改动都还没有实机确认，需要验收的内容见 [测试清单](TESTING.md#0514-待验收项)：

1. 真实共享目录（UNC 或映射盘）上的浏览、复制、同名保留、只读失败提示、扫描中断开。
2. 预览反复开关后的内存和显存是否稳定，F11 和二维/360° 切换是否正常。
3. 右键“打开所在文件夹”在含空格路径下是否能选中文件（0.5.11 的修复）。
4. 装有卡巴斯基的环境下启动和预览是否还会告警。

## 版本记录

| 版本 | 日期 | 实机验收 | 下载 |
|---|---|---|---|
| 0.5.14 | 2026-12-07 | 待做 | [Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.14) |
| 0.5.13 | 2026-12-04 | 待做 | 仅 Actions 临时产物，未建 Release |
| 0.5.11 | 2026-10-20 | 待做 | [Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.11) |
| 0.5.10 | 2026-10-08 | 通过 | [Release](https://github.com/RollingL/HDR_preview/releases/tag/v0.5.10) |

更早的验证记录、性能测量原始数据和阶段报告已从仓库移除，需要时可在 Git 历史提交 [`f92fd5d`](https://github.com/RollingL/HDR_preview/tree/f92fd5d/docs) 中查看。
