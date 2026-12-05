# 动画补间表单迁移（2026-11-23）

## 范围和来源

本轮承接实际 `AnimationTweenDialog.tsx`、`NumberInput.tsx`、`FormField.tsx`、`PreviewPlaybackControls.tsx` 与对应测试及 zh-CN／styles.css。旧版 NumberInput 此处没有传 live，默认 false：普通输入仅为草稿，失焦／回车提交；标签拖动、滚轮和步进立即改变数值。保留该行为，不将通用控件的 live 默认值误带入补间。

主表单保留图层／帧范围、相邻帧模式、循环节、时间、终点变化、路径、曲线、自动扩展画布、合成预览、播放／定位和终点显示。采用既有原生组件与两列字段分组，补全逐项标签、物理像素标签拖动、上下步进、单位、实际参与层数、总时长、当前帧／总帧数和自动裁切解释。数量1–120、时长1–60000、位移±16384、旋转±3600、缩放1–1000、不透明度0–100；继续Math.round对应的floor(v+.5)。表达式Enter仅提交数值，普通Enter生成，非法表达式恢复最后有效值。

播放／暂停复用已导入的legacy PlaybackPixelIcon素材，关闭与全部共享控件保留现有原图标；无重新绘制。已核对Source-Available License第2(b,c)允许修改与内部开发运行，本轮无二进制分发。

## 保持的实现边界

复用既有prepareCrossfadeTweenSource／prepareTransformTweenSource、所有图层和组选区解析、时间轴与资源目录、路径／曲线子窗、终点缓存、取消／确认及单次历史，不增加文档字段或另造算法。修复仅涉及表单与它的实际信息输入。循环节不存在时禁用选择，错误状态清空参与层计数。关闭表单释放标签捕获和终点捕获。

## 验证

实际旧版AnimationTweenDialog和NumberInput共26项测试通过（19.16秒），其中测试本体4.24秒。原生animation-crossfade／animation-transform两项核心检查通过（2.21秒）。初轮正式moon-crossfade窗口通过；最终moon-crossfade和quantization-morph完整窗口流程均通过，moon-crossfade为2.233秒；最终quantization-morph完整流程6.084秒。

定向新增检查：普通草稿不提前生效、表达式Enter不生成、非法恢复、共享步进、标签物理单位及capture释放。现有检查保留相邻帧／组范围、当前帧／循环节变换、子窗取消应用、终点alpha／不重采样、撤销重做和实际工程保存重开。

首轮缺少正确tooltips头路径及成员函数被构造参数遮蔽的编译问题均已修正并保留日志。首轮截图暴露父窗在尚未挂接Manager的入场绘制中调用子控件isVisible造成数字标签不画，改为依照实际模式绘制标签。截图辅助等待正常消息循环完成入场与重绘，不用过期合成缓存宣称验收。最终唯一Release构建成功，完整quantization-morph窗口检查exit0（6.084秒）；两个模式的最终2×图像已核对：`native/build/tween-form-transform-final.bmp` 与 `native/build/tween-form-between-final.bmp`。相邻帧模式隐藏终点控件并清空其布局占位，验证实际可见性；截图在正常消息循环后完整重绘。重复路径的查看可能命中工具图像缓存，最终使用独立文件名并核对文件哈希，不将缓存旧图当作新的运行证据。来源1144文件、证据快照和diff检查通过；strict仍因全软件未完成保持失败。

本轮范围为补间主表单及既有相关流程，整体迁移仍INCOMPLETE，不把当前表单检查推广为任意拓扑／长期运行或全软件替换验收。
