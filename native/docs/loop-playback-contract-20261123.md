# 嵌套循环节完整播放轨迹核对（2026-11-23）

## 来源和范围

直接执行实际旧版Workspace的playAnimationLoopSection及advanceAnimationFrame，不复制旧播放实现到生成脚本。对应workspace-commands-animation-playback.ts、workspace-animation-commands-helpers.ts及animation-loop-sections.ts；实际workpace动画测试的会话初始化方法复用。

144组输入：父四方向×子四方向×子重复次数（无限／1／2）×停用帧（三种：无停用／内部一帧／全部）。每组6帧、父循环覆盖全部帧并重复2次、子循环覆盖中间3帧；returnToStart=false，直接播放父循环节。比较起始帧及每个tick后的可见帧和运行／停止状态；原生使用现有loopPlaybackFrames和advanceLoopPlayback，按现有调用者完成时保留末帧的规则处理。

初始41步上限有4组未自然停止，未将其当作完整验收。最终256步只作防失控上限，生成器要求每组自然停止；最长45状态。最终144组、2160状态全部一致，无未完成轨迹。包括无限子循环在有限父循环中的一次展开、往返端点不重复以及禁用帧跳过。

## 结果和边界

唯一测试目标构建通过；CTest实际旧fixture12.37秒、原生逐帧对照0.06秒，总12.51秒通过。未发现需要修改的生产算法，本轮不重建或替换此前已验收的正式程序。新脚本和测试均登记来源，代码覆盖1146文件；strict仍保持全局缺口失败。

该矩阵证明上述嵌套播放场景，不代表已验证标签模式跨循环跳转、播放中的结构编辑、返回起始帧、任意深度嵌套或全部帧重排／删除。已有对应模块记录继续有效，整体迁移仍INCOMPLETE。没有新增功能、版本发布或用户数据清理。
