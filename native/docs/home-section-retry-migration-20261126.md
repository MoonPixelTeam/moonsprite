# 工作区栏目读取失败重试入口

依据 `legacy/src/renderer/src/components/HomeWorkspace.tsx` 的 `!loading && loadError` 错误区域：本地化 readSectionFailed 标题、底层详细错误及 quiet-button `home.retry`，点击调用loadSection(activeSection)。原生已有失败标题和详细信息、顶部刷新工具，但没有错误区域的显式重试入口。

本轮沿用原有原生PixelButton补回重试：栏目读取失败且没有可显示卡片时出现，直接调用现有loadHomeSection和refresh；读取中、成功后、离开首页时隐藏。没有建立第二套目录读取/取消/代次逻辑。按钮使用现有实际旧版home.retry九语言；详细系统错误继续沿用旧版底层行为，没有自行翻译或丢弃。错误文字裁切区预留按钮区域，避免长错误覆盖按钮。图标要求不涉及新增素材：旧版该入口为文字按钮。

当前语言生成器输出中home.retry九语言均存在且非空，结果 `native/build/home-section-retry-languages.json`；来源覆盖1233文件与来源快照通过，架构边界728源码通过。唯一正式Release构建退出0，SHA-256：`d6cce0d3032eb3ff8f50b120bb004da961898a34f25bc5bfd866b8f0bb963feb`；日志 `native/build/home-section-retry-build.log`。

现有正式home-section诊断新增实际缺失文件夹错误后按钮可见、九语言caption、使测试目录可用后Click重试同目录及成功隐藏的检查。本轮用户继续要求停止桌面，因此这些控件检查只编译、不执行，不声称按钮布局、鼠标/键盘激活、错误重试或九语言实际呈现运行通过。没有用无关模型测试替代这条GUI验收。

只修改后台源码及正式构建，没有启动程序、扫描用户目录或访问旧数据。旧数据承接选择仍待答；本修正独立于该决定。整体迁移仍未完成。
