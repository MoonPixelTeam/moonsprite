# 新历史记录的语言捕获（2026-11-24）

旧版 `workspace-commands-layer-creation.ts` 等命令在提交前调用 `translateCurrent`，HistoryStack保存已产生的标签。原生公共pushEdit此前固定保存中文，本轮在相同入栈边界接入当前语言目录中的已登记原生标签；已有记录不重译。

核心只依赖线程局部文字转换接口，界面提供实际目录查询，析构按owner解除；未引入UI头或文档回调依赖。线程未注册时保留原文，核心测试和后台线程不会隐式访问UI。脚本层／栅格批次以RAII字面模式保留脚本显式标签；脚本组合最终标签本来直接保存，保持不变。未知标签保留原文，不猜测归属。

唯一正式Release构建成功。历史核心0.02秒（总0.08秒）、完整history-panel7.1169311秒通过；重新链接的lua-script-invocation8.73秒（总8.79秒）通过。首次包含顺序触发架构检查失败后已修正，未绕过门禁。

通过computer-use技能在正式程序将语言改为英语，点击新建图层，实际历史显示New Layer；Undo后记录仍保留，恢复简体中文后该旧记录仍为英文。截图 `native/build/history-label-english-live.png`。验证图层已撤销，界面语言已恢复；未保存工程文件，保留当前窗口和历史。

静态字面量抽查在73种捕获标签中发现23种不在既有canonical目录，详见 `native/build/history-label-static-audit.json`；该抽查不涵盖计算标签。后台线程没有注册UI转换器时也保留原文。以上边界明确未宣称全命令历史标签完成，后续需逐项对照旧版处理。来源1177文件及快照、diff通过，整体INCOMPLETE。
