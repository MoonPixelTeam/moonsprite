# 图案／临时图像笔刷取消与退出（2026-11-22）

承接恢复设置模块回归发现的真实失败：完整--brush-library-panel-check在“Temporary image stroke Escape did not restore pixels”退出1。本轮未删除该断言，也未把预期改为当前错误结果。

实际legacy来源为useCanvasInteractionCancel.ts、canvas-keyboard-router.ts、App.tsx、app-active-tool-shortcut.ts及workspace-commands-tool.ts的exitPatternBrush。画布取消回调通过捕获阶段路由注册，Escape先cancelActiveCanvasInteraction：清除手势锁、回滚预览像素／已提交填充并清理输入；之后App处理Escape，shouldExitPatternBrushOnEscape只认可临时捕获、铅笔图案或桶填充图案，exitPatternBrush保留桶工具与画笔采样模式并恢复普通笔刷配置。不能只看到exitPatternBrush自身的手势锁就误判绘制中Escape无效。

原生差异：editor_input.cpp旧分支直接清空图案并返回，普通笔画没有进入后面的cancelStroke；桶填充的专门fillDragging分支又先于图案退出返回。现有选区／渐变／形状／输入作用域优先级继续沿原路径，图案分支复用endSelectionGesture及cancelStroke完成取消后再exitTemporaryBrushCapture／saveBrushPreferences。退出条件收敛为旧版实际范围，擦除、选区、渐变等非铅笔／桶工具中的暂存铅笔图案不再被无条件清空。不重写笔刷采样、像素事务、资源缓存、笔刷存储或撤销算法，不新增图案或UI素材。

唯一正式Release构建退出0：build/pattern-brush-escape-module-build.log。最新完整--brush-library-panel-check退出0，包含旧库全部浏览／缓存／拖放／删除确认／文件锁／本地及工程资源／实际图像笔画UndoRedo和原失败断言。新增定向断言要求先真正产生可见预览，再按Escape恢复全部原像素、历史位置、笔刷与捕获状态；迟到鼠标释放不提交；擦除／选区保留暂存图案；空闲铅笔退出；真实桶填充预览先回滚再清图案，仍保持桶工具，迟到释放也不写历史。没有以单点通过替代整图恢复。

实际--canvas-resize-check退出0，该既有入口先运行smokeTemporaryBrushCapture，覆盖原Ctrl+B入口、捕获前取消、真实矩形捕获、恢复选择参数与7px／83%普通笔刷、空捕获／超限失败、切工具清理，再执行原画布调整链。未新建测试目标或重复全量回归。

在legacy目录执行node node_modules/vitest/vitest.mjs run src/store/workspace-temporary-brush.test.ts src/components/app/app-active-tool-shortcut.test.ts，两文件10项全部通过；实际Store覆盖临时捕获、取消、已保存图案切换、桶模式保留和恢复配置中旧图案清理；条件测试覆盖铅笔、桶、渐变、无图案及临时捕获。它们是旧行为证据，不代替原生生产入口检查。

来源1106文件及快照、架构670源码／291目标、Editor边界和diff检查通过。没有改变绘制外观、布局、版本或发布，无新图像／物理输入／多DPI／长期验收，没有删除用户数据。此模块的上述取消／退出接线与完整笔刷回归收拢，上轮相关失败已闭环；整体功能迁移仍INCOMPLETE。
