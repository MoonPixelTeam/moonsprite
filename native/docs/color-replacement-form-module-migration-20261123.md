# 替换颜色完整表单模块（2026-11-23）

## 真实来源与承接

实际核对ColorReplacementDialog、ColorValueControl、LivePreviewToggle、zh-CN、color-replacement-preferences及workspace-commands-color的replaceColor／previewColorReplacement。现有资源替色用户批准语义继续遵守resource-replacement-20261117.md，不回退为仅修改特殊图层缓存。

两套颜色字段直接复用colorRole材质与独立ColorEditorPopup，原HEX／颜色模式／色板／实时颜色／窗口几何／全局拖色和原采色器承接；原right、eyedropper、eye与refresh素材保留。源颜色变化更新共享前景，替换色独立。原两个裸图标开关迁入共享PixelSwitch。大小／颜色／作用范围／数量提示／记忆及右侧取消替换按钮采用共享布局；原第二颜色行与范围重叠关闭。

六个标准目标、循环节与完整说明复用原目标解析，显示实际目标数量；不可用目标仍可选择查看说明并禁用替换，保留不存在的已记忆循环节。内部命令layer继续按旧活动帧语义工作，不作为新增普通选项。偏好读取验证scope，预览开关、记忆关闭恢复当前前后景及写入继续原存储；源颜色的预览前景行为对照旧effect。

父窗口关闭结束外层／颜色编辑器采色、关闭两个子窗口，再恢复预览或走原事务。替色专用dismissOnFocusLoss用独立监听器承接，避免继承final类，也避免与共享采色器的同类事件过滤器相互移除。

## 浮动内容适配

旧命令没有commitFloatingPaste。原生小剪贴板浮动会在live像素中缓存合成；仅移除提前提交会让取消浮动恢复旧像素并覆盖新替色。当前适配复用原cancel的所有者／delta／稀疏基线恢复及既有deferred overlay：替色前将独立普通剪贴板预览与源像素分离，沿原延后合成路径保持浮动；普通未进入该文档命令的手势路径不改。两个原生替色入口不再提前提交独立浮动。源恢复先预检目标／索引，使用既有存储交换，不引入另一套替色算法、历史或线程方案。

## 定向验收

保留原完整替色检查：精确RGBA、透明颜色、独立预览／取消、提交与UndoRedo、不连续／链接Cel、活动帧内部layer和活动蒙版；新增真实两个颜色控件／共享颜色弹窗、live颜色、内层采色Escape、失焦关闭／触发器开关、目标说明／不可用提交保护和普通浮动打开／取消／应用／Undo。正式独立诊断入口复用既有EditorCheck分发，不新增生产入口或版本。

旧版偏好与画布采色5项通过（6.35秒）。唯一正式final-build成功，完整color-replacement-check最终1×／2×分别1.67／1.50秒exit0。普通替色核心在浮动隔离修正后通过；indexed-replacement实际旧版1050组事务、不同颜色顺序重放、20个链接变体及边界／归档每Cel原始ID核对通过（5.10秒，含实际oracle生成共6.66秒）。报告分别为final-ui-validation.json、isolation-core.log、indexed-complete.log。

第一次窗口检查发现普通浮动取消覆盖新替色，修正源隔离后通过。采色专用监听器曾尝试继承final共享类导致构建失败，已改用独立Widget过滤器，避免侵入共享类与采色过滤器。初次截图中原eyedropper工具名未加载，现直接载入既有tool-eyedropper-normal PNG及禁用态；原SVG来源是legacy/src/renderer/src/assets/tool-icons/tool-eyedropper-normal.svg。最终实际2×color-replacement-form.bmp已查看，两颜色材质／吸管／方向／目标数量／eye开关与refresh确认图标及所有标签均可见。真实鼠标按下释放验证同一触发器关闭子窗，应用失焦只关闭子窗且保留替色父窗。

索引色旧测试仍断言生产入口禁用，且私有夹具带旧默认槽位、缺失另一链接图层第二帧槽位，现修正合法输入，同时显式保留颜色顺序与槽位的独立状态，原全部逐像素、色板、历史、共享／链接及编码原始ID断言保留。另一次额外回读实验要求原始存储几何／未知ID／内容无条件等价，实际旧decodeProject会对活动投影规范化：真实旧版opaque-zero样本在(6,0)从未知ID404透明变成ID0不透明，见color-replacement-legacy-readback.json。故撤去额外不符合旧版的无损回读假设，不改生产解码语义；这不代表所有格式读写或替换验收完成。所有过程失败日志保留，没有将失败计为通过。

本模块已登记路径迁移及定向验收收口，整体仍INCOMPLETE。来源1140文件／证据快照及diff检查通过；strict按整体已登记缺口退出1。

## 保留边界

继续既有坐标／工作内存预算、资源身份和全软件长期／硬件／格式组合验收。新增浮动隔离针对独立普通剪贴板；蒙版浮动、多Cel结构浮动与其它活动变换的组合尚未据本轮断言证明等价，不据此扩大完成声明。没有将源码登记解释为行为等价；整体allLegacyAligned=false与strict失败保留。无版本发布／分支／生成物提交／用户数据清理。


后续2026-11-23实际事务纠正：本记录对浮动“独立源”的概括不能覆盖小块缓存预览；最新32组旧版Store实测及160阶段状态对照见[floating-document-commands-migration-20261123.md](floating-document-commands-migration-20261123.md)。普通替色强制隔离已撤掉，尺寸／替色继续旧cached／deferred两条路径；确认目标选区与操作后历史数组引用按旧版补齐。本文早期相关概括由该记录取代，其余表单与定向验收证据保留。
