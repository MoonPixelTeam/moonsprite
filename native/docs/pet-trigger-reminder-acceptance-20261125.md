# 宠物条件播放与提醒模块验收（2026-11-25）

## 来源与实现

实际旧包为 `legacy/src-tauri/resources/bundled-extensions/pet-companion.msext`，入口为runtime/index.html与ui/pet.html；生成来源为legacy/scripts/export-pet-package.mjs。原生通过既有port-pet-companion.py转为宿主组件，保留业务脚本。

本轮对旧包与build/native-builtin-resources/pet-companion.msext解包核对：manifest及PNG逐字节相同；stopRepeatingTrigger、markActivity/triggerAnimation、acceptNoticeDistance/notifyNearest的实际代码相同；空闲定时器仅将document.hidden替换为原生spriteHidden。六项比对与SHA256见build/pet-trigger-original-source-check.json。本轮没有改写条件、冷却、优先顺序、随机选择或最近者算法。

## 原有完整链路复核

pet_sprite_runtime_test.cpp已有较早文档未纳入最终结论的24类条件、空闲、冷却和多宠物提醒检查。本轮构建当前目标后，原有完整模块8.74秒通过（pet-trigger-review-ctest.log）。证据来自实际JsSession、转换包、原始74帧素材；窗口presentation为受控边界，图像加载仍走原生任务。

24类条件包括16类宿主编辑事件、hover/leave/click/enter、drag-start/dragging/drag-end及idle；核对活动停止空闲循环、工具不匹配、冷却重入、持续播放/悬浮重复退出。提醒覆盖保存、未保存阈值及clean后停止、时钟本地化、两只宠物的最近者选择与旧通知隐藏、连续绘制休息、全局关闭提醒和停用关闭全部窗口。未来clock事件用于分钟阈值，不篡改Date/定时器，也不声称真实经过一分钟。

## 新增槽位调度验收

沿真实旧triggerAnimation分支新增：

- 同一事件多个合法槽位时首个可用槽位获选，空帧槽位跳过。
- 首项处于自身冷却时继续匹配后项。
- 动画忙碌时正冷却条件被丢弃，结束后不自动排队；之后新事件仍可触发。
- 零冷却条件立即打断当前普通条件动画。

场景运行同一实际扩展脚本，断言真实sprite.present帧输出，不替换条件算法。不同合法槽位ID隔离场景，避免重新配置仍保留的triggerLast影响首轮准入。

新增场景首次在忙碌完成后的显式重触发等待失败；诊断细分到该等待点，保留pet-trigger-order-final-ctest.log及pet-trigger-order-diagnostic-ctest.log。原夹具把收到待机帧当成已越过播放/冷却时段；现按200ms实际播放覆盖260ms泵送观察，核对整段不排队后才重新发送事件，不改变生产逻辑或增加重试。最终目标构建成功（pet-trigger-order-settled-build.log），完整模块10.05秒、CTest总10.10秒通过（pet-trigger-order-settled-ctest.log）。

## 结论与边界

条件事件路由、槽位调度及提醒模块完成上述完整链路验收。此前空闲/冷却/最近者/休息提醒尚未验证的状态由本记录替代，不再作为完全未迁移功能重复开发。

本证据不穷尽全部槽位排列、随机概率、失联窗口竞争、输入设备、多DPI/多显示器或长时间运行；这些继续属于具体异常/整体桌面验收。包管理/最大素材往返为独立模块，条件检查不能代替。整体迁移保持INCOMPLETE。

本轮只改既有测试和来源/迁移记录，来源1222文件及快照通过，strict继续因整体缺口失败；没有架构/生产变化，不重复正式GUI构建及未改的界面检查。正式可执行文件保持前轮已验证产物，无版本/发布/外部工程或用户数据清理。
