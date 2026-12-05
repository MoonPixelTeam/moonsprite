# 数位笔输入模块（2026-11-21）

状态：笔输入设置、临时工具及压力链已接通并通过核心与正式入口定向检查；整体迁移未完成。

旧版来源：canvas-device-tools.ts/test.ts、canvas-input-pointer.ts、useCanvasDeviceRouter.ts、file-preferences.ts/test.ts 和 PreferencesDialog.tsx。原生来源：现有LAF Windows Pointer输入，将PT_PEN／PEN_FLAG_ERASER映射为Pen／Eraser，并将系统压力归一到0至1；MouseMessage继续携带这些真实数据，未新增合成压力或模拟浏览器。

## API及工具优先级

旧版auto和windows-ink最终都使用浏览器PointerEvent，只有disabled阻止笔进入画布输入；原生默认LAF TabletAPI::Default即WindowsPointerInput，两个启用选项沿用该已存在后端。disabled只阻止笔尖／笔尾画布包，鼠标仍可编辑。不擅自添加Wintab选项或替换原生输入后端。

笔尾启用时优先为橡皮，覆盖右键／侧键；未启用时按普通笔尖工具处理。画布非背景右键设置优先于笔侧键；默认背景右键下，侧键可临时橡皮／取色／抓手。“不处理侧键”表示没有临时工具覆盖，仍保留普通背景色右键行为。笔尾默认值按真实legacy修正为true，取代原生未接通占位行的false。

临时工具复用已有DeviceToolController、独立橡皮笔刷配置、捕获／取消／失焦／切换文档恢复；压力保持原始native包值，沿用已迁移的可靠压力识别、动态映射和pressureEnabled gate。临时笔手势按PointerType拥有，不允许兼容鼠标松开包结束仍活动的笔操作。

## 验证与范围

复用现有 --device-tools-check，新增三种API、启用／关闭笔尾及右键优先级、四种侧键动作、原色取样、背景色回退、实际笔尾压力、兼容鼠标释放过滤、失焦恢复及真实设置可用／取消／应用。已有editor-preferences目标扩展默认、持久化和非法选项。相关brush-dynamics与右键入口继续复核，不建立同义测试目标。

多指触控导航／撤销手势、输入测试区及倾斜／笔杆旋转数据另属尚未完成的设备能力。本轮不启用无消费者的倾斜／旋转开关，也不把自动Pen消息断言称为真实硬件、多显示器／DPI或长期验收。


## 最终验证

唯一正式Release最终构建退出0（pen-input-pressure-final-build.log）；--device-tools-check实际进程退出0。包括原有七种鼠标动作、三种API、停用笔后鼠标仍可绘制、六组笔尾开关／右键配置、四种侧键、右键优先、取色只改前景色、兼容鼠标包过滤、笔尾松开报告为Pen时正确释放、失焦恢复，以及真实首选项取消／应用。

实际压力0.1／0.9经原生消息驱动笔刷尺寸1／8，落笔只提交一次历史，Undo／Redo还原像素；关闭pressureEnabled后使用原始8px尺寸，取消不改变作品。editor-preferences与brush-dynamics两个已有核心目标运行通过，未新建测试目标。受影响 --tablet-assist-check、--shortcuts-input-check、--key-display-check 与 --script-entry-check --operation-events-only实际退出均0。来源1087文件及证据快照、架构656源码／290目标、编辑器边界和diff通过。

笔尖／笔尾同属笔设备类型，兼容鼠标包不能结束临时笔手势；笔尾抬起时若原生将类型报告为Pen，继续接受同一类笔松开。原生Windows Pointer已经负责按钮转换及兼容包基础过滤，本轮没有复制驱动或改写上游LAF。仍需物理硬件验证笔接触期间侧键切换、驱动组合、笔尾类型和多显示器／DPI；自动消息不能证明这些硬件边界已通过。多指手势、测试区及倾斜／旋转没有宣称完成。未进行全量回归、图像／布局／素材改动、发布、版本变更或用户数据清理。
