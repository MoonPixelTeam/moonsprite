# 动画设置数值与颜色窗口迁移（2026-11-23）

## 来源和保留语义

直接依据LayerSettingsEditor.tsx的洋葱皮设置、NumberInput.tsx、RangeField.tsx和file-preferences.ts。四字段NumberInput均未指定live，因此文本为草稿，失焦／Enter提交；步进与滚轮立即修改已接受值。此前原生AnimationSettingNumber缺少numericSteppers／numericValue配置，本轮接入共享步进器、原数值范围0..8／0..100和原回调；支持EnterPad，保留小数的实时使用和保存时归一化。

最短往返数值显示避免0.58显示浮点长尾；不降低保存精度。窗口最小宽度增加以容纳单位和原步进器。原颜色弹窗用固定400×440物理像素，本轮改为200×220逻辑像素随界面倍率缩放，并限制在当前显示器内。默认2×尺寸不变。

保留开关启用时showDuringPlayback=true、关闭保留该值、当前／全部图层、左右帧数、透明度滑块失焦／外部点击关闭、RGBA颜色、实时设置回调及恢复默认。所有素材仍来自已登记的旧版；无新图标、无新存储格式／文档字段。

## 验证

实际旧版LayersPanel中2项相关测试通过（其余105项未执行），总15.74秒，测试本体797ms。新增原生检查覆盖非live文本草稿、从已接受值步进、最短小数与非法恢复；保留原有滑块／颜色／开关／恢复默认、设置持久化失败保护和文档历史隔离检查。唯一正式Release及animation-settings-tests构建成功；核心CTest0.10秒通过（总0.16秒），实际--animation-settings-check1.611秒exit0，包含新增非live／步进／显示断言和原有开关、范围滑块捕获、RGBA颜色、重置、窗口尺寸及文档历史隔离检查。最终2×animation-settings-final.bmp已核对，单位／步进器和原分组完整可见。来源1146／证据快照与diff检查通过，strict仍因全软件未完成exit1。本轮未宣称独立1×图像或硬件输入验收。

整体迁移仍INCOMPLETE；不把本模块定向检查当成全部动画／硬件或长期使用验收。
