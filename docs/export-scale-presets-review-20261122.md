# 导出倍率预设完整复核（2026-11-22）

本轮按模块复核既有迁移，不重新实现已接通功能。实际legacy来源为core/file-preferences.ts的DEFAULT_EXPORT_SCALE_PRESETS、boundedInteger及parseExportScalePresets，以及components/dialogs/PreferencesDialog.tsx预设页、persist和新增／删除处理。实际旧版新增100、最少保留一项、编辑时保留重复行，保存时按1..6400规范化／舍入／顺序去重，无有效项回退100／200／400／1000／2000。原生readPreferenceScales默认不去重，Apply才归一化；此前怀疑的提前去重并不存在，未改动该逻辑。

既有动态行、表达式提交、草稿／取消／应用、带引号文本存储、默认优先100否则首项、导出快捷按钮及水平滚动继续复用。静态／动画／帧序列沿用实际导出选项；SVG界面以x显示，内部仍百分比，不另建倍率或导出算法。

修正实际缺失：新增倍率原先只有文字，本轮与新增尺寸共用既有text_button的原plus图标及文字呈现。图标来自legacy PixelUtilityIcon的plus，沿用import-legacy-utility-icons.py／toolIcons已有素材，不自行画加号或使用文字替代图标。不改布局规则、存储格式或作品。

唯一正式Release构建退出0，日志build/export-scale-presets-review-build.log。实际--custom-export-scales-check退出0，覆盖新增保留编辑／删除／Cancel不泄漏／Apply舍入去重顺序及编码重载、最后一项禁删、静态／GIF／帧序列默认值、SVG1.5x、100优先、长快捷列表末项可达和点击，以及2×1作品150%真实导出PNG后解码3×2／源dirty隔离。使用现有检查，不新建测试目标或重复全量回归。

实际--preferences-catalog-check退出0，覆盖720×600／1280×960全部设置页与滚动／模态输入。已查看build/Release/preferences-section-10.bmp原生离屏渲染：新增尺寸及新增倍率均显示原加号与文字；其余动态行按已有视口裁切。该图不是物理桌面截图，不宣称完成多DPI或物理输入验收。

Node stripTypeScriptTypes执行实际旧版默认值／boundedInteger／解析函数，三组结果写入build/export-scale-presets-review-oracle.json；首组与既有原生核心断言一致，空列表回退及非数字过滤单独核对。没有手写解析器替代旧版作为oracle。

来源1106文件／快照、架构670源码／291目标、Editor边界及diff检查通过。原素材沿用legacy/LICENSE源可用许可第2节内部修改／构建权限，第三方依赖维持各自许可。本轮没有新测试目标、版本修改、打包发布或用户数据清理。本模块复核收拢；整体迁移仍INCOMPLETE，物理输入、多DPI和长期替换验收保留。
