# 保存格式兼容确认窗口（2026-11-24）

来源为实际 workspace-commands-document-io.ts 的 onProjectSaveRequested/onSaveCompatibility 和 file.save.* locale。projectPreferred仅提供另存工程／取消；兼容性选择提供另存工程／仍保存所选格式／取消。原生确认结果0／1／2、Escape取消、保存批准失效与真实编码链路保持。Enter此前无条件选择工程是原生差异，由下文键盘修正记录取代。

本轮改为真实九语言标题、说明、按原顺序列出的十类损失说明和按钮，修正原中文循环节／录像／禁用帧说明与现有旧版原文差异。原生所有普通图片、ASE和PSD调用均传入当前语言。

使用原PixelDialog、PixelButton、PixelScrollBar及原close图标。说明按文字测宽换行，窗口限制到显示工作范围内，长内容用滚动条访问；按钮保留原顺序，按可用宽度自动换行排列，单按钮的长标题也换行。没有变更格式判定、资源损失策略、默认选择或保存文件语义。

既有完整ASE保存生命周期检查增加九语言×2种窗口×3种取消入口共54次真实窗口，覆盖标题／全部损失内容、按钮范围与文字行高、滚动、取消／标题关闭／Escape以及文档隔离；原确认分支、修改后重新确认、真实文件保存重开继续保留。最终唯一正式Release构建exit0；完整 --aseprite-save-check7.695秒、--native-save-check18.158秒均exit0，54次九语言真实窗口取消及原格式审批、真实保存／重开／失败重试检查通过。两张本轮实际2×截图 save-format-compatibility.bmp 与 save-project-preferred.bmp 已查看，中文说明与动作完整，无重叠。俄文字符缺失仍由字体待决项单独登记；不把文本布局检查冒充全语言视觉通过。来源1171／快照及diff通过，strict因全软件其它缺口仍exit1。

用户未决定的参考图库／画布参考图额外丢失警告和字体缺字问题不在本轮擅自改动；整体迁移仍INCOMPLETE。


## 后续：焦点按钮的键盘选择

核对实际App.tsx的workspace.dialog按钮：每个按钮通过自身点击提交选择，没有全局Enter覆盖。原生弹窗此前拦截Enter并固定选择工程，即使用户已聚焦其它操作也会绕过它。现移除此拦截，保留Escape取消，Enter／小键盘Enter／空格交给已有LAF Button的按下／抬起状态机。新增2类窗口的15组焦点按钮／按键组合，先检查弹窗过滤器不消费按键，再走真实按钮消息；最终唯一正式Release构建exit0；完整 --aseprite-save-check8.112秒exit0，新增15组焦点按键组合以及原九语言54次取消、格式审批和实际保存重开均通过。本轮不改窗口绘制，无新增截图。来源1171／快照和diff通过，strict仍因其它迁移缺口保持失败。
