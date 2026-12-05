# 非原生保存兼容性迁移（2026-11-23）

## 实际来源与本轮范围

直接执行 `legacy/src/renderer/src/core/document-save-policy.ts::documentSaveCompatibility`，通过现有 Vitest 环境构造220组RGBA／索引色输入，覆盖11种格式及不透明、透明、半透明、256颜色、偏移、不透明度、独立瓦片资源、启用／已有缩时记录和非法瓦片Cel。

原生在 `image_save.cpp` 使用既有 `RasterColorContext::rgba` 解析索引ID，保持旧版Map重复ID最后值规则。此前直接把索引ID当RGBA，导致不透明JPEG误报透明、半透明及多色GIF漏报。ASE资源提示现在包含独立tilesets，缩时独立使用timelapse类别，只有enabled而无snapshots不提示丢失。ASE／PSD可编辑检测完整保留text／tilemap／freeTiles字段条件。

## 验证边界

198组可构造原生状态逐项对照实际旧版输出。另22组在普通栅格层塞入tilemap，原生既有Timeline结构检查拒绝；独立断言拒绝，不弱化门禁、不将其计入行为等价数。opacity夹具必须同时设置Cel和Layer，因原生导入将当前Cel投影到图层；初始仅设置Layer造成两项假差异已修正。

追加索引色PNG／JPEG／GIF真实编码并重开，验证尺寸、不透明度及无损格式颜色；缩时从空记录到已录制的类别变化必须使旧保存批准失效。复用image-save、aseprite-save-policy、captured-save测试覆盖既有路径／失败／保存状态，不复制编码算法。

## 保留差异与待办

旧版和当前原生保存策略都未提示工程参考图库／画布参考图丢失，补提示是新增用户行为，仍等待用户对先前问题的选择；此轮保留现有行为，不宣称GAP-017关闭。全软件格式替换与其它未登记组合仍未完成。本轮无版本／发布／图标或布局改动。

## 执行记录

初次对照构建修复Windows GetObject宏冲突。加入真实解码后发现测试目标缺少既有moon-pattern-import链接依赖，已补齐；保留失败日志。最终5项CTest全部通过，共8.64秒：实际legacy fixture6.08秒、198组兼容性与22组结构拒绝0.10秒、image-save0.25秒、captured-save2.10秒、aseprite-save-policy0.04秒。

初次完整保存界面及decision-only检查以0xC00000FD退出。使用仅位于build目录的Win32调试脚本、栈展开与当前正式产物链接MAP定位：smokeAsepriteSaveLifecycle栈帧约640KiB，叠加实际saveProject、弹窗回调、closeDocumentTab、refresh及fillBrushLibraryDirectory的64KiB路径缓存触及默认栈上限。改为在堆上持有夹具工程和解码结果；全部输入与断言保留，未扩大产品栈、未修改产品保存逻辑。修复后唯一正式Release构建成功，decision-only实际流程3.963秒exit0，完整保存生命周期3.862秒exit0，包含GIF内容使用静态扩展名打开、取消、保存及重开。失败日志、调试记录和当前链接MAP均保留在build，未创建第二个程序。

来源1144文件及证据快照通过，strict按全仓已知缺口保持exit1。git diff --check通过。本轮保存策略已知差异修复完成；参考图提示仍待用户明确选择，未宣称全部软件迁移完成。
