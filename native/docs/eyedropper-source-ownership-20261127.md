# 吸管来源全局归属纠正（2026-11-27）

旧版实际证据为 `legacy/src/renderer/src/core/eyedropper-source.ts`：默认采样每次读取全局存储，仅完整字符串 `current-layer` 表示当前图层。`components/app/EyedropperSourceControl.tsx` 监听全局偏好变更事件后重读，没有逐文档副本。

原生此前把来源放在 `ToolSessionState`，切换回已有标签可能取旧来源；新建会话又重置并从磁盘读取。这与旧版不一致。本轮删除会话字段和会话加载/重置，改为 `Editor` 唯一共享状态。普通采样、临时吸管、放大镜缓存、跨画布采样、颜色拖动、首选项草稿/应用/重置、两条原生来源入口统一读取它。首选项取消仍只丢弃草稿；应用成功才更新共享值。

启动按完整二进制字符串读取，空白/换行不再被流提取忽略；非法值回到合成图像。来源控制共用原子持久化方法，保存失败仍保留当前内存选择并显示既有错误。诊断模式不读取、写入真实来源偏好。现有采样、放大镜算法、文档数据、历史、图标及布局没有变化。

验证：编辑器边界检查751个源码通过，边界正反夹具33项通过；新增归属夹具允许共享所有者，并拒绝会话字段或 `currentTools().eyedropperSource` 回流。静态检查证明字段归属和消费路径，不能代替实际切换标签的桌面验收。最终新编译测试程序的无窗口 `eyedropper` 采样CTest通过（0.02秒，完整CTest0.09秒），日志 `native/build/eyedropper-global-source-ctest.log`；这项检查覆盖既有采样行为，不证明实际GUI标签切换。正式Release构建退出0，日志 `native/build/eyedropper-global-source-build.log`；唯一正式产物 `native/build/Release/moonsprite-native.exe` SHA256为 `C68EA3E0951CD0AA2AFB9D4FE6429C5D403FED86425849850A995B605F32B4D8`。来源覆盖1269文件、架构751源码/309目标通过；全部修改文件差异检查通过。桌面仍停止，未运行GUI诊断，全部功能迁移仍未完成。
