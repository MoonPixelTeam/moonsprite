# 工具栏普通／大号图标模块（2026-11-22）

实际legacy来源为ui-scale.ts的applyToolIconScale、file-preferences.ts的1／2解析及默认1、editor-tools.tsx的NORMAL_EDITOR_TOOL_ICON_BY_SOURCE与activeToolPresentation、tool-rail-preferences.ts目标，以及ToolRailSlots.tsx的主栏快捷键标记和分组行。构建前脚本执行实际TS映射／呈现函数生成29组图案对应关系与29个快捷键ID，不手写替代映射；仅把未用于导出数据的多语言文案对象置空，工具与参数选择逻辑仍执行原函数。

使用原有import-legacy-tool-icons.py精确转换原SVG到独立assets/tool-icons/large，SVG原件字节不变，PNG按原16／32像素网格保留alpha，disabled继续沿用已有0.4状态转换。现有Skin单色图标着色和缓存继续使用；大号使用原SVG图案，不放大小号素材。已在Edge实际渲染全部29个SVG到旧版32px显示尺寸，逐像素比较转换PNG的整数1×／2×结果，alpha全部相等，证据build/tool-icon-size-browser-oracle.json。

原生规格优先：默认小号保持现有15×16像素按钮／11px图案和2×呈现不变；大号使用22×22原生按钮与16逻辑像素／32物理像素图案，承接旧版44px按钮／32px图案。复用原生按钮九宫格、共享外黑边、四边布局、双轴滚动及分组弹出行，不新建布局系统。工具手柄保持原utility图案大小和固定行／列长度，按大号栏宽高适配。其它菜单／时间轴／工具属性等iconGroup控件不受此设置影响。

仅主工具栏大号模式显示现有快捷键的首个绑定，分组弹出行按旧版不显示小标记。继续采用Fusion10px／默认2×，超长自定义绑定裁切在原生按钮内，既有悬停状态提示保留完整绑定；不为徽标引入其它字体或浏览器。大小号选择复用既有偏好草稿／预览／CancelApply和原子文件写入；外部--theme不禁用这一独立尺寸设置。布局重排继续使用已有面板视图中心保持路径，作品、历史、图标原件及导出数据不改变。

现有偏好核心目标扩充默认／合法值／非法值／存储往返；唯一正式程序新增--tool-icon-size-check，检查实际设置、实时预览／取消／应用／存储、两种尺寸四方向及分组、控件复用、大号滚动末项、快捷键完整解释、29组原图在原生32px渲染的alpha及非工具组图标／作品隔离。无新增测试目标或全量回归。

状态：本模块功能迁移及定向验证已收拢，整体迁移仍INCOMPLETE。

唯一正式Release构建成功（build/tool-icon-size-module-build.log），editor-preferences-tests实际退出0。正式--tool-icon-size-check默认皮肤及显式--theme Release/assets/themes/moonsprite-dark/theme.xml均实际退出0，覆盖上述真实设置／预览取消应用／持久化、两尺寸四边布局／分组／末项可达、控件复用、29组最终32px原图alpha、快捷键与其它控件／作品／历史隔离。build/Release/tool-icon-size-owned/passed.txt保留结果。

关联--workspace-check --named-workspace-only及--preferences-catalog-check实际退出均0，分别保留既有手柄拖动／四边中心保持／命名布局及全部设置页检查。已查看实际原生交换前最终合成的normal.bmp与large.bmp；默认小号外观保持，大号显示原素材细节及快捷键，其他图标组保持原尺寸。多字符快捷键受原生按钮边界裁切，完整绑定由悬停状态解释；这是固定10px字体下明确记录的呈现适配，不宣称与旧CSS小字逐像素等价。

来源覆盖1106文件及证据快照通过，架构670源码／291目标、Editor边界与diff检查通过。许可证核对legacy/LICENSE第2(b)(c)允许源码修改及内部开发编译运行；原图案按当前MoonSprite Source-Available License 1.0处理，不标为MIT；第三方字体与UI仍遵循各自许可。本轮不产生分发授权或发布包。

无新测试目标、全量回归、版本修改、发布或用户数据清理。物理输入、多显示器DPI、驱动与长期替换验收继续保留。
