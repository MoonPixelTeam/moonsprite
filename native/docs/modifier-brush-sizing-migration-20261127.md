# 修饰键调整笔刷尺寸：接纳范围与源工具优先级（2026-11-27）

本模块依据实际 `canvas-pointer-down.ts`、`canvas-pointer-move.ts`、`useCanvasDeviceRouter.ts`、`useCanvasToolSession.ts` 和 `canvas-line-brush-size.test.ts`，承接修饰键横向移动、按下拖动、滚轮尺寸调整的工具接纳及临时工具竞争。不修改尺寸公式、1–64范围、反转偏好、笔刷算法、合成或历史。

旧版正向工具族是铅笔、橡皮擦、直线（包含curve）、喷枪、平滑、液化、选区笔刷。原生此前使用排除列表，漏掉曲线，却把文字、旋转当作普通铅笔纳入；额外的selectionPropertiesActive条件也错误屏蔽选区笔刷。现在复用现有legacy工具身份表增加正向策略，显式拒绝未知身份。原图像尺寸限制保持，但平滑/喷枪/液化/选区笔刷有独立尺寸，tilemap使用原生笔刷，按实际旧条件放行。

旧版模式限制分别处理：横向移动/按下拖动排除tilemap和free-tile的paint模式；滚轮只排除tilemap paint，不能自行添加旧版没有的free-tile wheel限制。原生在各自实际输入分支接上对应条件，不把它们合并成一个近似规则。

`useCanvasToolSession::brushSizingHeld` 的优先级工具族不含选区笔刷，也不看图像intrinsicSize或图层模式。它读storedSession，不能读临时工具后的有效tool。原生现在分别使用工具族判定，并通过已有Editor Property机制保存本次临时覆盖前工具身份；仅当现有恢复闭包有效且仍属当前文档时读取该身份。否则直接读当前活动工具。原来的弱会话恢复闭包/跨工程所有权不变，不增加按标签复制工具参数的机制。此举消除手形→临时铅笔→尺寸修饰键触发的来回切换，以及原铅笔→临时橡皮时的优先级错误。

现有工具设置oracle直接截取并执行旧pointer-move正向工具表达式和旧brushSizingHeld工具族表达式，覆盖全部29登记原生工具和3未知身份，与真实native两个策略比较，共64个独立期望。实际旧尺寸测试12项通过，9.65秒（测试体156ms），覆盖直线/曲线移动、正反向滚轮、配置绑定和快速工具竞争，日志 `build/modifier-brush-sizing-legacy-test.log`。

实际编辑器快捷输入诊断补充工具接纳/排除、已有选区属性的选区笔刷、曲线持久与临时笔画对照，以及两类源工具的重复同步/释放恢复；只编译，不启动窗口。此项不证明物理鼠标/多DPI/系统捕获验收，用户桌面停止要求继续有效。

来源1273、编辑器753、架构753源码/310目标与diff检查已通过；最终构建、实际native oracle测试和产物身份补记如下。整体迁移未完成。

最终结果：完整 `legacy-tool-normalizer` CTest通过3.80秒（CTest总3.86秒），日志 `build/modifier-brush-sizing-ctest.log`，包括新增32工具×2策略期望及原全部工具设置、快捷键、持久化/归一化和数据运行时预算。首轮及最终正式Release均退出0，以 `build/modifier-brush-sizing-final-build.log` 为准。唯一正式exe `build/Release/moonsprite-native.exe` SHA256：`0325BC815058858DFD98790CF3CB0E7D72BD81D26B8F1C94EEDD396BE6A53E27`。最终来源1273、编辑器753、架构753源码/310目标及差异检查通过。没有运行新增窗口诊断，不以旧测试/策略对照冒充原生物理鼠标/滚轮/捕获/多DPI验收；没有访问用户工程、设置、剪贴板或删除数据。
