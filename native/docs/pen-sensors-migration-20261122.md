# 数位笔倾斜与旋转遥测迁移（2026-11-22）

状态：模块接线与定向验证已收拢；物理数位笔／驱动／DPI／持续使用验收保留，整体迁移仍 INCOMPLETE。

## 实际旧版依据

- `legacy/src/renderer/src/components/tablet/TabletInputSettings.tsx` 的 onPointerMove 无条件读取 tiltX、tiltY、twist，与 pressure、buttons 一起显示；清空按钮只清位图和 tested，保留最后一份遥测。试笔不修改工程。
- `legacy/src/renderer/src/core/file-preferences.ts` 中 tiltEnabled、twistEnabled 默认 false，读取仅接受 true；`PreferencesDialog.tsx` 提供两个偏好开关。对实际源码的引用搜索确认两个字段没有绘画消费，不据名称自行增加笔刷效果，也不让开关阻止旧版无条件的试笔遥测。
- `native/.cache/laf/os/win/window.cpp` 的 PT_PEN 分支只承接压力和笔尾，ui::MouseMessage 没有倾斜／旋转字段。复用现有 Windows Pointer HWND 适配器，限定到设置第12页的实际可见试笔区；不修改上游缓存或现有绘画事件、压力、捕获及历史处理。

## 原生适配

在 WM_POINTERUPDATE 读取 GetPointerPenInfo，分别依据 PEN_MASK_TILT_X、PEN_MASK_TILT_Y、PEN_MASK_ROTATION 取度数。有效范围 X/Y 为 [-90,90]，旋转为 [0,359]；合法 0 与不可用分开。查询失败、缺少有效位和越界数据清除对应旧值，不伪造零数据。

传感补充使用已有 OS Callback → UI Callback FIFO，只更新实际试笔控件的遥测；不额外画点或重新发送按下／移动／松开。命中沿用试笔画布、设置滚动视口和最前方控件判断；已有捕获允许区外移动。弱生命周期、控件 reset 代次及控制器代次屏蔽退出、失焦、页签切换和关闭后陈旧消息。非笔设备移动清掉旧笔传感值，清空试笔保留最后遥测，离开设置页恢复初始不可用。

两个设置按旧版承接持久化、草稿取消及应用，默认 false。试笔遥测在两个开关关闭和作品笔 API 停用时仍可显示，保持旧版语义。本模块完成不代表新增倾斜笔刷或旋转笔刷。

## 验证

正式 device-tools 入口扩展实际原生窗口、偏好控件、Windows 数据结构解码与双层 FIFO 检查；模拟数据进入生产适配方法，不能替代真实硬件调用 GetPointerPenInfo 的验收。覆盖边界、合法零、部分有效位、越界、查询失败、连续消息、笔尾、鼠标清理、清空保留和页签陈旧数据、设置 Cancel/Apply、作品像素／revision／history 隔离。沿用 editor-preferences 核心目标检查默认与持久化及非法值，不新增测试目标或全量回归。

正式构建、实际退出码、图像和静态检查结果待补。物理数位笔／驱动、多显示器 DPI 和长期使用尚未验收。

## 最终结果

唯一正式 Release 与 editor-preferences-tests 构建退出0（pen-sensors-final-build.log）。实际正式程序 `--device-tools-check`、`--preferences-catalog-check` 经 Start-Process -Wait -PassThru 取得退出0，editor-preferences-tests 核心实际退出0。设备入口同时包含既有右键、笔压力／侧键／笔尾、试笔区和完整触控检查；只运行受影响入口，不新增测试目标或全量回归。

新增检查通过 Windows 数据结构与生产双层 FIFO 观察实际试笔控件，包含有效边界／零／部分有效位／越界／查询失败、鼠标到笔切换、清空保留、区域外排除、控制器重置和设置页卸载陈旧消息、两个原生开关 Cancel/Apply、关闭绘画 API 且关闭两个传感开关仍采集遥测、作品像素／revision／history 不变。物理 WM_POINTERUPDATE／GetPointerPenInfo 由硬件产生的入口尚未实机验收，不把模拟结构检查称为硬件验证。

已查看 `native/build/Release/touch-navigation-owned/pen-sensors.bmp`：实际控件离屏绘制显示压力0.50、倾斜-90°／90°、旋转359°，10px Fusion 默认2×可读，无截断或重叠。不是物理桌面截图；没有整窗／多DPI／长期验收。

构建期间复核发现非笔事件递增控件代次可能误丢弃随后已排队的笔遥测。核对唯一 CMake PID41900 命令后主动终止第一次构建，等待终止后改为只有 reset 递增代次；正式 FIFO 回归明确覆盖较早鼠标消息和较晚笔样本，最终构建与运行通过，未在构建运行中改源码。首次停止记录保留，不把它当作最终构建失败。

来源1097文件及证据快照、架构664源码／291目标、Editor边界与diff检查通过。无版本修改、打包、发布、用户数据或缓存清理；旧版没有倾斜／旋转绘画消费，不宣称本轮新增此类笔刷效果。
