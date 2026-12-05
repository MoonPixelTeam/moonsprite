# 快捷指令栏配置／会话行为核对（2026-11-25）

## 真实状态与事件

实际来源：QuickCommandBar.tsx 的 visuallyExpanded、toggleExpanded、runForDocument、拖动状态机与 onBarChange；file-preferences.ts 的 parseQuickCommandBars／parseQuickCommandPreferences 及配置保存；EditorCanvasHost.tsx 的每画布挂载。旧 QuickCommandBar 从全局 preferences.quickCommandBars 读取位置与展开，修改后保存偏好并广播 preferences-changed。活动工程展开，非活动画布只显示折叠按钮；点击非活动按钮先 setActive(documentId)，再强制 expanded=true。原生已有 PaneQuickBars／quickBarsConfig 依照同一分工实现，不改成每工程独立保存。

上一轮仅看到 types-view.ts 与 workspace-session.ts 的同名初始字段，误判为实际事件遗漏。仓库搜索及真实写入链证明快捷栏没有修改这些 view 字段；workspace-extension-events 仅比较 session.view，不能凭偏好变化补发 view.changed。同一旧源码脚本直接执行三个toggleExpanded分支，确认活动工程取反、非活动工程先激活再强制展开，位置及旧view初值不变（quick-command-state-oracle-capture.log）。现已纠正事件模块、总迁移表、扩展需求及来源记录；实际原生检查补充快捷栏操作不得产生 workspace 差量事件的断言。

## 迁移差异与修正

旧 normalizeQuickCommandBar 接受 typeof object 的数组候选，视作没有普通字段的对象；原生此前只接收JSON object，跳过数组导致后续索引、默认身份和名称位置改变。现数组沿用空对象字段读取，其余拒绝、原始输入索引和四个有效栏目上限保持。

旧ID与名称是UTF-16字符串，名称trim后slice(0,32)可能截断辅助平面字符。原生先前把ID转普通UTF8去重，并用普通UTF8序列化JSON，导致不同孤立代理ID混同、名称值保存后改变。现只把栏目的身份改为u16string（命令ID仍为原来的固定ASCII集合），原有名称继续u16string，JSON使用已有javascriptJsonUtf8保存。保留原字符串身份／空白、名称32单元上限、严格true、位置限幅、重复ID处理、默认补齐碰撞与三代默认组升级，不更改界面布局、素材或拖动算法。

## 验证

已有 make-quick-command-fixtures.cjs 继续执行未改的真实旧偏好函数；新增7个有针对性的数组、孤立代理ID、32单元截断及默认身份碰撞输入，共119栏配置、6命令配置和32拖排场景。原测试新增与原始旧JSON的ID／名称逐UTF16比较，避免两边共用原生解析器掩盖错误。修正前第12号数组夹具真实失败（quick-command-state-before-result.log）；修正后全部通过（quick-command-state-fixed-result.log）。旧QuickCommandBar.edit.test.tsx三项实际测试7.84秒通过，覆盖单元格删除及Undo、既有编辑命令／右键填充和隐藏配置。

唯一正式Release构建成功（quick-command-state-final-build.log）；默认2×同一程序 quick-command-check 12.385秒、multi-document-check --document-panes-only 5.471秒均exit0（quick-command-state-final-native-result.json）。前者含原配置切换、命令／状态、拖动／收展／设置及现有组合检查和新增无workspace差量事件断言；后者实际鼠标按下／松开非活动pane按钮，确认归属工程激活且展开。来源1217文件及证据快照、架构723源文件／302目标和差异检查通过；strict因其它已知迁移缺口保持1。自动验证与图像验收分开；布局／素材未修改，未新增实际显示器／物理输入或1×图像验收。整体仍INCOMPLETE，无发布／版本变更／外部工程／preview或用户数据删除。
