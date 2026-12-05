# 循环节属性表单迁移（2026-11-23）

## 依据与实现

直接依据legacy AnimationLoopSectionDialog.tsx的名称、帧范围、播放设置、摘要分组：名称独立一行，范围长度／总帧数和范围条，开始／结束帧两列，播放方向与有限重复，末尾摘要和取消／保存。创建时标题为“创建循环节”，编辑已有节为“循环节属性”。复用现有Pending::LoopSection与loopDraft／commitLoopEditor，不建立第二个循环节模型。

默认无限、开关有限重置1、1..frameCount和1..9999、方向枚举、反向输入归一化、JS风格名称修剪以及单次历史沿用既有实现。前轮已修复NumberInput默认非live语义，本轮不改变。新增两个范围标签拖动采用FormField同等规则：显示器相对物理像素除以uiScale得到逻辑位移，Shift加速10倍；只调整已接受的数值，最后归一化沿用Math.trunc。标签是原生透明子控件，登记为当前modal控件且加入既有SettingsSection过渡分组；输入隐藏时隐藏标签并结束捕获。

复用现有原生边框、字体、按钮和图标，不重画素材。正式产物仍唯一native/build/Release/moonsprite-native.exe。没有修改Document／Editor公有接口或生产数据格式。

## 验证

沿用前轮旧版循环节／数值27项与144组2160状态的实际嵌套播放对照，本轮UI变化不重复这些无关算法。现有loop-unicode-name入口含数值、有限无限、方向、取消、no-op及UndoRedo，新增标签modal归属、物理位移与捕获释放检查，最终唯一正式Release构建通过，loop-unicode-name实际专项1.995秒exit0；最终2×loop-properties-form.bmp已核对，标题、两列数值、范围条、播放选项和右下按钮完整可见，标签拖动归属／步长／捕获检查通过。初次构建发现夹具通过基类调用protected onProcessMessage，改为公开sendMessage后通过，保留失败日志。额外quick-command组合检查6.615秒exit1，在循环节阶段之前失败于“Custom workspace final panel differs from original docking model”；本轮未定位该更广工作区错误，不能声称组合动画全通过。源覆盖1146文件及证据快照、diff通过，strict仍因全局未完成exit1。

整体迁移仍未完成；本条只覆盖循环节属性表单及其已登记保存流程，不声称所有动画功能或长期使用验证完成。

后续结论：上述组合失败已由共享计时器终点发布修复关闭，三次完整组合及循环节回归通过，详见[终点修复](workspace-motion-endpoint-20261123.md)。保留原失败作为调查证据。
