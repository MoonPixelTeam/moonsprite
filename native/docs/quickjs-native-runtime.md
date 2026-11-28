# QuickJS 原生扩展执行

2026-11-19 用户明确决定“采用 QuickJS＋原生界面映射”，解除此前执行器路线待决定项。仍遵循禁止 WebView2、功能必须有实际承接证据的规则。

2026-11-20 用户进一步明确：界面以 Aseprite 式宿主 API 复用软件原生组件；旧 HTML 仅作功能与脚本来源，不建设通用 HTML/DOM/Canvas/媒体浏览器环境。设置字段、窗口动作或绘制需求按实际功能映射为原生控件/API，见[范围决定](scope-decisions-20261120.md)。

## 本阶段范围

固定 QuickJS-ng 0.11.0，MIT 许可及归档SHA-256见 THIRD_PARTY.md，依赖由 bootstrap-quickjs.ps1 校验。每个扩展独立runtime/context，核心不加载libc/OS模块。直接复用 ExtensionRuntimeHost.tsx runtimeBootstrap，不重写API/Promise协议；保留256请求/300秒超时。原生队列传递请求/响应/事件，storage.set保留执行器JSON.stringify的精确字符串，继续由SessionHost执行身份、权限、存储配额、资源声明和代次检查。异步network响应沿用现有worker与取消。

原生兼容层提供window自身、Event/CustomEvent、事件监听、parent消息、函数定时器和console；Promise/microtask/JSON/Map/Set/TypedArray由真实QuickJS执行。没有伪造DOM、Canvas或媒体实现。提取自包含HTML的内联classic/module脚本，跳过CSP禁止的src脚本和非JS数据脚本；注释、带引号属性及raw-text元素不执行内嵌伪script。模块不能导入外部/本地模块。

正式编辑器使用现有发现快照启动/替换/停用VM，绑定现有菜单/设置会话，实际runtime命令可调用原生工作区/颜色/存储/资源/剪贴板/通知/网络/日志服务。原有30ms脚本pump消费任务；空闲不扫描目录。每次新发现核对入口mtime，禁用/删除清理session；相同签名失败不盲重试。已有project/clock订阅复用。

## 必要适配与限制

浏览器原先运行在独立iframe；原生每VM64MiB堆/512KiB栈，每次入口100ms、事件20ms中断，任务泵使用调用方时间预算，超时停止会话并清理宿主。不是旧版无期限脚本的时序等价保证。队列最大512项/出站20MiB、定时器最多4096，防止UI线程无界积压；消息大JSON解析/序列化仍同步。定时器仅接受函数，不执行字符串代码。

原生 `dialog + component:form` 已接通独立 QuickJS 逻辑页与既有 FormWindow/WindowRouter，见下节。旧设置页的实际配置功能、覆盖层和非form窗口需按具体原生控件/API需求继续核对；通用HTML/DOM/浏览器环境不是迁移目标，不能把API方法名可查询当作窗口已能显示。状态差分 editor-event、输入捕获、30秒时钟和语言变更已接通。drawing/fill、画布采样结束和导出成功通知已接入实际完成分支；调色板、颜色控件、预览和参考图采样通知已在后续面板阶段接线；文件拖入已接通下面的原生入口；核心会话已有对应协议。入口文件读取与初始64MiB内存准入仍在UI启动阶段，不作全链路无阻塞声明。

## 验收

真实QuickJS+旧引导脚本+SessionHost夹具已验证Promise/Unicode/极小双精度/安全整数存储、权限拒绝、隔离、预加载与持续命令回调、locale/files事件、定时器、任务以及死循环中断。最终 Release 构建成功；正式主题/指针下 --script-entry-check 实际退出0，覆盖真实发现/activate、菜单命令落盘、停用/重启。文档与源码覆盖不等于全部迁移完成。

## 原生表单窗口接线

直接复用 ExtensionWindow.tsx 的窗口 bootstrap，仅删除隐藏逻辑页不适用的 DOM 主题/指针钩子；保留 window.id、Promise 请求和 onMessage 参数习惯，不能用 runtime 的单对象参数API替代。每个表单另建隔离VM，native presenter复用已有 FormWindow 控件、FormState 全视图/action/values/requestId往返、忙碌、文件/图片/嵌套弹窗及重试。UI动作排队，不在控件回调内执行JS或销毁窗口。资源声明、扩展身份、存储配额和精确 JSON 字符串仍由既有原生模块处理；窗口桥 storage/resources 与 Runtime 权限入口保持旧版区别。

宿主管理尺寸，根窗口按旧版560×600默认值与统一原生缩放实现，复用ModalGeometryPreferences按扩展和窗口ID持久化，嵌套弹窗复用现有记忆。窗口主动ui-state、原生输入与按钮、JS确认后清草稿/解忙碌、Runtime双向消息、重试模型重置、JS关闭和禁用清理均有定向真实VM夹具。assets API已接入下面的独立持久化事务；现有非form/overlay入口仍明确报未迁移，后续仅按实际功能补宿主原生能力，不显示近似HTML。

## 窗口素材持久化

窗口桥 assets.get/set/remove 复用旧版参数和校验：键非空、无控制字符、UTF-8最多160字节；value必须字符串，UTF-8单素材最多8 MiB、每扩展最多64 MiB，替换排除原记录。Windows系统 winsqlite3 提供事务存储，独立 extension-assets.sqlite 与配置存储分开；BLOB保留UTF-16，包括未配对代理项和NUL，配额采用旧版TextEncoder替换规则计数。BEGIN IMMEDIATE 将元数据配额查询与写入放在同一事务；超额/写入失败回滚，跨窗口/连接共用数据库事务。不把所有素材读入内存后重写配置文件。

异步Promise/FIFO worker承接IndexedDB异步执行，数据库创建/读写/锁等待不在UI线程；关闭或重试丢弃陈旧回复，已交给事务的写入可完成，与旧页关闭后数据库事务独立一致。无libc/文件系统API向扩展开放。为合法8 MiB字符串的JSON转义留空间，窗口VM上限256 MiB、窗口出入站队列128 MiB；Runtime VM仍64 MiB/20 MiB。worker总待处理256 MiB/512项、每页256个素材请求为明确原生准入边界，单个脚本100/20ms及任务预算仍适用，不作无限时序等价声明。

## 正式编辑器状态与输入观察

已有 SessionHost/EditorEventSubscription 直接连接正式Editor。订阅建立时捕获当前小型标量快照，仅有活动events订阅时refresh及脚本泵观察全部活动/非活动会话；无订阅时不构造工程快照。扩展发现发布时单次取基线，沿用workspace-extension-events.ts顺序比较工程、内容版本、工具类别、图层、帧、播放、选择身份、颜色及视图。SelectionMask由Document selectionRevision承接对象替换身份，不复制蒙版；文件路径仅用于opened布尔值，不发送路径。工具子类型归入旧版ToolId类别。视图比较对应原生已有zoom/pan/rotation/mirror/grid/iso/luminance/repeat/selection显示字段，原生尚无字段不伪造事件。

UI message filter承接全窗口pointerdown/move/wheel和keydown捕获，在原生控件处理前只排队事件；指针复用500ms门限，键盘逐次发送，销毁时移除filter。每扩展从订阅建立开始30秒一次clock，迟到仅发一次、不追赶；修正此前每次30ms脚本泵误发clock的问题。语言从现有preferences catalog索引映射zh-CN/en-US/ja-JP/ko-KR/fr-FR/de-DE/es-ES/pt-BR/ru-RU，首次加载与后续变化共用既有locale协议。

## 正式文件拖入

复用 extension-file-drop.ts 与既有 FileDropRouter：只接受声明后缀（io权限）、优先第一个注册者、只向扩展发送 basename 和 bytes。Editor DropMessage 在笔刷库/GIF时间线/普通文档之前认领扩展文件，复用既有路径归一化，统一一次每批去重和1秒重复事件去重；未注册未知路径过滤。未匹配文件保持顺序与原位置回流原生路由，不再次命中扩展或重复去重。匹配文件即使读取失败/超过12 MiB也被认领，不误开为文档。

使用既有 FormFileReadTask 后台队列逐项读取，每64 KiB检查取消与12 MiB上限，读取后用原注册对象身份再次核验。扩展停用/重注册使旧读取不再投递。Editor保存/其他弹窗期间扩展存储、网络和文件读取泵仍运行；正常文档入口继续由原有忙碌守卫管理。UI widget property持有会话回调，停止时失效，陈旧异步回流不访问已销毁Editor。

files-dropped入站保持原始二进制，按每次泵的时间预算直接向QuickJS构造普通number[]，完成前不向JS发布，保留旧 Array.from(Uint8Array) 与 structured clone 可观察数据类型、属性和字节；不经WinRT逐字节JSON数组和大字符串解析。支持真实12 MiB边界；收到文件时此VM堆上限调整至512 MiB以容纳普通JS数组，待构造二进制队列64 MiB。异步读取在之前二进制事件未发布完毕时等待，合法连续投递不会因该队列上限被丢弃。上限与延后构造是禁止浏览器后必要的原生适配，未暴露任意路径读取API。

## 历史与保存操作通知

正式 requestHistoryAction/applyHistoryAction 在真实历史位置变化后发送 history.undo/history.redo，空历史、原位置跳转和局部预览/浮动取消不发送。历史面板跳转继续使用已有setHistoryPosition回放，再按经过条目数发送对应事件，承接旧版setHistoryPosition逐次undo/redo的通知计数；不替换历史或性能实现。

前台/后台保存统一 completeSaveJob 在文件写入结果被接受后发送 document.saved editor-event，projectId使用保存所属工程身份，detail.fullySaved使用既有exact版本校验结果。较旧快照已写入但当前又有修改时发送false，失败/取消/只点击保存而无写入完成不发送。这与既有dirty转clean触发的document-saved事件是旧版两种独立协议。验收使用正式异步磁盘保存及实际写入后接收的旧快照分支。

## 绘制、填充、画布采样和导出通知（2026-11-20）

继续上次中断的接线。复用 workspace-recording.ts 的 stroke 成功分支，普通笔画、Shift 连线、自由瓦片源连线、喷枪、平滑和液化在真实提交后发送 drawing.completed，并保留工具类别 detail.tool。桶填充及前景/背景填充命令沿用旧版独立 fill.completed 分支；未修改和取消不发送。普通形状和渐变不据工具名称额外推断 stroke。

ExtensionRuntimeHost.tsx 监听的是采样 completed，而非每次 sampled。原生画布采样释放发送一次 color.sampled，跨画布 intent 点击直接完成；重复 finish、Escape 和失焦取消不发送，颜色更新继续复用已有逻辑。本批原先未覆盖的参考图、颜色/调色板及预览入口，已在下文面板阶段补齐；本段原有验收仍仅代表画布范围。

export-complete 沿用成功写入分支，覆盖静态图、动画、帧序列、图层/切片批量、精灵表文件、ASE/PSD 与脚本导出；取消和失败不发送。批量在捕获开始时记住源工程身份，脚本及 ASE/PSD 使用原有导出源身份；format 保留 png-auto/png-rgba/png-sprite-sheet 等旧版协议值。验收：正式 Release 构建成功；--script-entry-check --operation-events-only 和完整 --script-entry-check 均实际退出 0，覆盖真实 QuickJS 表单、事件落盘、普通笔画成功/无变化/取消、桶填充及前景填充、画布采样释放/重复结束/Escape、帧序列导出成功与取消、扩展停用及关闭生命周期。Ctest 的 extension-event-lifecycle、extension-runtime、extension-js、batch-export-task 四项通过。来源覆盖与架构边界检查另行通过；未逐一运行所有工具、导出格式或其他面板采样，不将接线覆盖解释为全功能迁移或完整界面图像验收。

关闭生命周期核对：通知定向用例保留吸管意图到真实编辑器关闭，暴露 LegacyCursors 先于 Desktop/Editor 析构、采样注销又刷新光标的失效引用。Editor 析构入口先解除 refreshCursor_，再按旧顺序清理采样与窗口；不改变运行中的采样/命中行为。

## 其他面板采样通知（2026-11-20）

PalettePanel.tsx 的采样点击直接完成，ColorPanel.tsx 的颜色区域仅在采样激活且实际指针释放时完成；复用已有角色色与色板选择同步，不把采样改成普通选区或拖动排序。默认/自定义临时吸管快捷键及前景色入色板快捷键沿旧规则识别；颜色字段的焦点结束、滚轮和程序性 finishInteraction 不作为采样完成。

PreviewPanel 与 ReferenceImagePanel 继续复用既有点击/拖动采样，独立 samplingCompleted 回调仅在采样释放分支触发，普通平移、失焦、捕获丢失、工程切换和重复释放不触发。参考图浮窗复用同一个 configureReferencePanel 接线。临时吸管状态变化时复用既有 Reference 局部刷新，防止 Alt 松开后面板残留吸管状态。

新增独立验收单元仍由正式 QuickJS 订阅落盘检查，使用软件现有组件与正式颜色/事件逻辑；不复制虚假通知。首轮发现的色板选择断言按 workspace-commands-color.ts 修正；后续真实 Alt 状态残留通过局部同步修复。通知用例执行通过后曾在退出时出现堆损坏，异常栈定位 laf Windows 拖放适配器在 RevokeDragDrop 前已删除。MIT 生成副本改为持有独立 COM 引用、先注销再 Release，注册失败和 HWND 销毁保持引用平衡；上游缓存未修改。最终正式 Release 构建退出 0；正式主题/指针下 --script-entry-check --operation-events-only 实际退出 0（2.61 秒），覆盖真实扩展事件落盘及上述正向/取消用例。对同入口做一次异常跟踪，实际退出 0，未出现访问违规、堆损坏或 fail-fast；这不是通过多次绿色运行掩盖此前失败。来源覆盖 1059 项、638 源码编辑器边界及 diff 检查通过。没有新增整套核心测试、完整 Lua 回归或人工图像验收；整体功能迁移仍未完成。

## 原生素材处理与宠物包加密（2026-11-20）

实际来源为 `legacy/scripts/export-pet-package.mjs` 的 `previewSprite`、`combineAnimations` 和 `packageCrypto`，兼容样本为未修改的 `legacy/src-tauri/resources/pets/mooncat.mspet`。只迁移数据处理；宠物元数据、动画名称、槽位、时长和存储回滚继续属于扩展。未修改 legacy 包或引入浏览器对象。

窗口脚本新增宿主 API：

- `moonsprite.crypto.randomBytes(length)`：Promise 返回 Base64 随机字节，长度 1..65536；旧包使用 12 字节 IV。
- `moonsprite.crypto.aesGcmEncrypt({key,iv,data})` / `aesGcmDecrypt(...)`：参数与结果为 Base64，密钥 16/24/32 字节、IV 12 字节；加密返回密文后接 16 字节认证标签，与旧版 WebCrypto 默认输出兼容。认证失败以 Promise 拒绝返回，不产生部分明文。
- `moonsprite.images.inspect(src)`：验证 PNG data URL 和实际解码，返回 `{width,height}`；无本地路径或网络读取。
- `moonsprite.images.preview({src,frameWidth,frameHeight,frames,mirrored})`：返回 PNG data URL。调用方按原 `IDLE` / `idleFrames` / 全帧顺序传入候选帧；宿主选择非透明像素最多的帧，相等保留首个，透明裁边后在 96×96 中按 88px 内容框等比最近邻绘制，可水平镜像。空候选或全透明素材生成透明预览。
- `moonsprite.images.compose(parts)`：每项为 `{src,frameWidth,frameHeight,frames}`，保留 parts 和帧索引顺序，允许重复帧；输出 `{src,frameWidth,frameHeight,frameCount}`。帧宽高取最大值，水平居中取 floor，底部对齐；不插帧、不重采样时长。最多 32 段、1024 帧、16000000 像素，原限制保留；单段也可提取/重排指定帧。

WinRT 加密和 Skia 解码/绘制/编码在单一有界 FIFO 后台工作器执行。复用 FormImage 的 512MiB 全局图片预算；合并操作先一次预约输出和最大单个源图的工作量，再逐个解码，避免持有部分预算再相互等待。页面关闭、重试或错误取消所属任务，取消可打断预算等待，已在运行的系统解码/加密完成后丢弃结果；工作器不持有窗口或 Editor。队列最多 256 项/128MiB UTF16 输入，每窗口最多 64 个待完成请求，单请求 JSON 24Mi UTF16 单位。PNG data URL 沿宠物素材 8MiB 上限，密文输入允许认证标签附加长度。这些是新增原生调用的工作内存边界，不声明全部旧浏览器脚本可原样运行。

验收状态：新增 extension-media 定向运行已通过，涵盖 AES-GCM 公开零密钥/IV 测试向量、认证标签损坏、真实旧月猫包解密和 PNG 尺寸、非空预览/镜像 alpha/边距、空候选/无效帧、按 2/0/2 提取帧后可见像素一致，以及真实 QuickJS 窗口调用到异步原生处理后返回 ui-state、错误拒绝和关闭清理。唯一正式 Release 构建退出 0；正式主题/指针下 --script-entry-check --operation-events-only 实际退出 0。最终 CTest extension-media 与 extension-form-image 两项通过（合计 0.39 秒），含全局图片预算占满时取消仍可结束。CTest 中文绝对路径首次触发夹具窄字符参数错误，改为 Windows 宽字符入口后通过。来源覆盖 1063 文件、641 源码/285 目标架构边界与 diff 检查通过。内部 legacy 复用按 MoonSprite Source-Available License 1.0 第2节，Skia 沿现有依赖许可，不新增第三方实现复制。没有修改界面布局或素材，无新增人工图像验收。

明确剩余：此批没有宣称宠物伴侣完成。实际管理资源仍需改写为这些宿主 API，GIF/其他静态格式上传解码、动画完整替换流程、宠物附属显示/命中/拖动/条件播放与提醒仍待接回真实扩展。旧 HTML/DOM/Canvas 兼容层不在范围内。

## 实际宠物管理资源承接（2026-11-20）

已将旧版真实管理脚本的数据操作转换为原生宿主调用，保留原业务与声明式表单；新增 images.decode 与 encoding，复用原子内置扩展更新/启停/卸载记录。来源、GIF重复帧修正、预算适配、运行证据和剩余边界见 [宠物管理迁移记录](pet-companion-native-migration-20261120.md)。此前“管理资源未适配”的历史边界由本阶段结果细化；显示覆盖层和完整端到端容量验收仍未完成。

## 原生宠物显示与输入（2026-11-20）

已通过 sprite 组件将实际宠物脚本接入原生 UILayer、图片工作队列、消息过滤及像素气泡。实际脚本运行时已有 IDLE/撤销动画、拖动/位置、显示切换与停用检查；本轮正式 Release 的 --script-entry-check --sprite-ui-only 退出0，覆盖透明命中、镜像、奇数原点、叠放、弹窗遮挡、捕获与释放，并修复中键被上报为左键的差异。单独检查气泡位图，完整条件/提醒和桌面验收仍未完成。详情及证据见 [原生宠物显示接入](pet-companion-native-migration-20261120.md#原生宠物显示与输入接入)。此前“显示覆盖层未接入”是历史阶段边界，不再表示当前源码状态。

## 时钟本地化与ICO素材（2026-11-20）

新增纯数据宿主API moonsprite.locale.formatTime(timestamp, locale)，在Runtime和窗口VM共用。timestamp为有限的ECMAScript时间范围内毫秒数，locale为合法BCP47标签；固定输出本地时区、语言默认12/24小时制、两位小时及两位分钟。通过Windows SDK icu.h及从系统目录显式加载的icu.dll C接口调用时间模式生成器，jjmm与字段长度选项承接旧版toLocaleTimeString(locale,{hour:'2-digit',minute:'2-digit'})。不模拟Intl或浏览器环境。内置宠物转换仅改写该实际调用，保留半小时判定、去重、模板替换、最近宠物选择及提醒开关。系统ICU版本可能与旧浏览器不同，语言和空白字符由平台语言数据提供，不承诺逐字节匹配所有浏览器版本。

静态素材解码新增SkIcoDecoder，沿用现有Skia、共享预算、192px缩放、PNG输出及单帧125ms。保留原文件选择默认筛选；ICO可从“所有文件”选择，不因格式接入擅自修改旧版入口或提示。后续真实旧版入口核对已确认宠物上传的无MIME Blob拒绝SVG，同字节显式MIME正向对照成功，因此SVG不列为该入口的迁移缺口；证据见[边界核对](pet-companion-native-migration-20261120.md)。参考图SVG属于独立入口，其兼容边界继续保留。

定向Release测试目标构建成功；extension-media、pet-companion-native、pet-sprite-runtime三项CTest通过（8.65秒），覆盖ICO实际PNG载荷的尺寸/透明/可见像素、九语言小时周期/两位数、非法时间及语言拒绝、真实转换包时钟提醒“时钟 13:00”。其余已通过范围不重复扩大；正式产物集成证据见迁移台账的本阶段后续记录。

最终集成已通过唯一正式Release构建与 --script-entry-check --sprite-ui-only。系统ICU采用系统目录显式DLL加载，避免与Skia自带静态icu.lib冲突。最终三项受影响CTest分两轮通过；宠物运行时首轮安装夹具rename拒绝访问，事务回滚后经目录权限/进程状态核对单独复核通过，未增加生产重试，根因仍登记。详细范围及耗时见[迁移台账](migration-plan.md#2026-11-20-宠物时钟本地化与ico解码生产接入)。

## 宠物模块统一收拢（2026-11-21）

原生管理/显示/交互、全部24类条件、提醒与最大包往返已统一接入。最大输入暴露的VM预算与QuickJS大数组/正则/复制执行预算已按实际legacy规则适配，保留20ms脚本中断和128MiB窗口消息上限；窗口VM512MiB与已有文件入站相同。正式程序真实菜单→显示→FormWindow创建落盘→停用清理入口退出0，四项相关CTest通过（43.45秒）。详见[完整模块记录](pet-companion-native-migration-20261120.md#模块收拢与验收2026-11-21)。硬件/DPI/整窗图像/长期替换验收和平台偶发安装失败仍登记，不等于整个扩展领域迁移完成。


## 操作完成通知的当前边界（2026-11-21）

既有绘制／填充／取色／导出通知已接线，早期未接入记录由后续实现取代。本轮补齐自由瓦片实例和源形状／渐变专门stroke事务遗漏，保留普通图层同名工具不增发的legacy区别。真实JS成功／取消／空操作／导出文件系统失败检查及受影响入口通过，详见[操作完成通知模块](operation-completion-migration-20261121.md)。定向事件链不是全格式导出或整个扩展领域的替换验收。


## 实际 Hello Runtime 示例（2026-11-22）

旧文档示例的manifest和runtime业务已复用，原生资源仅声明component:form并映射窗口段落／关闭按钮；真实正式菜单、设置对话框、ready／ping握手、设置实时更新、重开、重置、停用链路已通过。安装和列表不再误报Runtime执行器未接入；通用HTML/DOM仍不支持，旧窗口需映射原生组件。详见[完整模块记录](hello-runtime-native-migration-20261122.md)，含已观察到的Fusion月亮Emoji缺字与验收边界。


## 2026-11-23 Lua / MSE 能力查询收拢

移除 document.create／io.export 的过时禁用名单，直接复用旧版 mse_api.rs 的逐方法能力与查询；原生已有工作区新建和实际导出宿主不改行为。唯一正式构建成功；lua-script-runtime、lua-script-invocation、lua-runtime 三项31.61秒通过；正式 --script-entry-check 在新增能力断言后完成新建／12格式导出及原有取消失败流程，19.345秒exit0。详见[模块记录](mse-capability-alignment-migration-20261123.md)。仅完成能力查询与已接入宿主对齐，全部API组合、Aseprite兼容及全软件替换验收仍INCOMPLETE。


## 定时器注册时钟（2026-11-24）

实际旧版 ExtensionRuntimeHost.tsx runtimeBootstrap 的请求超时及扩展脚本定时器，均从 setTimeout/setInterval 调用时起算。原生模拟器此前使用上次 __moonTick 的时间；在VM空闲一段时间后由宿主消息回调注册短延时，会在紧接着的pump提前触发。现在捕获由宿主提供的 steady_clock 读数计算初次到期时间；消息泵的到期快照、重复调度、取消、参数传递和预算保持原有实现，不提供通用浏览器兼容层。

运行时和窗口VM均验证：先pump后空闲90ms，宿主消息注册60ms定时器，立即pump不执行，等待80ms后仅执行一次；clearTimeout取消、回调参数及自取消interval也通过。正式Release与extension-js-tests构建成功；完整extension-js CTest25.10秒通过，正式 --script-entry-check --operation-events-only5.605732秒exit0。没有新增人工界面截图，全部扩展兼容仍未完成。


## 窗口请求失败与重试清理（2026-11-24）

原生窗口桥接序列化／投递抛错时，Promise已拒绝但pending Map仍保存其闭包。复用旧版主Runtime bootstrap已有的try/catch清理，窗口发送失败立即删除pending请求。窗口采用与原生主Runtime相同的256个待响应请求预算，超过后明确拒绝Promise，不占用宿主队列；这是原生有限消息队列的必要适配，不新增浏览器兼容层或自动重试。宿主正常／错误响应仍按原顺序先删除pending再resolve/reject，窗口关闭和重启继续整体销毁VM。

实际窗口VM连续300次循环对象序列化失败后，256个合法请求仍全部发出，第257个明确拒绝；交替成功／失败宿主响应后256项均结算且后续请求可发送。完整extension-js同时保留真实窗口表单重试、消息、存储、关闭和停用检查。正式Release及测试构建成功，extension-js25.10秒通过；正式操作事件入口6.160510秒exit0。来源和差异检查通过，无新增人工截图；整体扩展迁移仍未完成。


## 运行时与窗口 console 级别（2026-11-24）

旧版 console 的日志级别由浏览器保存；原生前置脚本已有level字段，但窗口消费处固定转为error，主运行时则走通用report回调，正式宿主把普通日志当作操作状态。现在两路均转发到 DiagnosticServices.console，保留 log/info/warn/error/debug 及固定扩展身份前缀。未连接console的嵌入宿主保留原log回调回退；正式宿主使用现有OutputDebugString链路，普通console不额外触发状态提示。显式diagnostics.log请求和未处理异常的记录／状态／失败逻辑未改。

真实runtime与实际form资源各输出五个级别，逐项确认级别／身份／只交付一次、无状态report重复，保留握手、存储、重试、关闭和停用流程。正式Release及extension-js-tests构建成功；完整extension-js25.34秒通过，正式操作事件入口6.380583秒exit0。来源和diff通过，无新增人工截图；本记录不宣称完整诊断或扩展领域迁移完成。


## 嵌入窗口宿主契约（2026-11-24）

核对实际 ExtensionWindow.tsx 的 embedded 分支：startDrag与setCursorPolicy本就成功返回null；getBounds/getHostBounds/getPointerPosition/setBounds/setHitRegion由宿主管理而拒绝。保留这些旧版行为，不能将既有空操作擅自变为新窗口控制功能。实际form VM逐项检查上述返回，诊断事件验证message/level/windowId；窗口diagnostics.log控制台前缀补上认证的扩展／窗口ID，保持旧版info输出及2000字符截断。

正式Release和extension-js-tests构建成功。首轮extension-js在既有生产观察器检查失败，未到新增form契约；原输出只有概括错误。已增强该断言输出首个实际错误，未放宽断言，随后完整25.20秒通过；首次失败未复现且原因未确认，不能声称修复。正式操作事件入口5.737027秒exit0。来源和diff通过，无新增人工截图，整体仍INCOMPLETE。


## 原生事件监听器交付（2026-11-24）

旧Runtime和窗口bootstrap使用浏览器事件分发：某监听器抛错会被报告，但不会中断其余监听器；分发时新注册的监听器不接收本次事件，已移除的监听器跳过。原生适配此前直接遍历Set并执行回调，异常中断分发，新加监听器立即收到当前事件。现在对本次监听器取快照、执行前检查是否仍注册，单个回调异常按console.error报告后继续。未实现通用DOM兼容。

真实Runtime与窗口VM均覆盖异常、移除、延后新增和后续分发顺序。唯一正式Release及测试构建通过，完整extension-js25.09秒通过，正式操作事件入口5.724386秒exit0。此前观察器偶发失败原因仍未确认，本次修复不能作为其根因结论。来源及diff通过，整体迁移仍INCOMPLETE。


## 停用清理异常隔离（2026-11-24）

沿用既有 SessionHost::Session::stop 的全部清理后报告首错规则，补齐 JsForms 与 JsSession 外层：呈现器 close 抛错时仍关闭其余呈现器、释放页面和VM、取消页面任务、注销会话事件／命令／文件拖放。显式stop最终重新抛出首个错误，重复stop不重复关闭；析构路径捕获异常，避免析构抛错终止程序。

实际扩展打开表单并注册文件后缀，再用抛错呈现器关闭，验证错误可见、呈现器已析构、文件拖放与命令已注销、重复停用安全以及同ID重新启用。唯一正式Release及测试构建成功；完整extension-js25.18秒通过，正式操作事件入口6.141016秒exit0。无新增人工截图；此前观察器偶发失败原因仍未确认，整体迁移仍INCOMPLETE。


## 正常关闭的异常清理（2026-11-24）

正常关闭此前在presenter.close返回后才从pages移除；回调抛错会留下页面，外层停用再次close。现在先移除页面所有权，再分别执行router关闭和presenter关闭；继续处理本轮其它待关闭页面，最后报告首个错误。页面离开作用域即取消任务并销毁VM，不重复调用外部close。

抛错presenter夹具同时覆盖正常窗口关闭和整个会话停用，验证一次close／析构、错误报告、命令与文件拖放注销、重复stop安全和同ID重新启用。唯一正式Release及测试构建成功；完整extension-js25.30秒通过，正式操作事件入口5.876633秒exit0。无新增人工截图；此前观察器偶发失败原因仍未确认，整体迁移仍INCOMPLETE。


## 原始执行错误保留（2026-11-24）

JsSession 的启动和执行错误分支此前直接调用清理；清理再次抛错会覆盖原始异常，使error()与外部收到的错误不一致。现在错误分支保存并重新抛出原始异常，loadFailed和stop仍执行，但次级清理异常不覆盖首错。显式stop仍按已登记契约报告清理首错。

实际命令回调的console宿主抛出原始错误，同时presenter.close抛出次级错误，验证外部异常与error()一致、一次关闭／析构、命令和文件拖放注销、重复停用安全及同ID重启。启动清理分支本轮为源码核对，未新增双异常启动夹具。正式Release及测试构建成功，完整extension-js25.84秒、正式操作事件入口5.796676秒exit0。来源及diff通过，无新增人工截图，整体迁移仍INCOMPLETE。


## 启动生命周期（2026-11-24）

生产协调器在启用或重载时创建新的JsSession。会话start此前可重复执行脚本，停止后再次调用还会访问已释放VM。现在每个实例只允许启动一次，重复启动明确拒绝且保留活动状态，停止后启动明确拒绝且保留原失败详情；重新启用仍创建新会话，不复活已失效令牌。

实际VM覆盖语法错误与启动中抛错、已排队主机写入不落盘、预载命令清除、旧令牌拒绝、重复stop及新会话命令交付。正常运行的重复start不会重跑脚本或注销命令。正式Release及测试构建成功，完整extension-js25.22秒通过，正式事件入口6.051711秒exit0。来源及diff通过，无新增人工截图；整个扩展领域仍未完成。


## 2026-11-24 扩展窗口替换失败回滚

来源：`legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx` 的单嵌入对话框替换、`ExtensionWindow.tsx`，以及原生 `WindowServices::open` 先成功再发布契约。原生候选呈现器与 VM 创建后，旧呈现器关闭抛错会导致候选未经显式关闭便析构；现在失败分支显式关闭候选，保留首个异常。旧页面仍由原会话持有，后续替换成功后释放。

唯一正式 Release 和 extension-js-tests 构建成功。新增实际 SessionHost → WindowRouter → JsForms 用例检查旧窗口保留、候选关闭及销毁、原错误、随后重试与最终清理；夹具首次漏写必需的 runtime 权限，补齐后完整 extension-js CTest 25.38 秒通过。无人工图像验收。

正式 `--script-entry-check --operation-events-only` 13.957 秒 exit1：扩展存储 ReplaceFile Win32 1175。独立 extension-storage 在连续写入序列18复现相同错误，失败保留的内存／磁盘一致断言未另报错。该问题已在来源台账 storageMutation20261111 登记，当前未修改存储实现；未定位外部占用或底层原因，不以重跑通过掩盖。窗口回滚定向证据成立，正式入口验收受阻，整个扩展领域与整体迁移仍 INCOMPLETE。


## 2026-11-24 扩展存储单次原子提交

定位到旧原生路径先调用公共原子写入器将 temp 重命名成 staging，再由 ReplaceFile 发布 staging，重复提交同一新文件。独立 Windows 探针直接写入／刷盘／替换／重开64次通过；加入第一次 MoveFileEx 后，第29次 ReplaceFile 复现1175，旧值与 staging 均保留。该对照缩小了触发条件，未确认外部过滤器或 Windows 底层根因。

复用公共 atomic_write.h 与 system_atomic_file.cpp 的创建、分块写入、刷盘、关闭、错误和临时文件清理，新增快照发布变体；扩展存储只写一个未发布临时文件并提交一次。已存在目标仍用 ReplaceFile 保留 delete-sharing 旧读取快照；缺失目标仍使用不覆盖其它写入者的 MoveFileEx。其它调用方原有 MoveFileEx 提交不变。内存只在磁盘提交成功后更新；无自动重试、删用户数据或降低配额。

唯一正式 Release 与两个测试目标构建成功。extension-storage 1.41秒、atomic-write 0.19秒、完整extension-js 25.32秒均通过；正式 --script-entry-check --operation-events-only 5.926秒exit0。旧快照新增逐字节检查，原占用目标set/remove拒绝、失败保留旧值／清理／同实例解锁重试、32次连续保存重开均通过。该结果补充并解除上一窗口回滚阶段的当前正式入口阻断；不将一次通过扩大为所有Windows文件竞争已解决。无新增人工图像验收，整个扩展兼容及整体迁移仍 INCOMPLETE。

补充：实际执行 legacy extensionStorage 与原生存储 oracle，命名空间、精确配额、非法键拒绝与UTF16顺序对照通过；来源1178文件／快照及diff检查通过。


## 2026-11-24 网络方法与正文边界

实际 legacy ExtensionRuntimeHost.tsx 将 network.fetch 的 method/body 交给 fetch；其请求方法遵循HTTP token校验，拒绝CONNECT/TRACE/TRACK（大小写不敏感），仅将DELETE/GET/HEAD/OPTIONS/POST/PUT规范化为大写，自定义方法保留大小写。原生此前只比较大写GET/HEAD，小写get可能绕过正文准入。现于创建HttpRequestMessage前完成相同校验与规范化，规范化后的GET/HEAD拒绝包括空字符串在内的正文。

使用Node Request核对常见大小写、非法方法和正文拒绝；实际本机HTTP服务验证非法请求没有到达服务器、标准方法线上拼写、自定义pAtCh大小写及小写post的payload。唯一正式Release与extension-network-tests构建成功，完整extension-network CTest28.86秒通过，保留原GET/POST/status/header、2MiB边界、15秒超时、停用取消与跨会话隔离检查。未请求外部HTTP端点，未新增人工界面验收。来源1178文件／快照和diff检查通过；整体迁移仍INCOMPLETE。


## 2026-11-24 网络重定向与正文契约

来源为 legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx 的 network.fetch：默认跟随重定向、credentials omit、字符串正文、15秒总超时和2MiB响应上限。原生Windows自动处理POST301时实际返回“HTTP重定向请求必须由用户确定”。现在关闭系统自动跳转，由现有worker在同一deadline/cancellation内跟随301/302/303/307/308；POST在301/302转GET，303将非GET/HEAD转GET并去掉正文，307/308重发原正文，最多20次跳转。每跳保留HTTP(S)限制并拒绝URL内凭据；初始URL也在联网前拒绝凭据。

本机HTTP实际验证十种POST/PUT跳转、20/21次边界、UTF8/NUL正文、字符串Content-Type、跳转Cookie隔离、HEAD/204空正文和URL凭据拒绝。Node fetch本机对照确认方法/正文转换表。首轮Content-Type断言纠正了分号后的合法空白；随后复现原生301错误，再修复，未把夹具失败当成产品问题。完整extension-network30.49秒通过，保留原方法、响应大小、超时、取消和跨扩展隔离检查。唯一正式Release构建成功；来源1178文件/快照与diff通过。无外部HTTP请求或新增人工UI验收，跨源浏览器CORS等完整等价不由本检查证明，整体迁移仍INCOMPLETE。


## 2026-11-24 扩展窗口资源权限完整链路

实际来源：legacy/src/renderer/src/components/extensions/ExtensionWindow.tsx 的初次readExtensionRuntimeResource和resources.read；legacy/src-tauri/src/platform_extensions.rs的read_enabled_runtime_resource先调用ensure_extension_runtime_permission(resources)。原生过去直接用候选目录读资源，漏掉该权限，且旧测试误将无resources的窗口加载/读取成功当成正确行为。

现首次加载、窗口重试和脚本resources.read均在目录IO前核对resources权限；未授权窗口使用现有加载错误界面，脚本不执行。授权窗口仍保留独立存储/assets及原读资源流程。修正正式入口、媒体与生命周期测试的授权清单，不对用户扩展自动授予权限。

完整extension-js25.28秒、extension-media0.26秒通过，实际无权限窗口首次/重试报错且存储副作用未发生、授权读取/重启/关闭保持；唯一正式Release构建成功，正式 --script-entry-check --operation-events-only6.774秒exit0。中间测试断言wchar/char32类型错误已纠正，不计通过。来源1178文件/快照及diff通过，无新增人工图像验收；整体功能迁移仍INCOMPLETE。


## 2026-11-24 窗口能力声明与实际呈现器

旧版 ExtensionRuntimeHost.tsx 固定报告native/dialog/overlay。用户确定的原生宿主子集及EX-005要求能力发现反映实际实现；原生此前即使没有呈现器，也报告全部三类。现由当前活动WindowRouter的呈现器列表提供windowPresentations，再按windows权限过滤。未连接、停用或断开时返回空列表。通用具备完整回调的服务默认保留三类型；实际QuickJS表单工厂只声明当前dialog/overlay，无工厂返回空列表。不改变实际窗口创建路由、权限或调用失败语义；各类型仍有form/sprite组件子集约束，不代表任意HTML窗口可用。

能力检查0.07秒、完整extension-js25.94秒通过，覆盖未连接、连接、子集、权限排列、停用/断开及真实JsSession绑定。唯一正式Release构建成功，正式 --script-entry-check --operation-events-only7.185771秒exit0。来源1178文件/快照及diff通过，无新增人工图像验收，整体迁移仍INCOMPLETE。


## 2026-11-25 扩展快照原子重命名

[模块证据](extension-snapshot-publication-migration-20261125.md)：独立直接Flush→ReplaceFileW在第201次复现1175，说明单次提交仍可能失败；MoveFileEx无法承接保留旧读句柄。已有目标现用FileRenameInfoEx POSIX一次原子发布，新文件仍保留原不覆盖／写穿透MoveFileEx。保持失败回执、旧内存与旧快照、只读和不允许删除共享的占用保护，无重试／先删目标／配额变化。512次真实小文件序列、原有存储边界、完整extension-js和共享atomic-write检查通过；唯一正式Release构建成功，正式operation-events-only4.1073639秒exit0，解除前轮服务审核记录的当前观察器阻断。其它工程／图片／恢复提交路径不变，具体过滤器／内核原因不作已查明声明；全迁移INCOMPLETE。


## 2026-11-25 Runtime代际重载与启动清理

[生命周期模块](extension-runtime-lifecycle-migration-20261125.md)补齐实际旧版同ID同版本替换重载：用既有目录列表修订区别新StoredExtension对象，保留同列表／切语言不重启和关旧窗口后再启动。双真实扩展隔离、失败修订不盲重试、新列表恢复、禁用／移除／重新启用和失效令牌检查通过；start的WinRT错误按原错误清理并重抛，待写宿主请求不执行。三项旧版测试、生命周期CTest及正式Hello Runtime示例入口通过，正式产物已更新；全部扩展和整体迁移仍INCOMPLETE。


## 2026-11-25 Runtime／窗口UTF16消息往返

[消息模块证据](extension-wire-migration-20261125.md)：四处回执／窗口事件编码复用原javascriptJsonUtf8，修复孤立代理被U+FFFD替换及诊断切断代理对后的数据丢失。22组真实旧bootstrap／storage对照在原生同步／异步／存储／双向窗口与诊断中通过，停止后回执不进入新代际；原完整extension-js及正式Hello Runtime检查通过。协议与预算不变，JSON子集不扩展为通用structuredClone／DOM兼容；整体迁移INCOMPLETE。
