# 图片序列导入模块（2026-11-23）

最终状态：本模块下列已登记路径完成适配和定向验收，唯一正式Release成功，无在途构建／运行。过程中的“构建中”保留作历史记录，最终结论见文末。整体迁移仍INCOMPLETE。

## 范围与实际来源

按旧版连续编号识别图片序列、逐批选择动画／分别打开／取消、勾选文件、时长、仅本次重复及持久记忆、后台读取／组装与事务发布。保留已有实际文件入口、解码器、色板处理、加载提示和原生资源预算。

实际阅读来源：`legacy/src/renderer/src/core/image-sequence.ts`、`core/image-sequence-preferences.ts`、`store/image-sequence-import.ts`及测试、`components/dialogs/ImageSequenceFields.tsx`／CSS、`components/NumberInput.tsx`。来源与适配登记在legacy-provenance.json，不凭通用动画软件习惯重设计。

## 直接复用的既有行为

现有image_sequence::batches／open／Settings、后台DocumentLoadingDialog及openImageSequenceDocuments继续使用。按连续尾数与一致补零分组，别名去重、数字安全范围、不同目录／格式及间断拆批；选中项按原序列顺序导入。无选择不读取／记忆，取消停止后续批次；repeat仅本次调用，remember存储明确选择与时长。读取失败／尺寸不一致／已有动画不发布半成品。每张源图复用自己的色板合成，输出新RGBA动画、循环开启、dirty、无来源文件／归档；原文件不变。原生256MiB工作预算和10000帧上限保留，不把此边界称作所有硬件资源等价。

## 本轮关闭的差异

时长原来使用PixelEntry文本直接stod，缺少旧NumberInput的live数字、表达式提交与步进。本轮直接复用现有ScriptNumberEntry／ScriptNumberLabel（原生扩展已用的相同NumberInput适配），继续使用PixelEntry的过滤／算式／剪贴板／光标／步进和撤销。普通数字实时按sequenceDuration截断并限1..60000，表达式待Enter／blur／真正提交；表达式Enter不提交动画选择，非法表达式恢复已接受值。确认先消费活动算式，再发布选择；取消仍不执行序列读取或记忆。

列表原来只显示basename且用开关，旧ImageSequenceFields显示完整文件路径并用CheckboxField。本轮改用已有PixelCheckbox，保留完整路径；复用PixelScrollBar支持双轴滚动、viewport裁剪和物理坐标，长路径和尾部文件可达，滚动不改变选择顺序／索引。repeat／remember也复用原生复选框。

传入的selected／repeat／remember现在按旧组件受控初值恢复；非空selected不再被默认全选覆盖。实际导入服务仍决定无选择／取消／记忆的语义，不在窗口另写导入状态机。

## 验证过程

- `build/image-sequence-module-legacy-tests.log`：实际旧store/image-sequence-import测试14项通过。
- `build/image-sequence-module-core-validation.log`：既有image-sequence-import通过，覆盖分组／补零／别名／非法序列、顺序选择、时长限值、repeat／remember／损坏偏好、读取失败／尺寸／动画原子拒绝、真实PNG与Unicode文件及工程往返、每源索引色板。
- 现有timeline-gif-drop实际流程保留两张PNG导入、源文档隔离、取消及分别打开断言。
- 同一检查新增两个实际popup流程：受控初值、live数字／截断、表达式Enter、步进、非法值、上限、标签捕获、12个长路径checkbox、垂直尾部与水平可达、滚动后源索引、Escape／确认焦点算式。未新增测试目标。

当前唯一正式构建 `build/image-sequence-module-build.log` 正在运行，尚未做新程序最终GUI／图像验收。不得用早期核心通过替代最新界面。整体迁移保持INCOMPLETE。


首轮唯一正式构建 `image-sequence-module-build.log` 成功，`image-sequence-module-ui-validation.json` 实际完整timeline-gif-drop流程1×／2×均退出0（6.19／6.17秒）。新增字段／长路径／滚动／受控初值及原实际PNG组装／取消／分别打开断言通过，原时间轴拖入／其它文件入口检查也未移除。

查看实际2×图片序列窗口发现两文件长路径显示横向滚动条后，最小列表高度没有计入边框和滚动条，第二行初始被截断。本轮修正为以实际完整路径宽度计算列表首屏行数所需高度，保留最大六行和原双轴滚动。勾选行的14%原蓝色背景及hover／focus边线按旧CSS承接，checkbox素材／实际文字继续由共享控件绘制；显式选择背景不另画白色选中框。重新采图先flush／dispatch实际窗口，避免旧framebuffer作为布局证据。

最后 `build/image-sequence-module-layout-build.log` 正式构建中，最后布局改动尚未验收；前期通过不是最终通过。


## 最终功能—证据矩阵

| 路径 | 实际证据 |
| --- | --- |
| 连续编号、补零／跨位数、别名、不同目录／格式／间断拆批 | 实际旧14项及既有image-sequence-import核心检查 |
| 勾选子集原顺序、全不选、Cancel后续批次 | 旧／原生核心及真实窗口动画／分别打开／取消 |
| repeat本次／remember跨次／失败偏好处理 | 既有核心检查，窗口恢复受控初值和提交checkbox状态 |
| 时长live数字／截断／算式／Enter／步进／无效值／限值／标签拖动 | 实际popup1×／2×，确认前消费活动表达式 |
| 完整路径／原checkbox／勾选背景、双轴滚动和尾部可达 | 实际12行长路径滚动／源索引检查及两行首屏最终图 |
| 原子合成、失败不发布、背景加载、已读文件和源文档隔离 | 核心失败／尺寸／动画场景；原完整timeline-gif-drop流程及真实PNG导入／分别打开 |
| RGBA／每源索引色板／透明像素、dirty／新身份／循环／工程重开 | 既有原生核心及真实GUI动画输出与原文档像素断言 |

最终正式构建 `build/image-sequence-module-layout-build.log` exit0；`build/image-sequence-module-final-validation.json` 完整1×／2×流程均exit0（5.92／5.84秒）。实际2×图 `build/Release/image-sequence-dialog-final.png` 与 `image-sequence-controls-module-final.png` 已查看：两行首屏完整，长路径可横向访问，勾选背景、数值和底部按钮无重叠。长列表滚动时截去开头的路径部分是预期横向视口，不是数据被basename截断。

旧14项及原生核心通过后，最后只改列表材质／高度与采图，没有重复未改动的组装／编码检查。来源1139文件／快照和diff通过，strict继续exit1，保留其它迁移缺口。不推导所有资源预算、所有硬件／多DPI或全软件替换已经完成；没有版本变更／发布或用户数据清理。
