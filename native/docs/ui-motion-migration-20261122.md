# 界面动画原生迁移（进行中，2026-11-22）

> 当前状态（2026-11-22，第十五阶段后续复核）：四档设置已启用并通过实际启动、预览/取消/应用及持久化验证，唯一正式 Release 已构建成功。下文按时间保留的“设置禁用”“构建中”和旧 session 仅为历史过程，不能作为当前状态。模块仍未完成，当前待办以文末清单为准。


状态：**模块尚未完成**。最新第十五阶段已在源码接通general.uiMotionLevel.Select，正式构建和运行验收仍进行；此前阶段该项继续不可用。不能把下述公共消费者接入解释为四档界面动画已全部迁移。本模块继续追踪，不另开零散需求替代。

## 已核对的旧版语义

来源为styles.css实际`:root[data-ui-motion]`、file-preferences.ts默认/解析/存储、HomeWorkspace.tsx与EditorCanvasHost.tsx。Off/Subtle/Normal/Full的fast/normal/panel/home-banner时长分别为0/0/0/0、20/40/0/180、40/80/80/260、60/120/120/360ms；默认Subtle。时间不随整体界面倍率改变。linear、ease-in-out、ease-out和cubic-bezier(.2,.8,.2,1)按CSS使用位置分别保留。动画关闭不关闭作品播放、录制、输入或快捷键，不能把设备、工作区和内容状态改成延迟提交。

## 本轮实际接入

- 新native_ui_motion.h统一原CSS时长、曲线反求、连续重定向和CSS反向缩短时长；既有KeyDisplay的24次ease-out反求提取为共用实现，原key-display语义测试保持通过。
- 新native_ui_motion_widgets.h复用现有原生Skia saveLayer方式，按控件生命周期拥有Value、16ms临时Timer、材质权重及位置/透明度标量。多状态材质用加法预乘组混合，不读取屏幕、不缓存整窗或像素作品、不复制输入状态机。直接绘制的文字、光标、数值和命中仍即时更新。Timer结束仍安排最终重绘，销毁控件时由Timer/Property释放。
- 共用文字/图标按钮状态材质、菜单状态、数值/文字输入外框、下拉外框、开关材质已接通；开关采用现有完整on/off原生材质过渡，原CSS独立滑块移动尚未等价，不当作已关闭缺口。
- 快捷指令栏悬浮透明度按normal时长，按钮材质/按下图标1px偏移按fast时长，展开长度按panel曲线接通原布局。原有执行、拖动、按下/释放及命中逻辑保留；本段为首批接线状态；actions局部透明度、退出内容与折叠命中的后续实际验证见下方第二阶段。
- 横幅保留原轮播8秒、随机目录、扫描/缩略图队列、作品/作者操作及独立输入控件。每项保留自身opacity并按原DOM顺序source-over绘制，快速切换连续反向；上部图像/底部信息/分页一并属于本项透明度组。悬浮渐变、标题、作者和分页透明度使用fast线性时序，立即把操作目标交给当前活动项。UI Timer16ms仅在首页活动时运行；原32ms扫描结果轮询同属此Timer，动画需要额外帧调度，不改变扫描后台任务。
- 按键显示已接全局Off时opacity1/无平移的实际CSS分支，启用态使用原有life/expiry逻辑。全局设置尚未开放，因此正式默认仍Subtle。

## 已执行验证

唯一正式Release及既有key-display-tests构建通过（build/ui-motion-controls-build.log）；实际--home-banner-check、--quick-command-check、--key-display-check、--preferences-catalog-check退出均0，既有key-display核心检查通过（build/ui-motion-controls-runtime.json）。没有无关全量回归或新增可执行测试目标。

随后只补横幅绘制证据；唯一正式Release最新构建退出0（build/ui-motion-render-build.log），最新实际--home-banner-check退出0。四档横幅时长端点、ease-in-out中点、快速反向连续性/最终收敛、Off即时生效、原生活动目标及原完整横幅作品/输入/失败检查通过。用同一生产paintAt路径输出起始/中间/结束离屏帧，原不透明图片的中点组合alpha为191±1（两个半透明CSS项目按顺序叠加），首尾255；已查看三帧组合图。图像是限定横幅绘制验证，不冒充整窗实际交换前截图。证据在build/Release/home-banner-test-owned-1795318629288/motion-frames。

来源1127文件及快照、架构680源码/291目标、Editor边界和diff检查通过；strict仍退出1，allLegacyAligned保持false。没有版本、发布、用户数据清理或外部工程。

## 第二阶段：完整UI组、退场与清理

继续同一模块，补齐以下原生承接：

- 材质多状态过渡改为从当前合成权重整体出发。原来每项独立反向缩短在三状态连续切换时可能让权重合计小于1；实际Skia红/蓝/绿重定向检查验证alpha始终254–255、中间混色和最终目标正确，避免短暂透明。
- 全局策略和主题样式变更同步清空存活控件的过渡与Timer、重排最终快捷栏几何。Weak注册只弱持有状态，并定期移除过期项；正常销毁释放回调。主题控制器在新材质/颜色替换后调用同一清理入口，避免跨旧新主题的延续过渡。
- 原生Skin非图标材质的opacity参数现在按整组执行，保留原切片与形状。快捷栏框体、图标、动作及按下内容先绘制到**仅栏自身尺寸**的UI合成缓存，再统一应用父级透明度；不分别叠加而造成发深。缓存以状态、几何、主题代次和活动动画帧为键；不缓存作品或整窗截图。透明父背景重绘沿原MIT UI机制，独立子项重绘复用完整组，避免alpha累积。
- actions按原fast时长淡出、panel曲线移动/收缩，四边对应横向/纵向位移，部分格按父区域裁切；收起即禁止动作执行和捕获，保留退出图像直到透明度结束。拖动期间栏透明度立即全显；按下图标保持原100ms释放反馈。
- 新native_ui_motion_layers.h复用MIT UI的UILayer/Display/Widget/Window。CMake按既有Display/Tooltip适配模式生成有固定源码锚点检查的Widget绘制目标与Window开启/关闭/析构适配；依赖原文件只读。普通/可缩放Window以panel时长、原生菜单/TipWindow以fast时长按ease-out淡入，背景与所有原生子控件共用一个目标和一个alpha。仅Normal/Full分配临时图层，Subtle/Off保留直接绘制路径。
- 同一适配器给Editor内原有兄弟控件弹窗提供入场组，精确复用modalSurface及modalControl归属，Preferences/Saving按原CSS排除；动画期间背景控件不再向主图层补画一个不透明弹窗。没有按内容矩形猜测控件归属。只切换绘制目标，不延迟内容、输入、命中或作品事务。
- 临时图层按既有绝对显示坐标分配原生目标并只合成自身窗口/弹窗区域；渲染目标不是屏幕截取。结束将自身最终UI区域接回原UI后备层并释放；关闭取消直接移除，样式/Off清理即时完成。嵌套层保留显示顺序，子层完成时等待更早的入场层解除后才回接。

### 本阶段证据

唯一正式Release已构建通过。实际quick-command专项增加了真实前景Window淡入、子控件共用UI图层、结束与关闭清理；真实ImageResize兄弟弹窗也覆盖同一组绘制、精确归属及Cancel、作品身份/像素/历史/修订不变。原全套quick-command的执行、设置、拖动排序、滚动、复制/粘贴与事务断言继续保留。

独立LOCALAPPDATA/APPDATA并以原编码器同样LF头分别加载100%/200%：最新1×/2×实际--quick-command-check均退出0（build/ui-motion-group-scale-validation.json）。包含三状态合成、主题清理/Off即时选材质、快捷栏20%父级alpha=51±1、实际Full收起/展开、淡出期间动作不执行/不捕获、最终原生几何恢复、Window/兄弟弹窗入场、设置拖动与作品隔离。

第一轮新建1×profile失败于旧拖动夹具：目标y581超出实际视口376..567。原处理器正确拒绝视口外拖动；夹具此前假设两行都可见。按实际设置滚动把源/目标两行滚入视口后发送原同一拖动，原排序/释放/滚动/Cancel断言全部保留并在1×/2×通过，没有改变产品拖动逻辑或放宽断言。

home-banner、preferences-catalog和正确的theme-preferences实际检查通过；既有key-display核心检查通过。一次误用不存在的--runtime-theme-check启动了由本任务创建的隐藏普通实例，已只向其PID11908的窗口发送正常WM_CLOSE关闭，不计入诊断通过；结果清单已排除该项，并按源码正确参数重跑通过。没有结束用户实例或清理数据。

最新唯一正式构建/最终检查记录继续在迁移总表补充。来源覆盖1128文件及快照、架构681源码/291目标、Editor边界已通过；strict整体保持INCOMPLETE。没有全量测试、新测试可执行目标、版本或发布。

## 第三阶段：停靠预览与工作区几何（同一模块继续）

文档停靠预览按实际document-pane-dock-preview.ts和CSS接通四方向：固定pane外部尺寸，内层grid按clamp(18px,5%,56px)预留，并分别绘制底层::before格与居中scaleX/scaleY覆盖层。完整边框/内侧线一同缩放，复用当前主题raised-surface/border/surface颜色，不再用固定蓝色代替。UI Tick统一发布物理content/gridBand/band，绘制、命中、滚动条及原有每文档视图中心补偿读取同一份几何；方向改变重启内层动画，轴改变重启覆盖层。离开目标、释放、取消、主题与Off清理保留原布局和作品事务；几何未变化不重复重排控件。

唯一正式Release构建成功（build/ui-motion-dock-composition-build.log）。独立profile 1×/2×实际document-panes-only及quick-command均退出0（build/ui-motion-dock-validation.json），包含原整套分屏、跨视图取色、非活动平移/滚动条/快捷栏、分隔条、浮动/归还、重复视图断言，以及新增四方向起点/最终格、真实Timer收敛、边带不接收画布命中、清理与作品/历史隔离。四方向生产覆盖层绘制图已查看；它们是限定预览绘制证据，不冒充完整合成截图。

专项首次1×失败来自旧取色夹具沿用zoom×uiScale；按既有canvasBackingScale修正，原始半透明像素断言保留。2×随后在非活动平移与分隔条失败：同步的各pane快捷栏会遮挡几何中心，原生frontWidgetAt正确拒绝该点（平移captured=0/owned=0，活动文档未变）。夹具先通过实际frontWidgetAt选择无遮挡画布/分隔条位置，再执行原手势；没有绕过命中规则或放宽事务/捕获断言，最终1×/2×全链路通过。

栏目/工作区布局正在接入：既有Layout/Model继续计算目标，原CSS panel曲线驱动公开布局字段及14栏目/画布矩形。默认Subtle/Off不新增状态；窗口缩放和活动拖动即时更新，换组栏目重置位置而非横穿工作区。Editor独立layout回调不覆盖弹窗policyUpdate，既有每pane中心补偿计入主视图剩余位移，避免双重移动。首轮真实专项的起点断言失败；核对发现普通栏目开关走refresh(Layout)而不触发Resize，原接线缺少这条发布入口。同时把定时UI帧固定为单一采样时刻，重复普通布局保持上一公开值。现已接通现有refresh布局边界，并在Off/Subtle投影最终几何后移除专用属性/标量/回调，避免默认路径增加长期布局负担。原起点断言未放宽。

最新唯一正式Release构建成功（build/ui-motion-workspace-refresh-build.log）。独立profile 1×/2×实际quick-command、document-panes-only全部退出0（build/ui-motion-workspace-validation.json）。新增专项对默认时间轴栏目开关执行真实Timer过渡，验证原起点、增长方向、原Layout精确最终矩形、共享公开几何、画布中心无双重偏移、Off最终归位与Timer停用、作品像素/历史/修订不变；原快捷栏/弹窗/多视图完整专项也通过。这里只证明所列默认布局场景，不冒充所有自定义分组/浮动/混合DPI组合已验收。其余整组入场和控件仍未完成，全局四档设置继续不可用。

## 第四阶段：命名内容与栏目整组（仍属同一未完成模块）

- EmbeddedEntranceLayer复用原有UILayer扩展为命名组，owner持有、弱注册路由、每名称策略清理回调；不覆盖已有Window、兄弟弹窗或工作区layout回调。默认模态组优先于栏目组，栏目图层按原焦点顺序置于其它原生窗口/弹窗图层下。
- 核对实际类名后确认：PreferencesDialog的普通PreferenceGroup使用preference-settings-group-body，不匹配settings-section-body入场规则。没有给所有首选项分类额外加动画。已接通实际TabletInputSettings的试笔canvas/遥测/Clear整组，标题、导航、页脚不参与。原native控件身份选目标，滚动视口裁切；空/视口外挂载消耗入口token，不因随后滚入重播。命名内容构建和1×/2×实际quick-command已通过（ui-motion-named-content-build.log / ui-motion-named-content-validation.json）。其它真实settings-section-body（循环节、精灵表、组件示例等）仍需接入，尤其Window内嵌套组不能按已完成统计。
- 栏目复用WorkspacePanels::renderDock的keyed inspector/bottom panel及floating panel语义和native既有groupOf/widgetColumn归属。活动组内容、共享tab标题和色板轮廓控件共用原生目标。原paintPanelBackdrops、paintTimelineGrid和既有timeline缓存绘制只把相关原始背板UI区域划给该目标；离屏缓存保留原目标，没有复制屏幕/作品或新增缓存。使用已锁定Skia的现成device clip region API保留遮挡空洞、矩阵与Graphics绝对偏移。浮动栏目不清空下方画布；最终提交同样遵守浮动工程、模态及原生窗口遮挡。基础栏目构建及1×/2×实际quick-command已通过（ui-motion-column-groups-build.log / ui-motion-column-groups-validation.json），含同目标归属、背景不在背板全显、Timer释放、Off及作品隔离；不冒充整个嵌套动画已等价。
- 后续核对发现原MIT Widget会从父绘制区扣除全部可见子控件，透明父/兄弟重绘也默认共用一个传入目标。活动淡入必须保留下面场景，并把重绘分别送入每个原生owner目标；已通过有源码锚点保护的CMake生成适配接线，依赖源码不改，显式离屏绘制不改。native栏目的自有遮挡同样不提前扣除尚在组层绘制的前景栏目。
- 活动浮动拖动/缩放查询绕过已发布过渡几何，直接复用确定性的原布局模型；结束立即投影最终几何。活动组用原Surface::scrollTo移动自身UI目标；由于此时原背板存的是下面场景，这一短暂区间沿原有重绘回退而不是背板blit，结束后保留既有快路径。新增真实浮动拖动和最终几何断言，以及最终UI合成fractional alpha像素检查。透明控件在原父/兄弟重绘前清除自身旧像素，然后仍沿原遍历分别绘入每个owner的UI目标，避免缩短遥测/标签后留下旧字形；同组兄弟/色板轮廓的背景按原有重绘顺序重建。首个underlay构建因新增断言使用panels::Rect没有提供的!=而失败，已改用原==判断，未改产品Rect语义或放宽断言。

最新唯一正式Release构建成功（build/ui-motion-group-replay-final-build.log）。独立profile 1×/2×实际quick-command及document-panes-only全部退出0（build/ui-motion-group-replay-validation.json）。实际交换前完成UI缓冲的中间帧像素符合整组源RGBA与背板的alpha混合（RGB各通道误差≤2）；覆盖同组背景/子控件目标、背板未提前全显、Timer结束/Off、试笔命名内容、原生Window/兄弟弹窗以及原全套多视图操作和作品隔离。

新增浮动夹具最初失败的诊断为gesture=0/active=0/pending=0，模型x120→134、blits0→0，只有被观察控件坐标不动。核对layoutPalette发现旧primaryRole本就隐藏，原快路径正确跳过隐藏控件；改用实际可见的paletteLock后保留原位移/目标/不blit/结束精确几何断言，1×/2×通过。没有强行移动隐藏控件、放宽断言或改作品事务。

这些证据仍不能证明工作区/停靠栈祖先与子组的完整嵌套透明度等价，也不包括其余settings-section-body、首页/状态及独立滑块等未接入消费者。因此模块未完成、全局四档设置继续不可用，后续继续本模块。


## 第五阶段：真实嵌套合成与滚动（模块仍未完成）

原CSS父子opacity按完成后的UI组逐层合成。新增CompositionPlane保留每个UILayer的原始绘制目标，在原Display循环前仅为存在活动子组的父层建立临时完成目标；子层按原生顺序合成并跳过平铺循环，父层alpha只应用一次。绘制和透明父/兄弟重放始终回到原始目标；不读取屏幕或作品缓存。子组结束接回当前父目标，父组先结束仅提交自己的原始内容，剩余子组继续作为根层完成；父窗口关闭同步取消后代。显式命名父级支持后续工作区/停靠栈，实际Window内组使用原生所属Window。

实际ComponentLibrary的settings-section示例接通现有开关/复选框body，标题不参与。原生View同尺寸滚动走offsetWidgets而不触发Resize，活动组在绘制/Timer按原控件及视口刷新bounds，不重播入场。原背板在活动组期间保存下面场景，View仅对与活动组相交的滚动采用既有重绘回退，普通滚动快路径保留。所有依赖源码只读，适配由CMake生成。

### 本阶段运行证据与修正

最终唯一正式Release构建成功（build/ui-motion-nested-invalidation-build.log）。1×/2×实际quick-command全部退出0（build/ui-motion-nested-invalidation-validation.json），保留此前全部断言并新增交换前最终UI的两层alpha像素核对、规范子目标、父组先完成后子组继续淡入及关闭中同步清理。最新1×/2×实际component-library-only与document-panes-only共四项退出0（build/ui-motion-nested-consumers-validation.json），沿用40预览、滚动、真实控件/弹窗及原多视图完整专项。不扩大为硬件或全部DPI验收。

此前嵌套夹具默认Window布局移动了子控件但保留旧clip，已显式实现Resize布局并保留延后挂载。修正布局后新诊断发现父源像素不透明但子源像素为0；两个倍率仍因未观测到有效中间帧而失败（build/ui-motion-nested-scroll-validation.json），未放宽像素断言。原因是保留活动组下方背景后父控件的updateRegion包含子区域，原Widget::onInvalidateRegion会从传给子控件的区域中扣去父区域，导致子目标没有收到失效通知。CMake适配仅让活动组子控件接收原始失效region，保留普通reg1路径；修复后上述六项正式运行检查通过。诊断编译及日志保留，不清理数据。

工作区/停靠栈祖先实际消费者、其余settings-section-body、首页/状态内容、控件剩余过渡和四档偏好完整链路仍须继续本模块。全局设置继续不可用，不以嵌套基础设施通过替代模块完成。


## 第六阶段：固定停靠栈与循环节/精灵表内容组（模块仍未完成）

按实际WorkspacePanels::renderDock承接左/右/底部三个固定宿主的stack祖先。祖先保持透明，不重画栏目内容；现有栏目以真实dock/group身份登记父级，原有焦点排序与浮动根层保留。栏目原始背景/子控件目标及规范重放不变，父子通过既有CompositionPlane合成。工作区editor-layout根层仍待接入，不把固定栈完成当作整个工作区完成。

按AnimationLoopSectionDialog的两个实际settings-section-body接入范围（开始/结束及预览条）和播放（有限次数/方向）整组，名称、标题、帧数元信息、总结与页脚保留原父内容。原生标签/预览通过paintContent复用原Graphics偏移、矩阵、精确device clip及目标，只清除相应旧内容像素，避免动态文字残留；父背景不参与子组。精灵表既有布局/来源控件分别接入对应body，保留实际原生扁平布局、预览/页脚及全部输入/导出语义；目前原生没有的output页控件没有伪造，后续功能覆盖仍保留。

### 首次呈现时序与验证

新增检查最初假设栏目重新挂载必然重播其仍存在的宿主，已按旧CSS纠正：宿主以实际home/workspace卸载重挂验证归属，栏目中间像素检查独立于完整布局重建。后续1×实际诊断为mountedParent=1但首个完成帧已a255/parent结束，说明原生构造/首次布局/绘制耗尽了挂载时启动的120ms；2×当轮已通过。没有提高时长或放宽RGB误差。必要原生适配改为在首次完成源绘制并进入Display合成时一次性启动原时长/曲线，对应CSS首次渲染样式帧启动；首次呈现前保持0，Timer不提前当作完成提交。默认Subtle/Off仍走原直绘路径，Off/主题/关闭即时清理保留。

最终唯一正式Release构建成功（build/ui-motion-first-frame-build.log）。最新1×/2×实际quick-command均退出0（build/ui-motion-first-frame-validation.json），包含原窗口真实父子分数alpha像素、真实停靠栈挂载/栏目目标与按存活祖先计算的最终UI混合、Timer/Off/浮动拖动、真实循环节两个body及预览原始像素、精灵表两个body/预览隔离和Cancel/作品历史隔离。没有声称完整停靠栈重建的第一帧必然出现父子同时分数alpha；通用同时分数合成仍由真实Window嵌套夹具证明。最新1×/2×实际document-panes-only及40预览component-library-only四项均退出0（build/ui-motion-stacks-regression-validation.json）。首次遗漏SpriteSheetPreview完整类型的编译失败及早期观察失败日志保留。

工作区根层、画布/首页/状态内容、TabletAssist选择body、控件剩余过渡及四档设置仍继续同一模块；全局设置未开放。没有全量回归、新可执行目标、依赖源码写入、版本/发布或用户数据清理。


## 第七阶段：工作区根层与原生目标尺寸（模块仍未完成）

按实际EditorWorkspaceShell的editor-layout承接工作区根层，普通模式从既有optionsY到状态栏之前，专注模式使用原完整视口；菜单/工程标签/状态栏保持App外层语义。固定dock stack登记为工作区后代，原栏目继续归属各自stack；浮动栏目保持根层，浮动文档及其注册的surface/control、模态控件、全局菜单/标签不纳入工作区。原有显示顺序继续把工作区/固定栈/栏目放在浮动组与原生窗口下，不改变输入、焦点或文档坐标。

根层只在原Editor背板绘制时按精确device clip分流，源仍执行同一onPaint及既有局部/时间轴/画布缓存入口；原背板保留主题纯背景underlay，不截图/复制作品缓存。栏目分流额外认可这个确切父目标，在父源的栏目区域清为透明，避免父源已有一个不透明栏目再叠子组。显式离屏目标不变。可见区域保留原生不透明浮动栏目/文档/模态/其它窗口空洞；活动淡入浮动栏目上方仍保留工作区underlay。专注模式按原paintDocumentPanes分支不保留已隐藏浮动文档的孔洞。

活动Embedded源在现有sync/tick/根层绘制入口核对Display背板尺寸，必要时按原makeRgbaSurface路径更新目标并失效重绘。根层/结构stack没有可见子控件时也不再依赖surfaceFor才能更新尺寸。没有改布局模型/几何发布或窗口缩放操作；物理显示器DPI与真实硬件窗口组合仍保留验收。

### 本阶段证据

初次正式Release构建及1×/2×实际quick-command已通过（build/ui-motion-workspace-root-build.log / ui-motion-workspace-root-validation.json）。随后补齐原生目标尺寸和专注模式；最终唯一正式Release构建成功（build/ui-motion-workspace-root-resize-build.log）。最新独立profile 1×/2×实际quick-command、document-panes-only和40预览component-library-only六项全部退出0（build/ui-motion-workspace-root-final-validation.json）。

实际quick-command保留原分数alpha像素检查，按当帧存活的完整祖先链验证最终UI像素（原RGB误差≤2不变），新增真实workspace→stack→column归属、画布滚动条在根层而菜单/新建标签在根层外、浮动栏目不成为根层后代，以及专注模式完整clip/源尺寸断言。原Window嵌套/完成顺序/关闭、内容组/Cancel、浮动拖动与布局投影、作品像素/历史/修订隔离保留。原多视图及实际原生组件库全套定向检查同时通过；不冒充所有自定义浮动/混合DPI/物理输入长期验收。无新增测试目标、全量回归、依赖源码修改、素材/布局重设计、版本/发布或用户数据清理。

后续继续同一模块：画布pane自身入场、首页/状态内容、TabletAssist选择body、控件剩余动画和四档偏好完整链路。工作区根层不再作为未接入登记，全局动画设置仍不可用。


## 第八阶段：触控辅助栏条件选区内容组（模块仍未完成）

按实际TabletAssistBar的settings-section-body tablet-selection-controls承接选区摘要、选择/移动模式、变换、重复方向按钮/步长提示与取消选区。标题、笔刷、修饰键、视图、页脚和反馈不参与；原有布局、动作、长按重复和输入保持原实现。原生Body自绘标签沿既有paintContent绘入同一源，裁切沿原滚动视口；初始宽高尚未有效时不提前消耗挂载。有效视口中的offscreen入口策略沿用现有Embedded语义；快速离开/返回可见区的完整CSS时序等价仍留在模块组合验收，不作新增完成保证。

原生子控件owner继承其实际祖先注册组，支持浮动栏目与固定工作区栈两种归属。父入场层结束后，逻辑栏目已有的visible回调仍控制子内容裁切；最深匹配的空区域明确保留，同深度可见实例优先，全部遮住时不回退到整块fallback。相同几何/token的sync也更新clip，Display最终合成前再应用当前动态clip，覆盖原生窗口从淡入变为不透明前景后的时序。已核对MIT UILayer::setClipRegion为普通Region赋值；prepare回调只更新clip，不在map遍历中创建/释放plane。隐藏清挂载token、Off清token、主题仅完成当前过渡而不重播，现有Timer/弱生命周期复用。

Body::onPaint、syncSelectionMotion与onVisible实现在现有editor_tablet.cpp，公共tablet_assist_panel.h只保留既有类声明/布局与必要状态，不引入合成器头依赖。首次构建因确认公共头扩大编译范围而有意停止本任务拥有的构建树，验证后才改源；随后完整正式构建退出0，后续裁切修正仅重编相关单元。没有删除缓存、依赖源或用户数据。

### 本阶段运行与静态证据

完整唯一正式Release构建成功（build/ui-motion-tablet-body-implementation-build.log），初次1×/2×实际tablet-assist均退出0（build/ui-motion-tablet-body-initial-validation.json）。最终唯一正式Release增量构建成功（build/ui-motion-tablet-occlusion-build.log）。工具执行环境重连后，原session75469明确返回exit0、日志确认正式exe成功产出，未因观察中断重启构建。

最新独立profile 1×/2×实际tablet-assist、quick-command、document-panes-only及40预览component-library-only八项全部退出0（build/ui-motion-tablet-occlusion-validation.json）。触控辅助栏专项保留原工具/笔刷/撤销/重复微调/失焦/触控断言，并验证实际滚动视口内命名组的控件归属、原始源像素、存在活动父组时的原生父层关系、Off释放和作品/历史隔离。新增实际首选项窗口完全覆盖真实浮动触控栏的场景，在父层已释放时仍得到空裁切；Cancel后还原原位置且作品/历史不变。共享专项保留真实嵌套像素、父子生命周期、工作区与停靠栈、浮动/分屏和组件库检查，没有放宽RGB误差或增加测试可执行目标。

来源1128文件/证据快照及diff检查单独登记；strict继续因全局缺口失败，不作为运行验证代替。上述证据不宣称硬件、多显示器/DPI、长期使用或全模块完成；本轮没有新增人工截图验收、全量回归、发布/版本修改或用户数据清理。全局动画设置继续不可用。


## 第九阶段：分屏与浮动画布容器入场（模块仍未完成）

按EditorCanvasHost实际分屏leaf与FloatingDocumentWindow的document-pane-canvas接入，普通document-tab-stage不额外加动画。以文档身份登记命名组，以真实不可变节点祖先路径/浮动容器身份识别挂载；比例/几何更新不重播，移到新的父容器会挂载。dock-preview选择器生效时排除普通入场，预览结束重新承接普通选择器。根层关系为固定pane→workspace，浮动画布保持portal根层；原生浮动frame/header及分屏header/divider不进入canvas组。

现有document-controls身份及活动滚动条随画布源绘制，滚动条交角复用原paintScrollbarCorner进入同一目标。CanvasRenderer缓存、非活动session临时绑定/交换及明暗设置保持原生产路径；paintContent只改变规范UI目标，不截图作品/整窗、不新建文档绘制模型。显式离屏绘制及默认已结束路径保留。关闭文档清除命名属性/策略回调与过期弱注册，避免文档次数增长造成无效来源记录累积。

原Editor::clipColumn的几何减法直接提取到native_column_clip.h，源绘制与动画目标可见区共用原group/focus/物理整数矩形和damage拒绝；原smoke逐项全减法oracle保留。仅活动淡入栏目不提前遮掉其下画布，对应原CSS透明父组。浮动画布沿原pinned/floating绘制次序裁切，当前模态与原生Window保持遮挡；返回标签预览中已隐藏的浮动surface不在workspace源留下孔洞。没有修改文档布局/命中/输入/事务。

### 构建与运行证据

初次构建新增Editor smoke诊断遗漏native_ui_motion_layers.h而编译失败，已补局部include，未改产品行为或降低断言。最终唯一正式Release构建成功（build/ui-motion-pane-canvas-final-build.log）。最新独立profile1×/2×实际document-panes-only均退出0（build/ui-motion-pane-canvas-validation.json），包括真实两个分屏源的不透明绘制、原per-document控制器归属、workspace父层、真实Timer释放两个目标、活动session/作品/历史不变，以及浮动画布portal根层、header排除和Off释放。原完整跨pane取色/滚动/平移/分隔条/浮动归还/重复视图断言保留。

共享quick-command（启用原MOONSPRITE_OCCLUSION_REFERENCE全减法对照）、tablet-assist、40预览component-library-only在1×/2×六项均退出0（build/ui-motion-pane-canvas-regression.json）；合计八项相关实际运行通过。来源1129文件/证据快照及diff通过，strict仍因全局缺口失败。上述source像素/归属/释放证明不冒充每个pane的实际分数alpha截图或全部拓扑/混合DPI组合验收；公共嵌套分数像素继续由既有Window与workspace专项覆盖。本轮无新增人工图像检查、全量回归、新测试目标、发布/版本修改或用户数据清理。

首页/状态内容、剩余控件、四档偏好与模块组合验收仍继续。全局动画设置仍未开放，不以这一阶段通过宣布模块完成。


## 第十阶段：真实状态提示入场与首页选择器复核（模块仍未完成）

实际EditorStatusBar.tsx46按state.message内容作为key挂载status-message，CSS normal/full使用normal时长/ease-out，opacity0→1、translateY3px→0。新增native_ui_content_motion.h以原生Property/Value/Timer及现有Skia saveLayer承接；同一消息保持进度，消息变化重新挂载，空消息取消，主题切换即时完成而不重播，Off/Subtle直接显示最终内容。Timer只失效原物理状态文字区域，固定原clip，缩放提示和其它状态布局/输入继续即时更新。原生首页和文档底栏两个实际绘制调用点使用同一owner内容状态。显式displayless离屏绘制保持最终内容，不新增作品或整窗缓存。

### 首页选择器的实际使用纠正

本阶段首次依据CSS规则尝试为首页接整层入场，随后逐项核对当前实际JSX发现HomeWorkspace.tsx1016为aseprite-home、空状态1118–1120为start-screen-state，整个legacy TSX/TS没有home-workspace/home-section/gallery-state消费入口。已在运行验收前撤掉试接首页根层，不把未使用CSS选择器制造成产品动画需求；实际start-screen-news-item（桌面release.version:publishedAt键）仍存在，需要继续迁移其卡片整体入场。旧阶段记录中笼统“首页/空状态”待办以此实际映射为准，不删除真实新闻卡片需求。

### 验证结果

初次build/ui-motion-home-status-build.log编译失败于新增诊断中int与gfx::ColorComponent的std::max类型不一致，已显式转int；未放宽透明度断言。去除无实际选择器的首页根层后，最终唯一正式Release构建成功（build/ui-motion-status-content-build.log）。最新独立profile1×/2×actual quick-command均退出0（build/ui-motion-status-content-validation.json），包含实际Skia内容组绘制中间alpha（误差≤1）、同key保留/不同key重新从0起步、主题与Off无Timer、home往返作品/历史隔离，以及原完整快捷栏/真实嵌套/工作区/栏目/内容组回归。新增诊断为限定绘制目标，不冒充真实底栏交换前截图；translateY生产接线遵循原CSS/Skia矩阵，未宣称已做逐像素位移实机验收。

最新同倍率实际home-banner、home-sections四项退出均0（build/ui-motion-status-home-regression.json），原横幅/栏目完整行为断言保留，合计六项相关运行通过。来源1130文件/快照与diff单独检查，strict仍因剩余缺口失败。未新增测试可执行目标、全量回归、人工图像验收、布局/图标改版、版本/发布或用户数据清理。

新闻卡片、剩余控件、四档偏好与模块组合验收继续，不能以通用内容primitive通过替代所有消费者完成。全局动画设置继续不可用。


## 第十一阶段：真实首页新闻卡片整组入场（模块仍未完成）

按HomeWorkspace.tsx实际桌面start-screen-news-item的release.version:publishedAt挂载身份迁移，不恢复未使用的home-workspace/home-section/gallery-state规则。现有HomeAnnouncementButton背景、标题、日期及摘要共用一个原生源；原点击/滚轮/焦点/短高容器/视口与版本关联全部保留。layoutHome使用实际卡片身份和原视口登记，首页隐藏卸载，滚动/几何更新不重播；视口外初挂载沿现有Embedded token策略，不把后来滚入当作新DOM节点。没有修改公共首页控件头或添加新的UI框架。

Embedded原有sync尾部增加可选Channel与物理slidePixels参数，原消费者默认Panel/0不变。新闻使用Normal/ease-out，初始opacity0/translateY3逻辑像素；位置只作用于UILayer，原widget边界/命中与即时操作不变。原生Display已支持UILayer::position；嵌套composeBeforeFlip同样按子图层位置绘制，避免后代位置在父源flatten时丢失。原始源保持无位移绘制，结束/主题/Off复用既有完成提交与释放。clip涵盖原内容及下延3px并受原视口/模态/原生窗口约束，dirty仍界定为该区域；无屏幕/作品捕获或输入延迟。

### 本阶段验证

唯一正式Release构建成功（build/ui-motion-news-content-build.log）。独立profile1×/2×actual home-announcements均退出0（build/ui-motion-news-content-validation.json），包含真实可见卡片规范源归属、初始3px物理换算、原始背景/文字源像素，以及交换前最终Display缓冲的分数alpha与实际位移源坐标混合（RGB误差≤2）。主题清理释放所有新闻源；原三张历史版本卡片、短/高容器摘要/滚动可达、真实打开对应日志与作品历史隔离断言保留。该项为实际最终UI像素检查，不仅是Value单测；没有新增人工截图验收。

最新同倍率actual quick-command、document-panes-only、home-banner六项全部退出0（build/ui-motion-news-regression.json），保留共享嵌套/生命周期、状态内容、workspace/stack/pane、浮动及横幅全套定向检查；合计八项相关运行通过。新闻场景证明根层的位移合成；原有嵌套检查证明零位移组，尚不宣称所有带位移嵌套组合、真实多DPI硬件/长期使用都已验收。来源1130文件/快照及diff单独通过，strict因全局剩余缺口继续失败。

独立开关滑块、剩余文字/颜色/按下反馈、压力遥测条/首页标签指示条、四档偏好和模块组合验收继续。未开放全局动画设置；无全量回归/新测试可执行目标/版本发布或用户数据清理。


## 第十二阶段：独立开关滑块（模块仍未完成）

按PreferenceToggle/LivePreviewToggle与实际CSS toggle-track i拆开位置/颜色：轨道切换即时，滑块位移Normal/linear，原滑块颜色Fast/linear，快速反向沿共享Value的CSS反向缩短处理。保留原PixelSwitch受控状态、默认值、整行点击、捕获/移出取消、Space释放确认、Enter不切换及一次bool回调。容器/文字/图标布局不改。

原生开关使用用户于2026-10-15确认的18×9素材（switch-component.md及sheet-regions记录原clipboard来源），不是CSS32×16几何。已检查原像素：5×5滑块位于off(2,2)/on(11,2)，原生行程9px。因此保留用户批准尺寸，将CSS独立移动适配为原生9px，不擅改为16px或重画素材。native_switch_motion.h从原位图裁出滑块，遮住的轨道以同一行现有中心轨道像素承接；四个最终RGBA状态可逐像素重建。缓存仅为控件自己的微小派生素材，按源位图身份/主题代次失效，无新图标/字形/外部图案。

轨道与滑块先按原材质合成，再统一应用禁用透明度一次，避免重叠区变深。原位移按逻辑像素取整，保持像素UI；新位置不改变widget/hit布局。Off及displayless离屏路径仍直接绘原完整素材。非18×9外部自定义素材保留整张原材质，不声称该种素材已具独立滑块；该兼容边界仍计入模块差异，不以通用fallback冒充完成。现有hover外观状态保持原素材，未宣称其它文字/颜色过渡已完成。

### 验证

首个唯一正式Release构建与1×/2×actual switch均退出0（build/ui-motion-switch-thumb-build.log / ui-motion-switch-thumb-validation.json）。补齐实际中间帧及禁用叠加检查后，最终唯一正式Release构建成功（build/ui-motion-switch-thumb-final-build.log）。最新独立profile1×/2×actual switch、40预览component-library-only、preferences-catalog、quick-command八项全部退出0（build/ui-motion-switch-thumb-final-validation.json）。

switch原静态素材/键鼠/整行/状态同步/禁用/实时预览测试明确在Off执行，原断言保留；新增Full检查逐像素重建四态、实际原生painter四态全像素一致、Normal中点4.5px/快速反向连续及最终归零、中间帧单个滑块移动至中央且两端是原轨道、禁用轨道/滑块最终alpha166±1、主题/Timer清理。实际中间帧采自生产painter限定目标，不冒充最终整窗交换前截图；1×/2×原控件集成运行通过，但未宣称任意外皮尺寸/混合DPI硬件或完整实机位移动画验收。

来源1131文件/快照及diff单独通过，strict仍因全局缺口失败。无新可执行测试、全量回归、人工新截图验收、布局/版本/发布或用户数据清理。其余文字/颜色/按下反馈、压力条/首页标签指示条、四档偏好与模块组合验收继续，全局设置仍未开放。


## 第十三阶段：共用控件内容颜色与图标按下反馈（模块仍未完成）

核对styles.css全局button规则、按下排除表及Button.tsx后，确认普通按钮框始终transform:none；仅直接像素图标/明确button-press-content等内容移1px。Button本身不自动包文字，PalettePanel仅部分页脚文字显式包裹，因此没有给全部caption加位移。本阶段通用glyph分支在背景绘制后沿Fast/linear移动原图标，框体/布局/命中不改；早退的工具栏/图标组/栏目头/菜单/标签/色卡继续原分支。已显式包裹而原生缺少对应身份的其余特殊文字消费者仍保留，不以通用图标接线替代。

新增native_control_motion.h复用WidgetState/Value/Timer：RGBA以预乘色分量/alpha、同一时间点按Fast线性采样，输出还原直通道；反向沿原Value缩短时长。共用按钮的原状态内容透明度及实际文字颜色（普通/图文/开关/复选/菜单行/标签）使用各自键，不缓存文字/图标绘图结果，当前文字、tooltip测量和输入即时更新。高对比色卡/作品颜色等独立语义保留原分支，不把它们当成UI状态颜色。Off/displayless直接使用最终值，主题沿已有全局清理。生产图标、皮肤材质和默认颜色目标不替换。

首页标签selected::after实际left/right固定8px，不存在跨标签的起终几何；不按声明中的transition属性自行创造移动指示条。真实SensorRange的pressure-range-live/marker在EditorToolOptions中存在，仍须按实际原生入口迁移宽度/位置/opacity；不把现有BrushDynamicsChart的静态曲线当作该条已完成。

### 构建、诊断与运行

唯一正式Release生产构建成功（build/ui-motion-control-content-build.log）。首次双倍率运行中，1×quick-command旧Window检查报“omitted opacity or child paint group”；2×同项及两倍率组件库/设置页/开关其余七项通过（build/ui-motion-control-content-validation.json）。原检查的观察依赖driver Timer随机采样，新增内容Timer影响消息次序后会错过短窗口；已把同样observed/painted观测同时放进现有最终Display compositionObserver，在真实合成帧读取原Window source与alpha。原Timer断言/时限、原嵌套RGB误差与子源要求均保留，失败附观察值便于继续诊断，没有延长时长或仅重试到绿。

仅上述诊断改动后的唯一正式Release构建成功（build/ui-motion-control-observation-build.log），最新1×/2×actual quick-command均退出0（build/ui-motion-control-observation-validation.json）。该专项增加预乘RGBA中点/反向连续/最终收敛、原glyph1px及主题Timer清理；组件库40预览、preferences-catalog和switch的1×/2×六项在相同生产代码上均退出0，后续仅调整诊断未重跑无关检查。限定数值/集成证据不宣称共用所有特殊角色/最终像素/多DPI物理键鼠均已验收。

来源1132文件/快照与diff单独检查，strict因其余缺口继续失败。剩余特殊内容/压力遥测、四档偏好及模块组合验收继续，全局设置禁用；无全量回归/新测试目标/人工新图像验收/版本发布或用户数据清理。

## 第十四阶段：真实笔刷动态范围与实时遥测条（模块仍未完成）

核对EditorToolOptions::BrushDynamicsRangeControl、BrushDynamicsTelemetryCapture、brush-dynamics-telemetry、PointerPressureAdapter、pressure校准、range-step和useSliderWheel实际来源。原窗口此前只有四个数值框和BrushDynamicsChart，不能把曲线游标当作真实范围条。本阶段新增brush_dynamics_range.h，接入既有ToolPropertyPopup；原数值/草稿/曲线/方向/抖动全部保留，新增32px范围区并把下方控件移36px，窗口284×386逻辑像素。两个原生键盘端点采用现有slider.normal素材，不新增图标。范围表面最近端点、等距交替（初始max）、捕获拖动、min≤max、压力1/速度10步长、Shift压力10/速度10取整、滚轮及原生键盘焦点承接旧实际行为；输入最大/最小现有数字框保留，速度步长同步10。

独立BrushDynamicsTelemetry由Editor Property持有，生产Manager消息过滤器覆盖popup子控件的实际输入，不改用于绘画的dynamicsInput_、resolveDynamics、压力开关或笔画算法。保留待发布快照，16ms UI Timer合并通知；速度复用原trackSpeed/55ms EMA/4000限值，160ms无移动归零且保留压力和active。压力线性×100、普通mouse0.5不可用/实际变化证明压力、up归零且active、失焦无新目标时清理、首页/文档身份变更清理。临时发布和停止Timer均有界，销毁移除过滤器，控件监听随范围条析构释放。

实际CSS的live宽度/marker位置共用同一比例，Fast/linear；active/inactive/empty分别1/.32/0，文字1/.45/.28。选中范围仍即时更新，两个端点不延迟交互；UI绘制只用原生Skin/字体和现有Value/Timer/Skia组透明度。Off即时目标且清动画Timer，主题复用全局revision清理；displayless直接最终内容。保留现有曲线预览，没有以遥测状态替代绘画状态。

### 验证与保留边界

首次构建仅新增诊断使用protected Widget接口及PaintEvent参数错误，已改实际队列路由/两参数构造；最终生产构建成功（build/ui-motion-pressure-range-final-build.log）。首轮1×失败于测试落点20%物理取整被误写为800，实际790合法，2×通过；诊断改用两倍率精确25%→1000，保留速度步长断言。后续build/ui-motion-pressure-range-observation-build.log成功，1×/2×实际tool-dynamics-only均退出0，原真实输入草稿/表达式/Enter/blur/Escape/关闭断言保留，新增双端点/等距交替/拖动夹取/Shift/速度步长/键盘、pending合并/校准/stop/up/mouse能力/blur/真实Manager向popup子控件分发、实际范围painter和生产动画target/Off清理、首页身份重置检查。

最终仅增加交换前图像诊断后的正式构建成功（build/ui-motion-pressure-range-display-build.log）；最新1×/2×实际tool-dynamics-only和quick-command-check四项全部退出0（build/ui-motion-pressure-range-display-validation.json）。已查看最终Display实际1×/2×动态窗口图（Release/dynamics-draft-test-owned/33912-105584109与6224-105599187/dynamics-range-final.png），范围条/数值/曲线/底部控件无重叠。图像为最终静止状态，不冒充中间分数帧/物理压感设备验收。

LAF MouseMessage没有pointerId、原始timeStamp或coalesced packets，此处暂按pointerType保存可靠压力流，复用现有队列及steady clock。不同相同类型指针、OS cancel/离窗实际时序、合并原始采样与全局捕获等价仍须结合既有Windows输入桥收拢；不能将该技术边界当成完整旧版遥测迁移。现有主题没有独立on-accent/accent-soft角色，marker用当前text、选择背景用accent组alpha的适配须继续核对。两个端点重叠时活动端点前后层级仍需对照旧版CSS z-index。上述缺口保留，四档全局设置继续禁用，动画模块未完成。

来源1133文件/证据快照检查通过，strict仍因全局缺口失败。无全量回归/新测试可执行目标/外部工程/preview/发布/版本修改或用户数据清理。

### 第十四阶段补齐：Windows原始样本、主题角色与重叠端点

上段按类型隔离/缺少采样身份的技术缺口已有进一步实际接线，不能继续把当前实现描述为仅LAF MouseMessage。新增native_pointer_observation.h作为只读观察通道，接入既有TouchController的同一Windows子类过程；原触控/笔/捕获/消息返回值不改。WM_POINTERDOWN/UPDATE/UP/LEAVE、POINTER_FLAG_CANCELED、实际按下指针的CAPTURECHANGED/CANCELMODE/ACTIVATEAPP失活均按原遥测语义发布。GetPointerPenInfoHistory/GetPointerInfoHistory成功时按旧→新顺序展开，去除相邻完整相同样本，保留最新事件；笔压力仅PEN_MASK_PRESSURE有效时÷1024，缺失保留该ID的最后有限值，笔尾类型保留。时间使用真实PerformanceCount换算毫秒；缺失时按当前64位tick还原dwTime，避免32位回绕破坏速度EMA。查询失败保留当前可取得的样本，不伪造压力轴。

每个真实pointerId独立压力能力与最后样本，不同同类型指针不再混流；下笔重置速度/该指针能力。原生观察仍走原OS FIFO→UI FIFO，16ms只合并发布；已使用原始来源的类型跳过Manager中的LAF副本，避免重新按墙钟/无ID样本覆盖历史序列。原生队列在接收时绑定文档身份，UI执行时核对；回调持弱生命周期，Manager作为回调recipient不保留已销毁Editor裸指针。关闭/切文档/离窗/取消继续清理待停止Timer与适配器。普通无原始来源的LAF输入保留原观察回退。原始Windows API的实物设备/驱动边界仍需硬件验收，不把合成原生数据包证明当作真实设备已验收。

两个Endpoint保留min/max DOM对应顺序和键盘焦点，不为z-index重排Tab顺序。重叠区用活动端点原Skin材质覆盖、点击转交活动端点；按旧CSS保持只有活动端点在上。已接实际生成主题中的accentSoft/onAccent，深色/未声明外部角色沿旧CSS默认#182a46/#fff，不再用随意透明accent和text色近似。

正式生产构建build/ui-motion-pressure-native-final-build.log成功。独立1×/2×实际tool-dynamics-only均通过，新增同类型不同ID、缺样保留、Cancel清理、真实OS→UI FIFO顺序/时间、LAF副本不覆盖、旧文档丢弃、销毁后弱回调失效与订阅释放、重叠端点焦点与子控件顺序；原全部范围/草稿/遥测检查保留。2×实际theme-preferences-check和quick-command-check通过。实际完整device-tools-check先在“Right selection replaces”失败，诊断补充显示action4、selected0/capture0、点604,270在viewport内但owns0：上一轮hand平移后点被浮动预览窗覆盖，生产画布命中拒绝正确。仅测试夹具暂时隐藏preview、析构恢复；原断言/生产命中不变。诊断构建成功，修正夹具后的最终唯一正式构建build/ui-motion-pressure-native-device-fixture-build.log成功，最新完整device-tools-check退出0（build/ui-motion-pressure-native-device-fixture-validation.json），包含原右键/笔/试笔区/倾斜旋转队列/触控检查。没有以重复运行代替原因修复，没有放宽原断言。

已查看生产代码相同的1×/2×最终Display图（Release/dynamics-draft-test-owned/6224-106286171与8828-106287468/dynamics-range-final.png）。来源1134文件/证据快照与diff通过，strict仍按全局缺口失败。首次编译新增裁切诊断对const Rect调用原生可变offset失败，已改局部可变副本；无依赖源码修改/新测试目标/全量回归/新preview/版本发布/用户数据清理。四档设置、特殊消费者和模块统一验收继续，模块未完成。

## 第十五阶段：四档偏好与剩余共用控件（以下构建过程为历史，最终证据见后续复核）

当前源码已接四档设置：general.uiMotionLevel.Select进入runtimeSetting，仍默认Subtle/index1；ThemeController在启动/实际偏好改变时应用生产策略。现有设置草稿/Cancel/Apply/Apply后再改再Cancel通过原ThemeController effective/begin/end/apply接线；新增诊断--theme-preferences-check --ui-motion-preferences-only，支持--ui-motion-startup=N验证真实进程启动。旧boolean仅在Native自己的editor-preferences.txt读取：显式四档（Native索引或旧token）优先，非法显式值默认Subtle，缺失时legacy false→Off、true/其它→Subtle。支持原键名作为本文件记录别名，不读取legacy用户目录。显式四档序列化派生general.animationsEnabled；隐式默认保持稀疏记录，不为无关设置制造默认条目。

已接共用checkbox容器/switch容器/menu-row/栏目及工具分组图标材质、tab-add悬浮和role frame的Fast过渡；真实色卡/作品像素与高对比字色仍即时。stateMaterials在displayless直接最终目标。按真实Button.tsx和CSS304–315纠正上一阶段“无包装文字均不移动”的泛化：经核实的普通动作按钮以padding即时移完整内容1px，PalettePanel三个明确button-press-content动作以Fast移图标与文字；共享discard/keep/saveBeforeClose/preferenceApply及色板保存新建/保存当前/PNG使用原控件Property标记，PNG关闭恢复共享footer身份。不改按钮框体/命中，不自动给所有caption加动画。其余文档标签/时间轴等独立绘制消费者仍需继续审计/接入，不能因设置接线就宣布全模块完成。

已有editor-preferences-tests加入四档往返/legacy fallback/显式优先/非法值，实际主题专项加入预览Cancel/Apply rebase/编码与真实原子记录重开/作品历史隔离，并支持独立进程启动检查；quick-command专项加入动作padding/包装Fast/Off差异。尚未实际执行这些新检查。

构建记录：ui-motion-preferences-consumers-build.log因Editor首包含检查失败（新增include置于editor_lifecycle.cpp的editor.h之前）而停止，已恢复editor.h首包含，规则未改。后续final-build在确认新增quick-command诊断缺直接native_control_motion.h后，确认本任务cmake PID42480并有意停止其树；无并发改源，补直接依赖/image_export.h后重启。production-build确认CMake --parallel8只并行工程而App源逐个编译，检查本机16GB/约2.3GB空闲后，确认本任务PID31936并停止其树，保持缓存，改为本次进程CL=/MP2并重启同一正式target。没有修改CMake源/生成项目来改变优化配置，不启动其它版本。

**当时运行的唯一构建（现已完成）**：native/build/ui-motion-preferences-consumers-mp2-build.log；exec session56195，目标moonsprite-native与现有editor-preferences-tests。上次检查仍运行，两个实际cl子进程23900协调/26988/44468编译活动，已进入editor_help.cpp；后续须先write_stdin同一session或核对当前cmake/cl，不能凭这段日志认定仍live/重启。源码编辑必须等该构建终止。本轮来源1134/证据快照与diff静态检查通过，不替代构建或运行。此阶段新程序尚未产出/验收，旧阶段测试不算新代码验证；整体INCOMPLETE。

构建成功后先跑现有editor-preferences-tests，再独立1×/2×实际主题motion-only（独立Native profile分别准备3/0作为真实startup expected），相关quick-command/switch/component-library/preferences-catalog定向检查。修复新失败后再确认来源/strict/diff。不要重扫仓库/另开模块/全量回归/清缓存或用户数据。当前源码设置入口已解除禁用，但交付可用性必须等待正式构建与实际验收，不继续引用历史“完全未接线”作为源码现状。

### 第十五阶段实际构建与首轮运行（随后修复构建进行中）

同一session56195最终exit0，唯一正式Release和现有editor-preferences-tests均成功（ui-motion-preferences-consumers-mp2-build.log）。现有偏好核心测试实际exit0。新建两个明确拥有的Native隔离profile（Release/ui-motion-preference-acceptance-owned/profiles/1与2），分别1×显式Full+旧bool false、2×显式Off+旧bool true；不改旧诊断profile/用户配置。首轮真实新程序motion-only：核心exit0，2×startupOff及所有预览/Cancel/Apply/rebase/持久化检查exit0；1×startupFull在关闭路径退出0xc00000fd（ui-motion-preferences-initial-validation.json），不能宣称本阶段运行全部通过。

用本任务拥有的子进程Win32 Debug Event截获首机会栈溢出、读取线程上下文/栈中的代码地址，并用本次同戳Release/moonsprite-native.map解析（ui-motion-full-startup-stack-raw.json和ui-motion-full-startup-stack.json）。实际重复EmbeddedEntranceLayer::parentLayer→cancelPlaneChildren→release→shared_ptr _Destroy，指向原生Component属性map析构期间再次getProperty复制正在析构的共享属性，导致重入/复活。最初诊断在debug-stop状态Terminate后同步wait超时，未修改产品；修正为继续泵Debug Event直到退出后，成功保留诊断，未写全局WER注册或安装调试器。所有调试子进程仅空白诊断文档/隔离profile，已结束。

当前源码修复：CompositionPlane增加递增serial，普通live sync/pre-flip prepare发布父/祖先PlaneIdentity链；release/cancel parent查询只读已发布平面，不再触碰析构中的Widget属性map，已结束父层回退仍活动祖先，serial拒绝地址复用。未增大栈、禁用Full、删除断言或改依赖UI源码。同时完成真实SegmentedControl标签即时1px接线（EditorToolOptions曲线/方向、组件库segmented与pressure-options），共享ActionContent身份改变时清除旧icon-press Value；其他helper复用调用不一概当作旧SegmentedControl。

**当时唯一修复构建（现已完成）**ui-motion-parent-destruction-build.log，exec session93771，CL=/MP2，正常编译中；后续必须确认同一句柄终止，未终止不得改源/重启。不再使用已完成56195作为live依据。先复测已失败1×Full和2×Off启动，再运行受影响quick-command/组件库/switch/settings专项。偏好核心二进制与源码未在此修复中改变，其exit0证据仍有效；其它旧阶段测试不作为新修复验收。来源更新待最终检查，模块继续未完成。

### 等待第十五阶段构建期间的同模块定点审计

2026-11-22继续轮确认同一exec session56195和cmake PID28612以及两实际cl进程仍live；未重启或改源。以下定点审计改变下一步，不重新盘点仓库：

- styles.css4472–4473及实际components/SegmentedControl.tsx：按下时只让segmented-control-label即时translateY1px，无Fast transform声明，框体不移。当前新增ActionContent默认未包装模式可直接复用。EditorToolOptions.tsx507–508的曲线/方向确实调用SegmentedControl，原生editor_dynamics.cpp的两组按钮尚未标记；组件库segmented和pressure-options实际使用SegmentedControl，原生component_library_dialog.cpp::segmented同样尚未标记。不要把该helper所有调用都视为旧版SegmentedControl（settings-navigation等原生复用布局有不同来源）。
- 实际ComponentLibrary.tsx::component-pressure-preview使用BrushDynamicsSettingsPanel并传固定pressure46/speed1380/documentId；现有native component_library_dialog.cpp pressure-options仅映射字段、curve/direction与BrushDynamicsChart，没有第十四阶段的真实双端range/live。必须接真实BrushDynamicsRange并保持固定preview telemetry，不捕获编辑文档/设备流；不能把曲线预览当成range条已迁移。
- styles.css470的document-tab及2449的layer-row明确有Fast颜色/背景过渡。editor_tools.cpp::paintDocumentTab仍直接画project_tab.active/inactive；timeline_button.cpp::paintTimelineContent仍直接切timeline.hover/active。后一绘制由editor_timeline.cpp父级依次执行，timelineParentPainted子控件自己的onPaint早退；若接WidgetState Timer，必须失效实际父级对应区域并保持原可见视口/选中外框/作品缩略图/自定义图层颜色语义，不能只让跳过绘制的子控件失效。文档标签状态需按真实doc身份持有并清理关闭项，不按索引变动造错误remount或缓存累积。

以上为剩余消费者审计，未写源码/未跑旧程序冒充通过。先等当前正式构建结束，再集中接这些同模块消费者并做最终相关检查；不可在编译中修改它们（本次editor_tools、editor_dynamics及component_library等也属于当前目标）。

## 本模块仍须完成

1. 四档偏好存储、设置预览/取消/应用与重启、Native文件内旧animationsEnabled兼容已接通并具实际证据，入口已开放；继续验收其与全部消费者的组合，不再登记为完全未实现。
2. 栏目/工作区布局过渡继续核对自定义分组、重定向与组合验收；默认时间轴开关和四方向文档停靠预览已具上述运行证据。保持既有几何、拖动性能与作品坐标语义。几何必须在UI帧发布，绘制和命中共用已发布值，不能让各查询按不同墙钟采样产生边框/命中错位；窗口缩放与原有拖动直达路径须按实际旧版核对。
3. 停靠/悬浮栏目整组已有基础运行证据，继续验证组合验收；首页新闻卡片具第十一阶段定向证据，尚缺原生入口的消费者继续承接；状态提示具第十阶段定向证据，未使用首页CSS选择器见复核；画布pane具第九阶段定向证据，TabletAssist选区body具第八阶段定向证据，工作区根层具第七阶段证据，固定停靠栈及循环节/既有精灵表body具第六阶段证据。当前普通Window/菜单/工具提示及Editor兄弟弹窗已有上列运行证据，不再登记成完全未接入。
4. 控件特殊角色文字/颜色/按下内容偏移及压力遥测条的其余CSS消费者；共用内容接线具第十三阶段证据，首页固定8px指示条不虚构跨标签几何动画；18×9原素材独立滑块具第十二阶段证据，非标准尺寸外皮边界仍保留。
5. 其余消费者接入后的Off/主题即时清理、嵌套打开/关闭及移动销毁、1×/2×真实合成与作品隔离的模块统一验收；完整实机DPI/物理输入仍属替换验收。

本文件是继续本模块的交接入口。全局界面动画设置已可用；模块仍未完成，不因设置和定向检查通过删除其余需求。


## 第十五阶段后续复核：实际运行、销毁修复与剩余消费者

正式构建 ui-motion-parent-destruction-build.log 成功；Full 1× 与 Off 2× 真实隔离进程的启动、预览/Cancel、Apply/rebase/Cancel、编码往返、原子记录重开及作品/历史隔离通过。已有 editor-preferences-tests 通过。初轮 Full 关闭栈溢出已按实际调试栈修复：live sync/pre-flip 发布父/祖先平面 pointer+serial 身份；析构 release/cancel 不再查询 Widget 属性表，保留子取消及仍存活祖先回退，拒绝地址复用。没有加大栈、关闭 Full 或删除断言。ui-motion-parent-destruction-validation.json 保留两个旧 quick-command 失败，不把整份旧日志说成全绿。

上述 quick-command 失败为实际材质过渡缺失：共享 painter 的 displayless 最终态分支正确，但原快捷栏 UI 缓存使用 Graphics(nullptr,composite_)，丢失真实 Display。paintComposite 保留传入 g.display()，保留原缓存/签名/模型及原中点断言。ui-motion-pressure-preview-live-cache-final-build.log 成功；ui-motion-pressure-preview-live-cache-validation.json 七项 exit0：Full1×真实启动关闭，quick-command/组件库/动态各1×与2×。组件库使用真正 BrushDynamicsRange 与固定46%/1380px/s遥测；captureInput=false 不安装输入观察、不启停止Timer，不影响生产默认捕获。新增真实范围回调和 Manager pen 不污染演示快照的检查，原40预览断言保留。

DocumentTabs 实际 document.id key 对应原生独立 WidgetState，重排/改名不重建，关闭清理；每帧更新精确物理标签区域，Timer仅失效该区域。原 active/inactive 素材通过共享 Fast 材质混合，文字与 dirty 标记仍 live，无文档 raster 缓存。LayerTreeRow 实际 group-row/layer-row 的 Fast 背景过渡接入原 timeline normal/hover/active 内部素材；父级绘制行的Timer失效实际父级对应矩形，保留选择轮廓/格线/缩略图/自定义颜色/命中。来源是 DocumentTabs.tsx403–404、LayerTreeRow.tsx101/210 与 styles.css470/2449。原生既定素材目标仍保留，不能据此宣称全部旧 hover/ink/特殊 CSS 角色已逐像素等价。

ui-motion-tabs-layer-rows-build.log 成功；quick-command、document-panes 双倍率、layer-content-icons2×与 Full1×偏好通过。panel-scroll1×曾失败于非溢出夹具：100×130逻辑浮动框放64物理像素格在1×确实溢出。仅最后非溢出用例改260×240逻辑并显式断言两滚动条隐藏，保留原不捕获pan断言，生产滚动不变。ui-motion-tabs-layer-scroll-fixture-build.log 成功，ui-motion-tabs-layer-scroll-fixture-validation.json 两倍率 exit0，未重跑无关六项。

组件库最终截图复核：ui-motion-component-layout-capture-build.log 成功，ui-motion-component-layout-capture-validation.json 1×/2× exit0。verify 的40场景循环在同一次Timer回调同步执行，普通入场Timer无法推进；静态布局截图明确 finishStyles，独立动画测试及产品策略不变。已查看最新 component-library-pressure-options.png，窗口背景、标题、侧栏完整不透明，之前背景缺失为未结束入场的诊断截帧。压力预览内容高于当前 View，按既有滚动访问下半部；新增独立 bottom 帧用于核对范围/曲线/抖动布局，其结果继续记录，不用上半部截图冒充全部可见。

当前剩余仍是本模块消费者/组合验收，包括特殊 hover/ink 角色、定制停靠分组/重定向/Off/主题/移动销毁组合；非18×9外皮独立滑块、缺失原生精灵表输出页控件及真实硬件/混合DPI边界保持登记。全部软件替换验收未完成，allLegacyAligned=false，strict应继续失败。没有另开模块、全量回归、新测试目标、版本发布或用户数据清理。


组件库下半部复核完成：ui-motion-component-layout-bottom-build.log 正式构建成功；ui-motion-component-layout-bottom-validation.json 2× exit0。已查看 Release/component-library-test-owned/component-library-pressure-options-bottom.png：双端范围、46%遥测、曲线/方向/抖动均在原View滚动内可达，无重叠；上方部分数字字段在滚动离开视口时正常裁切。仅增加诊断截图，未更改生产控件布局和动画。

实际 HomeWorkspace.tsx1069–1071 与 styles.css3465–3473 进一步确认首页 start-action 按下的图标及 span 共同Fast下移1px，Off不移。原生第一至第三对应动作此前只有图标反馈，现通过既有 wrapped ActionContent 接通标题，无新动画系统、无命中/布局变化。其余资源链接来源不同，不泛化加同一角色；正式构建及针对性检查结果在后续记录。


首页 start-action 标题/图标反馈正式构建 ui-motion-home-action-content-build.log 成功；ui-motion-home-action-content-validation.json 的 home-sections/quick-command 各1×/2×四项 exit0。进一步发现 HomeWorkspace 实际五连击 Logo 彩蛋此前原生只有静态图，不能因复用素材就算迁移。现同一模块补接真实原生按钮：连续点击间隔>850ms重置、五次触发、2秒播放、播放中再触发不延长、CSS760ms循环的六个角度关键帧，明确保持Off下用户主动彩蛋可用。保留现有28px原生Logo位置和原素材，父级绘制允许旋转外延，局部Timer只失效Logo周围，隐藏首页清状态。复用现有home-sections专项核对实际mounted控件的点击/边界/Off/角度/停止行为；尚待本次正式构建和运行，不能预记通过。


Logo实际输入复核：ui-motion-home-logo-build.log、ui-motion-home-logo-capture-build.log 与 ui-motion-home-logo-input-build.log 均正式构建成功。ui-motion-home-logo-validation.json 的实际 home-sections1×/2×均 exit0，包含原全部文件夹/格式/管理/持久化检查，以及真实Manager鼠标down/up五次触发、850ms边界、超间隔清零、Off可播放、原CSS六个角度节点、重复触发不重启、2秒停止/Timer释放。已查看2×最终Display静止及旋转帧（Release/home-sections-ui-test-owned-1795350080830/logo-motion），旋转以原中心绘制且外缘没有被按钮裁切。

图像复核发现原Logo默认drawSurface(nullptr paint)在底层MIT SkiaSurface使用Src，透明角抹掉已绘背景呈黑色（静止帧也存在），并非旧素材设计。仅Logo绘制传显式SrcOver，不改源像素或图形；按下Value沿用原共享Timer，repaint改为同一Logo外延区域避免1px位移末端留痕。新增最终Display中透明角与邻近首页背景相同的断言，修复构建/最终图待核对；旧图不作为该修复验收。


### 本轮最终证据

ui-motion-home-logo-alpha-build.log 唯一正式 Release 构建成功。ui-motion-home-logo-alpha-validation.json 四项全部 exit0：首页/Logo与quick-command各1×/2×。包括前述真实鼠标、Off主动播放、阈值/时间边界/停止/原首页管理断言，且透明角背景逐像素断言通过。已查看最终2×实际Display旋转帧 Release/home-sections-ui-test-owned-1795350288186/logo-motion/logo-spin.png，透明角背景正确、原中心及外延完整；同代码1×实际检查及背景像素断言通过。此前两个黑角截图只保留为失败证据，不作为最终图。无依赖源代码修改，使用现有MIT SkiaSurface绘制API显式SrcOver；未新增图标/素材/测试目标/外部工程/预览版本。

全局来源1134文件及证据快照检查通过，strict仍按已登记缺口exit1，diff检查通过。四档设置已启用并完成上述真实验收；本轮原生源码和现有验收均已落到唯一正式产物，不存在待续构建/测试句柄。接下来仍继续本模块特殊消费者与停靠/主题/Off/销毁组合验收，不按本轮局部通过将模块或所有迁移标记完成。


## 进度动画消费者集中补迁（构建中，未验收）

实际 styles.css2636–2646 与 save-progress-frames.svg 定义8个22×22原素材，640ms循环、每帧80ms，包含107/255半透明像素。SaveProgressOverlay/OpenProgressOverlay、HomeWorkspace恢复预览以及ComponentLibrary SaveProgressPreview都确实使用该素材；原生对应位置此前只有静态文字或image占位，不能算已承接。

新增 make-progress-motion-data.py 直接调用既有 import-legacy-tool-icons.py 的无损直角SVG转换，临时输出仅在 build/progress-motion-conversion-owned；按原176×22像素顺序嵌入 legacy_progress_mask.h，记录原SVG SHA256，无重画/新图标设计/第三方库。native_progress_motion.h 只声明原生绘制入口，生产实现放入已有 native_widgets.cpp；每owner Property持有80ms Timer和最多8个小mask缓存，按当前主题accent着色并SrcOver合成。Off保留原CSS默认首帧且停Timer；恢复重新开始，主题只更新颜色不重播，显示外/隐藏/完成停止；显式离屏渲染首帧而不启动Timer。文档内容/worker/保存发布与原PreviewQueue不变。

接入PendingSaving原body、DocumentLoadingDialog真实异步导入、恢复卡片等候预览和组件库save-progress64/100示例。导入窗口仅增加容纳22px原素材所需的body最小高度，文字移到图标旁；无额外状态窗口或模拟任务进度。现有组件库exercise核对8帧原alpha、80ms边界/640ms回绕、Full/Off/恢复/完成Timer，原40预览断言保留；最终截图增加save-progress，不增测试目标。

来源1137文件及快照静态覆盖通过。当前唯一正式构建 build/ui-motion-progress-consumers-build.log，exec session81391；本批改动尚未实际运行，不借用此前Logo/四档设置结果宣称新代码通过。须等该同一句柄终止，期间不得修改构建源。还确认原ProjectRollbackProgressOverlay使用相同素材、gallery loading使用原refresh的800ms/steps8旋转；它们尚需结合原生现有回档busy与首页loading接线，不能用新的共同mask替代原refresh。恢复/组件完成成功色及其它特殊控件仍需完成，模块整体INCOMPLETE。


### 等待进度消费者构建时的同模块定点审计

- HistoryPanel.tsx60实际key为position:label，styles.css1470–1475的history-entry有Fast背景/字色过渡。native history_list.h::onPaint仍直接切button.selected/pressed/hover及future文本色，绕过共享PixelButton动画。这是实际缺口；应按同一key持有独立WidgetState并在setRows剪枝，沿原panel_content/素材/字体、滚动视口/选择位置与非checkbox分支接入，不能按可见行索引混合不同历史项。checkbox模式另有来源，不能泛化套history-entry行为。复用既有--history-panel-check，无新增测试目标。
- .news-item虽有Fast声明，但本次对实际TSX的限定搜索仅有start-screen-news-item；现有首页真实新闻按钮已由PixelButton/ContentEntrance承接。未发现实际news-item消费者前不额外创建一套新闻行动画。
- ProjectRollbackDialog原生busy条目前无共享progress glyph；实际ProjectRollbackProgressOverlay确用同一save-progress mask，应接现有原生busy而保持异步恢复/失败/撤销/关闭语义。ComponentLibrary完成态应使用原check素材与success角色，不把灰色完成图标当成全色彩等价。gallery loading的spin则是800ms/8步原refresh旋转，与640ms八帧素材不同。

上述待办仅定位证据；此时正式构建仍使用session81391，源码没有在编译期间继续修改，未执行新代码运行验收。


进度消费者首构建 session81391 已终止exit1，仅 native_widgets.cpp遮挡求交误用Region二元operator&失败；MIT Region提供的是operator&=，现改为visible &= Region(damage)后检查isEmpty，遮挡/时序语义不变。其它已编译对象保留，不重建目录。当前正式增量构建 ui-motion-progress-region-fix-build.log，exec session88490；仍未做新程序运行验收，不能继续将81391描述为live。等待期间尝试生成下一组补丁的草稿脚本在首条CRLF匹配断言停止，无构建源码写入、无草稿文件产出；后续应用必须重新按当前文本生成并核对，不假定存在待应用补丁。


### 进度消费者实际验证及后续修正

Region求交增量构建 ui-motion-progress-region-fix-build.log 成功。ui-motion-progress-consumers-validation.json：组件库40预览1×/2×、home-recovery2×及large-image-io2×通过。native-save在0.63s以0xc00000fd退出，未伪记全绿。自有隔离进程Win32 Debug Event取真实上下文/原始代码地址，再用当时正式map解析（ui-motion-native-save-debug-raw.log / ui-motion-native-save-mapped-stack.json），RIP是_alloca_probe，调用fillBrushLibraryDirectory/syncBrushLibraryPanel/refresh/cancelStroke/saveProject；原保存诊断主函数prologue一次保留0xb5e30栈字节，触及后续64KiB路径缓冲区时溢出，未发现动画递归。仅把该测试27次重开Document改为noinline局部helper返回unique_ptr，保持原解码、表达式生命期及全部原断言，不增大线程栈、不改生产保存。ui-motion-progress-save-fixture-build.log成功，ui-motion-progress-save-fixture-validation.json实际native-save2×通过。

已查看组件库新save-progress截图，发现从压力长页底部切到短页后预览空白：旧版组件stage按selectedEntry.id重新挂载，Native持久View的updateView(false)不重置scroll。实际select重建Scene后显式setViewScroll(0,0)，保留同Scene内滚动；原40预览循环增加起始origin断言。完成按钮保留64↔100原逻辑，新增实际按钮往返断言和完成态图；check原素材alpha以真实success角色着色，默认#66bb6a。runtime theme映射同一--theme-success，未修改作品色板。ui-motion-progress-final-consumers-build.log成功，尚待最终运行/图像复核。

回档busy与实际restoring分开，仅真实恢复worker等待时复用同一原8帧素材，放在原生回档body右侧，不改变异步读入/失败/关闭/撤销/会话身份。当前唯一正式构建 ui-motion-progress-rollback-build.log，session37970；所有旧句柄81391/88490/61445/30757已终止，不得当作live。此前下一组草稿未产出；本轮组件库/主题已落源码，回档源码也已落，历史行与gallery refresh仍未接。构建期间继续禁止改源。


进度消费者最终收拢：ui-motion-progress-rollback-build.log成功，ui-motion-progress-final-validation.json五项全部exit0（组件库1×/2×、回档2×、实际四档偏好2×、native-save2×）。此前恢复/large-image-io2×已在同生产进度实现上通过，后续只修改组件库滚动/成功色和回档接线，未重复无关检查。已查看最终2×component-library-save-progress与complete图，64%/100%控件完整可见；原8帧图标用当前主题accent，完成check用success。截图是静止布局证据，八帧/时序/Off由独立原alpha与边界断言证明，不声称实机连续视觉验收。

历史行消费者现已接入：实际HistoryPanel key position:label映射独立WidgetState，原selected/pressed/hover材质与text/muted目标保留，共用预乘颜色/反转算法，一个paint采样时刻；Timer只失效当前物理行，替换/离屏清理。checkbox设置列表不套history-entry行为。既有history-panel-check补实际稳定key/改名清理/独立inkTimer/Off检查，原历史/过滤/局部刷新断言保留。本阶段当前唯一正式构建ui-motion-history-consumer-build.log，session99608；未结束前不改源，历史行尚未运行验收。gallery加载refresh的800ms/8步旋转仍明确未接；不因进度mask通过而冒充已完成该不同动画。


等待历史行正式构建期间，已生成 build/prepare-home-loading-motion-owned.py，仅为尚未执行的本任务补丁脚本（语法检查通过），未写入生产源码。按实际HomeWorkspace的非recovery section loading字段及CSS .spin计划复用原refresh图标，800ms/steps8，独立100ms UI Timer，Off停止/恢复重起、普通主题颜色切换不重播；真实首页loading完成/隐藏时清理。该脚本还未应用，不能登记为迁移完成。当前唯一live构建仍session99608，日志ui-motion-history-consumer-build.log。


历史行正式构建ui-motion-history-consumer-build.log最终exit0；ui-motion-history-consumer-validation.json实际history-panel1×/2×均exit0，包含原撤销/重做/过滤/部分刷新与全刷新图像一致，以及新增真实行key、替换清理、独立ink过渡、Off停止。没有为了动画降低历史断言或修改文档行为。

已在上述构建结束后应用并核对首页loading补丁：实际gallery/folder loading状态驱动旧refresh素材的800ms八步旋转，共用原native图标不重画；灰色沿theme-muted，保留源alpha/nearest缩放，按原中心旋转。ownerProperty100ms Timer，只重绘图标区域（初次布局暂用首页范围），隐藏/完成/完全遮挡停下，Off静态0；Off恢复重新开始，普通主题更新不重播。既有home-sections专项加入100ms/800ms边界、Off停止及完成Timer清理。当前唯一正式构建ui-motion-home-loading-build.log，session14200；前一history构建已终止，勿用旧句柄。未做此新程序运行验收，整体模块仍INCOMPLETE。


首页加载旋转最终构建ui-motion-home-loading-build.log exit0；ui-motion-home-loading-validation.json中home-sections与quick-command各1×/2×四项全部exit0。包含原真实文件夹加载/筛选/管理与Logo流程，新增100/800ms八步边界、Off静态0/Timer停止及完成清理。历史行前述双倍率也已通过。未单独捕获首页加载中间旋转图，不把逻辑及集成检查当作完整物理视觉验收。当前本轮构建/运行句柄均终止成功，下一步继续同一动画模块剩余特殊角色与停靠/主题/Off/销毁组合验收；整个模块及整体迁移仍INCOMPLETE。


## 近期文件卡片操作角色收拢（构建中）

实际HomeWorkspace的ProjectFileRow/RecoveryFileRow与CSS3600–3635明确：卡片操作区背景/边框透明，仅glyph变色；普通borderStrong→hover text，固定accent→accentHover，删除/丢弃dangerHover。Pin/reorder/discard按原CSS不位移，delete的pixel-icon保留共用1px反馈。原生此前一律普通icon_button材质、半透明文字色，不能当作这些角色已等价。

现在仅真实卡片按钮绑定角色Property，使用原素材形状与alpha，经SrcIn按实际theme角色染色，再用共用Fast预乘颜色过渡；不引入新图标、改命中框或删改文件操作。Native行池按原project.path身份重绑定时清前一项动画状态，避免回收行混色；既有预览缓存/选择/拖排/确认操作保持。新增theme accentHover/dangerHover直接映射实际旧theme变量，外皮缺失时回退CSS默认。既有home-sections对实际挂载按钮增加透明背景/原图标、固定色/危险色与Fast/OffTimer检查，无新测试目标。

当前唯一正式构建ui-motion-recent-card-actions-build.log，exec session23953，尚未验收。上一首页加载与历史行构建/检查均已完成。本轮来源1137项覆盖及diff待本次最终复核，整体/模块继续INCOMPLETE。


同轮只读复核：DocumentTabs.tsx416 new-tab-button是真实button/PixelUtilityIcon，CSS通用glyph按下规则应移1px；414 tab-close为span，不受button规则，保持无位移。FloatingColumnChrome对应真实原生窗口/栏目header按钮同样有generic pixel-icon反馈，当前columnHeaderAction分支尚未调用共享offset。近期文件disabled opacity .42不在transition属性清单，应即时施加到glyph组而不是作为ink alpha渐变。已准备仅改native_widgets.cpp的build/finish-card-press-motion-owned.py，未执行；当前session23953仍在构建，不得中途应用。该脚本按唯一源码片段断言匹配，应用后需正式增量构建和相关检查。


卡片首构建session23953已终止exit1：新增离屏检查把Graphics写成两参，但当前MIT接口需display/surface/dx/dy四参；改为nullptr,surface,0,0，原透明背景/原图标断言保留。其余源已编译对象保留。待应用单文件脚本已在终止后执行：tabAdd新建标签和columnHeaderAction只移动原glyph，tab-close span对应bareTabIcon不移动；卡片disabled .42在合成层即时应用，RGB保留Fast过渡。当前唯一正式增量构建ui-motion-card-press-final-build.log，exec session94255，尚未运行验收。


卡片/按下反馈最终证据：ui-motion-card-press-final-build.log正式Release成功；ui-motion-card-press-final-validation.json中home-sections/quick-command各1×/2×四项全部exit0，含实际卡片按钮透明alpha、原图标保留、固定/危险色、Fast/Off清理和原文件夹/快捷栏全部断言。未新增全量回归或测试目标。本轮无live构建/运行句柄，来源1137项与diff通过，strict继续按整体缺口失败。

### 当前明确收尾清单（取代笼统“特殊控件仍待审计”）

1. 实际OpenProgressOverlay/SaveProgressOverlay不只有已迁移八帧glyph，还含simulated-progress-track：打开3.2s、保存0.9s，8%→68%→92%的旧曲线，保存完成满条/成功态。原生当前导入/保存body仍缺这条及对应生命周期，不能因glyph已接而算完整进度显示。迁移须先核对core/open-progress、core/save-progress和旧测试，再接既有原生文件任务；不伪造真实百分比，也不改变后台完成/关闭语义。
2. 非标准18×9外部开关素材现在保留整材质，没有独立thumb动画。需明确实际皮肤可识别结构及允许的必要适配，保留原像素；不能通过造新图标声称已覆盖。
3. 布局与合成统一验收仍需覆盖自定义多组停靠的重定向、打开/关闭/移动销毁、Off和真实主题切换组合。现有默认布局、浮动拖动、根层与嵌套源像素证据继续有效，但不冒充完整组合覆盖。
4. 缺少原生控件的精灵表输出页消费者继续作为实际功能缺口登记，需先迁对应控件再承接动画；硬件混合DPI/长期运行仍留在整软件替换验收，不靠来源覆盖替代。

已完成消费者不得重复登记为未开始：四档偏好、通用颜色/材质/按下、标准开关、文档标签/历史行/图层内部材质、真实压力范围/遥测、首页Logo/加载/新闻、卡片操作、八帧进度glyph、Window/菜单/tooltip/命名body及现有默认/浮动布局。上述清单保持模块与整体INCOMPLETE。


## 文件进度条及完成态收拢（当前源码，待构建）

按实际OpenProgressOverlay/SaveProgressOverlay、core/open-progress/open-progress.test、core/save-progress核对后纠正上节3.2s描述：两个真实section均带save-simulated-progress-modal，CSS更具体规则把两者时长都覆盖为900ms。保留8%→68%→92%、55%中间点及cubic-bezier(.12,.72,.18,1)分段插值，不显示为真实文件百分比。Off是基础8%静止，完成态立即满条与success色。

同一owner进度Property维护Running/Complete/Hidden、动画起点和反馈可见起点；原生导入窗口复用现有body，保存复用原modalSurface与已有关闭控件。保存worker完成后立即接收磁盘/基线结果，把旧native saveTick的100ms接收延迟移为独立反馈生命周期：总可见>=100ms且至少完成后下一16msUI帧再隐藏，隐藏回调刷新原布局。已有文件任务、队列、恢复清理和close续接不改；后台或显式关闭提示不重新显示完成层。完成层不建立新窗口/焦点或输入捕获，其他pending对话框优先。主题更换只改色，Off恢复重启动画而不重置反馈时限。

现有组件库progress检查加入实际端点/900ms级联、Off/完成满条、100ms可见下限、下一帧、关闭后完成不复活与失败隐藏断言。保存完成态/导入进度条占用原body并增加必要高度。全模块继续INCOMPLETE，须正式构建及相关文件操作验收；不能用上轮glyph通过代表这些新行为。


当前文件进度条正式构建ui-motion-file-progress-track-build.log，exec session69755，仍在编译。待完成后先核对结果；构建中未改源。另已准备build/finish-file-progress-timer-owned.py但未执行：Running在Off下从一开始不启Timer；owner隐藏时即dismiss。当前实现只在首tick停止Off或900ms到期，因此此cleanup仍待应用，不能提前记录完成。需要保留Complete阶段用于100ms/下一帧隐藏的Timer，它不属于被动动画计时器。


等待同一session69755期间已准备build/check-file-feedback-final-owned.py（未应用）：在已有native-save真实worker完成检查后验证Complete已发布，捕获一次真实Display交换前完成帧，并在已有dismiss断言后核对完成提示不复活。该脚本不引入新测试入口；须等当前构建终止后与finish-file-progress-timer-owned.py一起应用。源与构建均未并发修改；当前尚无本批实际运行通过证据。


再次对照SaveProgressOverlay实际完成分支：完成态保留同一个save-progress-animation图标，仅容器color变success（组件库示例的check不是正式保存窗口规则）。已将此修正并入未执行的finish-file-progress-timer-owned.py：完成绘制仍用原八帧mask并改success色，Running/Complete共用glyph存活判定，直到Hidden才停止；相应文字保持图标右侧。当前仍在等session69755正式构建，未在编译中应用脚本。实际完成态交换前截图将由check-file-feedback-final-owned.py的既有native-save检查生成，不能提前声称通过。


等待正式构建期间，通过node:module stripTypeScriptTypes仅移除类型/模块导出，直接执行实际legacy core/open-progress.ts与save-progress.ts，注入可控frame/delay/clock调度器。13项旧服务场景全部通过（build/ui-motion-file-progress-legacy-oracle.json记录源码SHA256和断言名）：save立即Running、快速完成仍先Complete、100ms剩余delay后再frame、新一代拒绝旧hide、dismiss后completion不复活、慢任务完成也等frame、失败立即隐藏；open首frame显示、dismiss后复用、完成隐藏、快速完成不闪窗。这是旧版行为证据，原生新代码尚待本次构建/验收，不能互相替代。


文件进度条首轮正式构建ui-motion-file-progress-track-build.log已exit0，同session69755终止后才应用两个已准备补丁。完成态保留原八帧glyph但用success色，Running/Complete之间不主动重置glyph；Off起始无动画Timer、隐藏owner及时停止，Complete收尾Timer仍按原可见时限执行。已有native-save加入真实worker结束的Complete断言和Display交换前截图，原所有数据/队列/失败/后台/关闭断言保持。

当前唯一正式增量构建ui-motion-file-progress-final-build.log，exec session17244；先前69755不再live。本批还未运行新二进制，下一步是组件库时序、native-save真实完成/关闭和large-image-io导入路径的必要定向检查；不扩大到无关全量测试。


文件进度最终增量构建ui-motion-file-progress-final-build.log exit0，session17244终止。ui-motion-file-progress-final-validation.json五项均exit0：组件库40场景1×/2×（含900ms/分段曲线/Off/最短显示/下一帧/关闭/失败检查）、真实native-save1×/2×、large-image-io2×。native-save成功后立即发布Complete，原磁盘/历史/队列/后台/关闭断言通过，保存时不再为了UI延迟接收结果。

已查看真实2×交换前完成帧Release/native-save-ui-owned/16320-120275140/save-complete.png，原八帧glyph与满条为成功色、布局正常；但运行期关闭按钮仍可见。旧saveTick的直接成功路径恢复enabled后没有清visible，现仅在此路径补dialogClose_->setVisible(false)，既有真实保存检查追加完成态无关闭按钮断言，不改失败/后续对话框逻辑。当前唯一小修构建ui-motion-file-progress-close-build.log，session49823；完成图旧版本保留为问题证据，不宣称最终完成图已无误。该修正只影响保存完成，已通过且代码未变的组件库/导入不重复运行。


### 文件进度显示最终证据

ui-motion-file-progress-close-build.log正式Release成功；ui-motion-file-progress-close-validation.json实际native-save1×/2×均exit0，完整旧磁盘/历史/队列/失败/后台/关闭断言及新增Complete/无关闭图标断言均保留。已查看最终2×交换前帧Release/native-save-ui-owned/38744-120439515/save-complete.png：关闭图标消失，原八帧glyph成功色、满条和文字正常，无越界重叠。仅隐藏成功保存的运行期控件，故上一相同生产代码的组件库1×/2×与large-image-io2×结果继续有效，未重复无关测试。

本轮文件进度显示已有旧服务13场景执行对照、原生数值/时序/关闭生命周期检查、实际文件任务回归与完成帧图像证据。来源1137项及快照、diff检查通过，strict继续因其他迁移缺口失败；所有本轮构建/运行句柄已终止。剩余动画模块收拢项为非标准外部开关素材、定制停靠/主题/Off/移动销毁组合，及仍未迁移精灵表输出控件的动画接线；真实硬件/多DPI/持续使用仍属于整软件替换验收。文件进度条不再登记为完全缺失，但不把本轮通过扩大为全模块/所有迁移完成。


## 自定义停靠组合收拢（验收扩展，尚待运行）

在原quick-command检查加入一段连贯实际UI流程：原生自定义左栏宽度改动保留已发布起点；24ms后改目标保持当时已发布矩形，不跳到旧/新终点；最终canvas及全部可见panel与既有Model::layout逐项一致。随后执行theme policy finishStyles和Off即时收敛/移除workspace-motion状态，再浮动/停靠往返并检查composition parent无环、作品像素/历史/revision不变。保持原默认/浮动/嵌套组测试及误差，不新建目标、不改生产算法。该序列补组合覆盖，仍不当成真实硬件混合DPI/长期使用验收。

当前唯一正式构建ui-motion-custom-combination-build.log，exec session32721；此前文件进度构建与验收均已结束。外部非18×9开关素材继续需要明确适配，尚未修改或宣称完成。


自定义组合验证完成：ui-motion-custom-combination-build.log正式Release成功，ui-motion-custom-combination-validation.json实际quick-command1×/2×均exit0。保留原默认布局/浮动拖动/嵌套合成/控件输入断言，新加入的自定义改宽/快速重定向/最终全panel及canvas几何/主题策略清理/Off移除状态/浮动后重停靠/父链无环/作品历史隔离也通过。不把finishStyles策略验证冒充全部真实主题或硬件矩阵。

外部开关契约已从switch-component.md、switchToggleBounds和Skin素材加载核对：用户批准的原生布局是固定18×9，既有外皮只提供四态整图，没有任意thumb几何接口。继续保留无法识别时整图原绘制，不能凭尺寸猜裁切。当前仅扩展原switch-check，使用原四态素材加透明边成20×11的测试夹具，核对未知几何不进入独立thumb动画、四态原渲染像素/透明度166完全不变、无猜测Timer、切回标准皮肤恢复。未改生产素材或发布外皮格式，也不宣称任意外皮独立滑块已支持。当前唯一正式构建ui-motion-external-switch-contract-build.log，session65698，尚待实际运行。


外部开关回退验证完成：ui-motion-external-switch-contract-build.log正式Release成功，ui-motion-external-switch-contract-validation.json实际switch1×/2×均exit0。保留标准开关输入/四态分解/半程/反转/透明度/主题断言，新四态未知尺寸逐像素回退与切回标准分解均通过。这里只证明用户既定18×9动画和外皮原整图兼容，没有新增或声称任意皮肤独立thumb几何支持；该能力若需扩展仍是明确边界。

本轮自定义组合及外皮回退的构建/运行句柄均已结束。当前明确待迁的实际UI消费者是精灵表layout/sprite/output完整原生控件，特别是输出文件名/目录/文件开关与页面body；原有右键菜单已承接部分动作，不代表原面板字段全部迁完。后续继续按实际SpriteSheetExportDialog及对应命令/测试集中承接，不把隐藏控件视为删需求。真实混合DPI/硬件/长用仍归整软件替换验收，整体INCOMPLETE。


精灵表实际消费者已承接：layout/sprite/output三页body、原生下拉／数值／输出字段与其现有section动画归属通过quick-command2×，临时文档预览及真实文件冲突／失败生命周期也已接入并定向通过。此前“精灵表输出控件完全缺失”不再作为当前状态。该段当时记录的共享文档32768准入与宽图差异，已由sprite-sheet-pages-migration-20261122.md的2026-11-23最终功能路径核对取代：已登记精灵表路径完成定向迁移验收，保留64Mi像素预算、最大预算压力及真实设备/长期组合边界。后续PNG两类标准解码决定和52样本结果见png-standard-decoding-20261126.md。不再将已修正的宽图准入列为当前待实现功能，也不扩大为全软件完成。
