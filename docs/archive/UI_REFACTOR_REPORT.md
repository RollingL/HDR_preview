> 历史记录：保留当时的实现、指令和验收状态，不代表当前任务。当前状态见 [PROJECT_STATUS](../PROJECT_STATUS.md)，接手见 [HANDOFF](../HANDOFF.md)。

# 0.5.2 界面重构交付说明

## 结构与文件

- `src/gallery_shell.h/.cpp`：GalleryShell三栏壳层和FlowLayout换行布局。侧栏贯穿窗口，搜索/显示设置在顶栏，素材操作、筛选、排序及选择摘要位于中央。
- `src/asset_widgets.h/.cpp`：AssetDelegate网格/列表委托；AssetInspector缓存图与真实元信息面板；长路径按任意字符换行，复制仍取完整原始路径。
- `src/ui_tokens.h`、`src/ui_icons.h/.cpp`、`assets/icons.qrc`、`assets/icons/*`：统一设计变量、Lucide SVG资源、DPR渲染及QIcon/栅格缓存，附ISC许可证。
- `src/gallery.cpp`：迁移控件布局，继续使用原模型、过滤器、扫描及解码调度；新增收藏导航、网格/列表切换、卡片复选框及图文详情事件连接。
- `src/theme.cpp`：统一紧凑深色样式、蓝色选中/主操作、悬停/焦点/禁用状态、控件/滚动条/菜单。
- `src/preview.cpp`、`src/duplicate_dialog.cpp`、`src/cache_settings.cpp`：次级窗口样式和布局一致化；未更改工作任务与文件安全逻辑。
- `src/main.cpp`、`CMakeLists.txt`：版本0.5.2，Qt Svg与资源编译。
- `tests/test_gallery.cpp`：新增导航、多选、视图切换、图标存在、窄窗、长路径高度及源文件保留回归。
- `scripts/package-windows.ps1`：新增界面验收清单、Lucide许可证，更新包版本说明。
- `PRODUCT.md`、`DESIGN.md`、项目上下文/阶段/状态/README与第三方说明：记录本次约束、实现与验证。

## 移除的旧代码

移除gallery.cpp中的旧TileDelegate、旧顶部跨三栏布局和纯文本详情拼装。其职责迁入独立组件。未删除业务功能，没有更改SQLite结构、搜索规则、文件扫描、缓存或源文件操作实现。

## 与参考图的差异

- 保留系统原生标题栏；光圈标志来自Lucide，未仿制参考图彩色品牌标志和macOS交通灯。
- 参考图未展示的排序字段、批量收藏/取消及刷新所选仍在紧凑操作行。
- 标签/备注未成为数据功能，其位置显示真实通道、颜色及读取异常信息。
- 目录与素材呈现实际内容；无未经计算的查重数字。测试截图采用临时生成的纯色缩略图，不能代表真实素材效果。
- 缩略图以裁切方式贴合卡片；完整原图在原预览窗口查看，渲染数据不受裁切影响。

## 验证与风险

已经运行完整Mac回归、原生GPU回归、真实Qt窗口截图，并按参考图修正后复查。主要风险集中在新布局在Windows字体/驱动/缩放组合下的实际体验；旧版实机确认不替代新版验收。最新测试、CI与包哈希以PROJECT_STATUS.md为准。验收步骤见UI_REFACTOR_ACCEPTANCE.md。
