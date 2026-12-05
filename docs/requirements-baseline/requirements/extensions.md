# 脚本与扩展语义需求

中文；返回[需求基线](../README.md)。

本页为规范候选，适用公共规则 [CO-001](core.md#co-001) 和[验收协议](../acceptance.md)。证据状态不代表本轮运行测试通过。所有未列出的参数默认值不得由实现者猜测，须进入[参数与冲突台账](../compatibility.md)。

2026-11-20 用户明确：扩展界面按 Aseprite 式宿主 API 复用软件原生组件。旧 HTML 只作为功能证据，不要求通用 HTML/DOM/浏览器兼容，具体承接与边界见[范围决定](../../scope-decisions-20261120.md)。

<a id="ex-001"></a>
## EX-001 安装、启停、卸载与贡献

- **目的与前置**：合法扩展包。
- **输入、参数与范围**：包清单、命令、菜单、面板、资源、权限、版本。
- **作用对象**：扩展隔离配置与宿主贡献。
- **成功结果与不变量**：保留 sideload；验证路径/大小/数量/ID；启用只挂载一次、禁用释放；更新失败旧版仍可用。
- **预览、确认、取消与历史**：安装和布局不进入作品历史；扩展文档修改走 CO-001。
- **保存重开**：独立扩展存储；兼容列表标明实际能力。
- **失败与边界**：拒绝穿越、符号链接、未知权限；有权限名不等于实现调用。
- **验收 AC-EX-001**：恶意路径包拒绝；更新失败旧扩展可用；反复启停无重复菜单/事件。再按验收协议检查适用的取消、失败、撤销、重做和保存重开维度。
- **新版承接**：保留功能语义；命令和原生 UI 入口重新设计；不沿用旧模块作为架构边界。
- **证据状态**：文档提取；领域实现和测试入口已定位，逐项分支与参数仍需核验。
- **证据与复核入口**：[docs/extensions/README.md](../../../../legacy/docs/extensions/README.md)；[docs/scripting/compatibility-api.md](../../../../legacy/docs/scripting/compatibility-api.md)；[src-tauri/src/platform_scripts/lua_api.rs](../../../../legacy/src-tauri/src/platform_scripts/lua_api.rs)；[src/renderer/src/store/lua-script-service.test.ts](../../../../legacy/src/renderer/src/store/lua-script-service.test.ts)。领域级定位不等于该测试覆盖本条全部内容。

<a id="ex-002"></a>
## EX-002 Lua 文档事务与 MSE 能力

- **目的与前置**：脚本来源有效，绑定活动文档/层/帧。
- **输入、参数与范围**：Aseprite 风格对象子集、MSE 专属文档/层/帧/调色板/瓦片/切片/样式接口。
- **作用对象**：脚本快照与明确提交目标。
- **成功结果与不变量**：能力发现真实；写入以命令提交；跨文档/过期结果拒绝；当前事务失败回滚，之前已成功事务保留。
- **预览、确认、取消与历史**：一次 app.transaction 一条历史；外部 IO 不伪装可撤销；取消/超时不留半成品。
- **保存重开**：脚本结果正常保存；脚本配置与作品分离。
- **失败与边界**：旧预算 1MiB脚本/64MiB Lua/2秒/2000万指令仅作基线，原生预算需实测；运行错误反馈。
- **验收 AC-EX-002**：事务两步第二步失败恢复第一步；持久回调切文档拒绝；调用只读查询不能偷偷写对象。再按验收协议检查适用的取消、失败、撤销、重做和保存重开维度。
- **新版承接**：保留功能语义；命令和原生 UI 入口重新设计；不沿用旧模块作为架构边界。
- **证据状态**：文档提取；领域实现和测试入口已定位，逐项分支与参数仍需核验。
- **证据与复核入口**：[docs/extensions/README.md](../../../../legacy/docs/extensions/README.md)；[docs/scripting/compatibility-api.md](../../../../legacy/docs/scripting/compatibility-api.md)；[src-tauri/src/platform_scripts/lua_api.rs](../../../../legacy/src-tauri/src/platform_scripts/lua_api.rs)；[src/renderer/src/store/lua-script-service.test.ts](../../../../legacy/src/renderer/src/store/lua-script-service.test.ts)。领域级定位不等于该测试覆盖本条全部内容。

<a id="ex-003"></a>
## EX-003 Lua Dialog 与原生扩展界面

- **目的与前置**：脚本或扩展需要用户输入。
- **输入、参数与范围**：按钮、勾选、颜色、单选、组合框、文字/数字、滑条、修改控件与持久回调。
- **作用对象**：宿主组件和扩展会话。
- **成功结果与不变量**：使用统一像素 UI；回调更新目标快照；界面可见性及动作对应真实结果。
- **预览、确认、取消与历史**：关闭释放回调；作品修改按事务；表单草稿与文档历史分离。
- **保存重开**：设置写扩展隔离存储；布局由软件组件控制。
- **失败与边界**：旧 newrow/repaint/bounds 等限制需明确，不把占位计为已支持；新版不能挂起无反馈。
- **验收 AC-EX-003**：打开对话框、重复修改、取消与关闭；撤销后再次回调取新基线；失效目标不写。再按验收协议检查适用的取消、失败、撤销、重做和保存重开维度。
- **新版承接**：保留功能语义；命令和原生 UI 入口重新设计；不沿用旧模块作为架构边界。
- **证据状态**：文档提取；领域实现和测试入口已定位，逐项分支与参数仍需核验。
- **证据与复核入口**：[docs/extensions/README.md](../../../../legacy/docs/extensions/README.md)；[docs/scripting/compatibility-api.md](../../../../legacy/docs/scripting/compatibility-api.md)；[src-tauri/src/platform_scripts/lua_api.rs](../../../../legacy/src-tauri/src/platform_scripts/lua_api.rs)；[src/renderer/src/store/lua-script-service.test.ts](../../../../legacy/src/renderer/src/store/lua-script-service.test.ts)。领域级定位不等于该测试覆盖本条全部内容。

<a id="ex-004"></a>
## EX-004 Runtime 事件、外部服务与原生迁移

2026-11-25 当前证据索引：[EX-004验收台账](../../extension-ex004-acceptance-ledger-20261125.md)。下述首版“文档提取”不再代表所有模块尚未验证；台账逐项关联实际API／组合运行结果，同时保留系统剪贴板、真实IME／物理输入／多DPI与长期使用未验收边界。EX-004整体仍未关闭。

- **目的与前置**：已启用并授权扩展。
- **输入、参数与范围**：命令、动态菜单、工程摘要/帧层查询、撤销重做、颜色、存储、资源、剪贴板、网络、通知、日志、窗口与事件。
- **作用对象**：扩展权限范围和所属窗口。
- **成功结果与不变量**：承接现有实际 Runtime 能力；HTML 设置/常驻/附属窗口改为原生 UI 与受控执行；命令派发不等于业务完成。
- **预览、确认、取消与历史**：退出/禁用取消订阅与任务；文档写入仍统一撤销；外部 IO 不可撤销需明确。
- **保存重开**：存储按扩展 ID 隔离；主题不携带行为代码。
- **失败与边界**：资源/网络/窗口权限分别验证；未知方法显式错误；不为兼容引入隐藏 WebView2。
- **验收 AC-EX-004**：双扩展隔离读写；撤销事件载荷正确；禁用关闭所属窗口；旧扩展实际功能逐个映射为宿主控件/API后验收。再按验收协议检查适用的取消、失败、撤销、重做和保存重开维度。
- **新版承接**：保留功能语义；命令和原生 UI 入口重新设计；不沿用旧模块作为架构边界。
- **证据状态**：文档提取；领域实现和测试入口已定位，逐项分支与参数仍需核验。
- **证据与复核入口**：[docs/extensions/README.md](../../../../legacy/docs/extensions/README.md)；[docs/scripting/compatibility-api.md](../../../../legacy/docs/scripting/compatibility-api.md)；[src-tauri/src/platform_scripts/lua_api.rs](../../../../legacy/src-tauri/src/platform_scripts/lua_api.rs)；[src/renderer/src/store/lua-script-service.test.ts](../../../../legacy/src/renderer/src/store/lua-script-service.test.ts)。领域级定位不等于该测试覆盖本条全部内容。

<a id="ex-005"></a>
## EX-005 兼容子集与占位清理

- **目的与前置**：明确选定脚本/扩展兼容目标。
- **输入、参数与范围**：Aseprite 风格 API、MoonSprite 专属 API、现有包。
- **作用对象**：版本化公开接口和兼容台账。
- **成功结果与不变量**：每项记录参数、返回、读写、事件顺序和错误；当前 Lua refresh/Undo/Redo 无操作不能算真实能力；Runtime document.undo 与其区别记录。
- **预览、确认、取消与历史**：真正可写接口必须事务化；不支持不能返回虚假成功。
- **保存重开**：接口版本独立于应用版本；旧包可迁移但不承诺全部直接运行。
- **失败与边界**：未固定对标版本或未验证的方法不得标兼容。
- **验收 AC-EX-005**：同脚本在旧版/原生版对照结果；支持、有限、拒绝三类有可运行样例。再按验收协议检查适用的取消、失败、撤销、重做和保存重开维度。
- **新版承接**：保留功能语义；命令和原生 UI 入口重新设计；不沿用旧模块作为架构边界。
- **证据状态**：已核对关键源码分支／现有断言；完整场景运行未验证。
- **证据与复核入口**：[docs/extensions/README.md](../../../../legacy/docs/extensions/README.md)；[docs/scripting/compatibility-api.md](../../../../legacy/docs/scripting/compatibility-api.md)；[src-tauri/src/platform_scripts/lua_api.rs](../../../../legacy/src-tauri/src/platform_scripts/lua_api.rs)；[src/renderer/src/store/lua-script-service.test.ts](../../../../legacy/src/renderer/src/store/lua-script-service.test.ts)。领域级定位不等于该测试覆盖本条全部内容。


### EX-004 的源码补充：语言与文件拖放

本节属于 EX-004，不新增同名需求ID。来源：[运行时注册表](../../../../legacy/src/renderer/src/core/extension-runtime.ts)、[拖放规则](../../../../legacy/src/renderer/src/core/extension-file-drop.ts)、[已有断言](../../../../legacy/src/renderer/src/core/extension-file-drop.test.ts)。只读审查核对，未运行。

- runtime.getLocale 返回当前 locale，权限 runtime；locale-changed 在激活前发送当前语言，切语言再发，其他偏好变化不重复发送。
- runtime.setFileDropTypes 接收 extensions，权限 io；最多16个后缀，点号加1–16位ASCII字母/数字，不区分大小写。
- files-dropped 只交付用户拖入的 name/bytes，不授予路径访问权；每文件12MiB。未匹配工程/图片继续正常打开，匹配后读取失败只报错，不再次作为工程打开。
- 读取中禁用或卸载扩展不得继续投递；EX-006 验收补 .mspet 与工程混合拖入、禁用中断和格式错误保留旧宠物。

<a id="ex-006"></a>
## EX-006 宠物伴侣与宠物包

- **目的与前置**：内置或已启用宠物扩展。
- **输入、参数与范围**：mspet 导入导出、自建宠物、名称、缩放镜像、条件动画、逐帧时长、重复播放和提醒。
- **作用对象**：扩展宠物业务与用户素材。
- **成功结果与不变量**：导入建立独立宠物不覆盖已有；条件按状态进入/退出、冷却和优先级执行；退出持续条件停止循环。
- **预览、确认、取消与历史**：配置/导入不进入作品历史；失败不替换旧元数据，释放本次失败素材。
- **保存重开**：素材与配置隔离；更新保留自建宠物、启停、位置和偏好；主动卸载不自动恢复。
- **失败与边界**：现行包12MiB、PNG data URL8MiB、1600万总像素。2026-11-21按实际生成器的MAX_FRAMES=512、validatePetPackage的frameCount≤1024核对，单次GIF上限512帧、宠物总计1024帧；此前120/240是过期文档值，不作为降级依据。
- **验收 AC-EX-006**：导入同一包两次生成独立宠物；动画帧时长/循环保留；超限包拒绝；旧HTML界面迁为原生后重测所有条件。
- **新版承接**：保留现有功能，原生界面重新设计，不照搬旧布局。
- **证据状态**：2026-11-21已接入原生管理、显示/交互、24类条件、提醒及宠物包往返。实际转换包测试覆盖最大包/素材、加密导出与独立再导入；正式程序覆盖真实菜单、显示层、FormWindow创建落盘和停用清理。物理鼠标、多显示器/DPI及持续使用尚未验收，不能称完整替换验收通过。当前模块范围与证据见[模块收拢记录](../../pet-companion-native-migration-20261120.md#模块收拢与验收2026-11-21)。
- **证据与复核入口**：[legacy/docs/extensions/pet-companion-package.md](../../../../legacy/docs/extensions/pet-companion-package.md)；[legacy/scripts/export-pet-package.mjs](../../../../legacy/scripts/export-pet-package.mjs)。

2026-11-25：[工具与颜色控制模块](../../extension-controls-migration-20261125.md)完成本轮五项API的真实旧版请求边界与正式原生接入核对，修正半值相邻双精度数的颜色取整及同工具浮动确认顺序。1697组旧版请求、真实旧工作区顺序、QuickJS传输与正式两工程检查通过；不将本模块扩大为全扩展或任意工具组合替换验收。

2026-11-25：[Runtime生命周期模块](../../extension-runtime-lifecycle-migration-20261125.md)完成已列启动／同版本同mtime重载／失败新列表恢复／停用路径核对与正式示例检查。复用既有listingRevision，不增加轮询；旧窗口先结束，旧代际和待写入失效。范围与未穷尽边界见模块文档，不标EX-004整体完成。

2026-11-25：[Runtime／窗口消息模块](../../extension-wire-migration-20261125.md)完成已列JSON字符串代码单元传输核对，修复同步／异步回执和窗口转发／诊断的孤立代理损失。22组实际旧版与原生完整往返、完整扩展回归和正式示例通过；不扩展EX-004为通用DOM／结构化克隆全兼容声明。

2026-11-25：[动态菜单模块](../../extension-dynamic-menu-migration-20261125.md)完成menus.setItems完整请求验证及已登记呈现／停用路径核对。修正错误顺序与错误信息，289组真实旧版对照、14项旧测试和正式原生菜单检查通过；不将此模块扩大为全扩展替换完成。

2026-11-25：[窗口请求路由模块](../../extension-window-routing-migration-20261125.md)修复空ID／非字符串ID混同及坐标临界取整，42组旧源路径、原窗口回归和正式宠物覆盖层／表单检查通过。JSON路由核对不扩大为通用HTML窗口／任意OS窗口叠放已迁移，既定原生组件呈现子集保持。

2026-11-25：[工作区／文档与工程事件模块](../../extension-workspace-migration-20261125.md)完成八方法、初始／修订／主页／切换／关闭事件对照。75组旧请求、两条真实QuickJS事件序列、旧分屏6项和正式工作区／多工程检查通过；不标全部扩展替换完成。

2026-11-25：[事件权限／预加载／停用模块](../../extension-event-lifecycle-migration-20261125.md)补回队列满的旧console错误，12条真实旧生命周期序列／20组差量共888阶段、旧4项测试、完整扩展运行时及正式操作事件检查通过。后续快捷栏模块已核实位置／展开为全局偏好，纠正本轮对view.changed遗漏的推断；EX-004不标整体完成。

2026-11-25：[快捷栏配置／会话核对](../../quick-command-state-migration-20261125.md)根据实际旧toggle与onBarChange纠正之前的view.changed遗漏判断：全局栏配置变化不修改session.view。正式程序已验证偏好变化不产生工作区差量事件，非活动pane先激活再展开；不新增旧版没有的事件。

2026-11-25：[网络入口修正](../../extension-network-input-migration-20261125.md)补齐特殊HTTP URL与UTF16／C0线上字节差异，真实旧处理器23组对照、完整网络及扩展回归和正式示例通过。Windows Uri不声明通用WHATWG/CORS等价，EX-004整体未完成。

2026-11-25：[Lua／MSE事务顺序模块](../../lua-batch-order-migration-20261125.md)修复后续语义失败抑制先前成功事务及外部副作用；统一既有逐批回滚和顺序宿主操作。真实旧服务14项、完整原生Lua调用及正式脚本入口通过；保留严格原始回执校验与持久回调目标检查，不扩大为全部API任意组合等价或完整Aseprite兼容。

2026-11-25：[Lua／MSE瓦片资源缓存模块](../../lua-resource-cache-migration-20261125.md)补齐资源RGBA与Indexed显示ID的边界，修复编辑后显示／保存重开变化。旧真实操作12场景、原生三模式／链接／UndoRedo／保存重开及完整脚本入口通过；不将指定资源路径扩大为全部脚本任意损坏工程兼容。

2026-11-25：[普通／Lua切片默认名称](../../slice-default-names-migration-20261125.md)统一当前语言创建命名，实际九语言元数据与原生切片检查通过；真实Lua创建与普通创建共用编号和名称，切语言后UndoRedo保留已存名称。保留原选区／切片事务及参数边界，不扩大为全部API验收。

2026-11-25：[MSE快照投影](../../lua-mse-snapshot-migration-20261125.md)修复Indexed图层查询固定返回rgba；真实旧5项及原生三模式多图层／真实Lua查询和完整调用回归通过。保留文档图层格式与个别Cel缓存格式的边界，不扩大为任意矛盾原始数据未经归一化的兼容声明。


### EX-002 文档文件身份补迁（2026-11-25）

[Lua/MSE路径模块](../../lua-document-path-migration-20261125.md)修复已保存工程仍报告图片来源或空路径的问题。沿旧版filePath优先/sourceFilePath回退，普通Lua与MSE查询、持久回调保持一致；实际旧服务与原生Client/真实Rust Lua定向验证通过，唯一正式Release已更新。该结果不关闭EX-005占位及完整子集验收。


### EX-006 条件播放与提醒验收补齐（2026-11-25）

[完整记录](../../pet-trigger-reminder-acceptance-20261125.md)：实际转换包24类条件、活动退出/重复/冷却、多宠物最近者及完整提醒链通过；补齐槽位顺序与忙碌丢弃/零冷却打断，完整原生脚本测试10.05秒通过。本轮只改测试和证据，生产状态机直接保留实际旧包。物理输入/DPI/长期运行及独立容量验收继续保留，不能将本结果扩大为整个EX-006或软件完成。
