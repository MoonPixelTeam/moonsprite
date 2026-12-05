# 工具栏分组记忆迁移（2026-11-26）

旧版依据：EditorToolRail.tsx::loadGroupMemory 与 actual effect；tool-rail-preferences.ts 的 DEFAULT_TOOL_RAIL / groupPrimaryTool；ToolRailSlots.tsx 的 active覆盖、不可用回退与单击/长按/右键/F4行为。

独立承接 moonsprite.tool-rail.group-memory，缺失/非法/非对象记录回退 moonsprite.tool-rail.brush-tool；有效空对象清空回退，合法group键与工具ID独立过滤，跨组ID保留但不作为不匹配组的主工具。原生接收文件tool-rail-memory-v1.txt，已有原生文件优先，损坏原生文件保留并阻止自动覆盖。无关溢出JSON数字按旧版被忽略，不导致有效字符串组丢失。

运行时跨文档共享记忆。永久实际工具变化才持久化；临时快捷工具只覆盖显示。图标、状态提示和单击激活共同使用组内主工具，工具不可用时按旧版取第一个可用成员。原有子类型记忆继续用于工具参数，不再替代工具栏独立存储。图标继续复用旧素材与已生成的旧版shortcut目录。

原生组按钮单击激活主工具，长按/右键/方向下/F4展开，普通单击不展开。按钮复用既有原生PixelButton及工具命令处理，旧command按钮继续保留供既有动作调用但不另行显示；飞出组和主按钮走同一激活入口。已取消的自定义工具栏编辑器未恢复。

后台验证：旧版非法JSON/空对象/跨组过滤/临时覆盖/不可用回退/版本存储拒绝，以及真实压缩LevelDB组合导入通过。正式Release构建通过；隔离AppData无窗口CLI首次28条、重复0条，四组独立记忆、原生工具栏修改、旧数据库SHA保留。证据build/tool-rail-memory-cli-result.json；最终构建后复核记于下文。

桌面操作按用户要求停止，实际指针/焦点/长按/窗口交互仍未验收。此模块完成源码与后台承接，不代表整体迁移完成。

最终复核：build/tool-rail-memory-final-build.log构建退出0，新增溢出数字回归通过。更新后的正式exe隔离CLI首次28、重复0再次通过；SHA256 10BCFE75CB57EBE6783CCBF319A883D901591CF888CCB9E1012C8B77E14C2296。来源1265文件与架构748源码/309目标检查通过。
