# 运行时主题选择、预览与系统跟随（2026-11-22）

状态：早期主题选择已有定向运行证据；后续覆盖身份、独立颜色保存及系统跟随修正仅完成源码/构建和所列后台检查，新增交互尚未运行验收。整体迁移仍 INCOMPLETE。

## 当前源码与验收范围（2026-11-27）

当前已接入：七项覆盖身份与旧配置导入、全新/旧未知配置区分、手动主题选择、跟随系统开关、分组恢复、首选项与独立洋葱皮/对称保存、完整七色保存推断、启动颜色恢复，以及显式相同颜色/HEX通知。正式程序最新已核实构建为build/preference-color-modes-repaint-build.log，构建退出0；当前正式exe SHA256为6E3868B0DA5ADFE5E6D0FBE32A88D5F7887D1B9AD0F96C809CAB2B564EF1C67B。后续全目录运行时颜色、两项颜色模式及渐变线开关预览、取消恢复和画布刷新见[runtime-numeric-preferences-migration-20261127.md](runtime-numeric-preferences-migration-20261127.md)。这些新增交互仍未运行窗口验收。

最新旧偏好导入目标已用当前头文件重建，退出0（build/theme-final-import-build.log）。实际旧版oracle、完整原生导入和editor-preferences三项通过，总1.49秒（build/theme-final-import-ctest.log）。导入检查包含七项覆盖身份/精确RGBA及再次encode/decode；设置模型包含12组实际旧保存oracle、重开及重复保存稳定。该检查提供当前存储/导入/共用算法证据，不执行Editor、窗口或真实系统通知。

尚未运行的新增交互矩阵：主题选择/跟随/分组恢复→Apply→再次编辑→Cancel；独立颜色编辑→保存→实际重启；伴随文件缺失/写失败与重试；HEX焦点及关闭顺序；外部皮肤、真实系统主题变化。桌面停止期间不执行该矩阵。跨文件写入仍不构成物理事务。以下历史段落按日期保留，不能将早期运行通过扩大到后来新增接线，也不将该模块或全软件登记为完成。

## 旧版语义与来源

直接使用 legacy/src/renderer/src/core/theme.ts、ThemePreferencesSection.tsx、PreferencesDialog.tsx。构建脚本执行实际 theme.ts 的 BUILT_IN_THEMES／resolveTheme，导出全部主题的名称、种子、派生变量、对比角色和七项画布视觉默认值；不手抄颜色表。Node 只在构建时运行，正式程序读取生成的纯 JSON，不存在运行时 DOM／CSS／WebView。

- 手动选择主题更新 activeThemeId、关闭 followSystem，并重置 checkerLight／checkerDark／pixelGrid／customGrid／onionPrevious／onionNext／symmetryAxis。
- 旧 PreferencesDialog 的 useEffect 实时预览主题，卸载恢复已保存值；本模块按此提供原生实时预览、应用和取消。已点击应用后再取消只丢弃后续草稿，不撤销已接受设置。
- 跟随系统保留手动主题 ID，使用当前 Windows AppsUseLightTheme 决定 dark／light。系统事件只改变外观，不重置用户已保存的画布颜色；切换 followSystem 开关时解析当前主题默认值和保留覆盖，保留手动主题身份。
- 未知主题 ID 回退 dark；原生偏好仍沿用现有 editor-preferences.txt 记录，不删除未来记录或用户旧配置。

## 必要原生适配

用户要求新版原生像素组件、Fusion Pixel 10px、默认2×，并明确默认背景#171A21、工作层#202635；因此 dark 原始 PNG/XML 颜色及位图保持不变，优先于旧网页 dark 的 CSS 色值。其他主题将宿主颜色角色映射到实际旧变量，原生材质原有表面／墨色层次在 background／panel／border／text 锚点之间重映射；这属于 CSS 到原生像素材质的呈现适配，不声称网页逐像素等价。

材质尺寸、九宫格边界及每个像素 alpha 不变；黑白描边保留。selection／cursor／tool／icon 素材原图不变，不重新画图标或选中框，不改变选中素材的定位／命中。SkinAssets、已有绘制、字体与缓存继续复用；切主题使对应颜色缓存失效。不得把此功能解释为恢复已取消的皮肤编辑器。

--theme 明确指定的外部 PNG/XML 皮肤对本次运行优先；不以保存的内置调色方案覆盖它，相冲突的主题选择控件不可用并说明来源。原有手工修改主题后重启与外部加载入口保留。

七项视觉默认值预览通过现有画布／预览面板／网格／洋葱皮／对称颜色状态实现，不修改作品或创建撤销条目。应用使用既有偏好写入器；洋葱皮和对称保存失败可报告，不能静默假装成功。继续沿用既有跨文件偏好保存边界，不宣称跨多个文件的物理原子事务。

系统主题变化接入原生窗口通知，经 OS Callback → UI Callback FIFO 和弱所有者处理，退出前移除窗口子类；不修改 Windows 设置，不创建监控或定时轮询。

## 定向验收

正式新增 --theme-preferences-check 诊断入口，仍使用唯一 Release 程序和原生设置控件。逐主题检查预览／应用／取消、默认深色恢复、七项默认值、位图 alpha 与几何不变、选中／指针／图标保留、系统通知 FIFO、显式用户颜色保留、关闭系统跟随、持久化与未知 ID、外部皮肤优先及作品像素／revision／history 隔离。沿用偏好核心目标，不增加测试目标或全量回归。

默认深色／浅色／粉色／薄荷主题的实际控件树离屏图用于视觉核对。深色／粉色／浅色／薄荷／经典控件图像已核对；物理系统设置切换、多显示器／DPI和持续使用验收仍保留。

## 最终验证记录

唯一正式 Release 构建成功（runtime-theme-catalog-build.log），最新程序 --theme-preferences-check 实际退出0，覆盖全部14主题及五类损坏主题资源。手动主题、系统跟随、预览／应用／取消、七项默认值、未知ID、存储、系统事件FIFO、五次普通refresh不重复查询系统、素材几何／alpha和作品revision／history隔离均定向验证。

复制的外部PNG/XML与显式指定默认theme.xml两种启动均退出0并生成新的external-passed.txt，证明明确--theme优先；relative argv[0]启动退出0并生成新的完整内置passed.txt。最新正式程序 --script-entry-check --sprite-ui-only 退出0，验证已有气泡文字／材质随主题重绘、未变化保持缓存。偏好核心、preferences-catalog及Hello Runtime受影响检查此前退出0，无新增源码后不重复全量测试。

首次sprite诊断失败在旧捕获丢失夹具：隐藏启动窗口被生产可见性守卫正确拒绝。仅将诊断自有窗口临时移至屏外显示且不激活，RAII恢复位置／隐藏状态后通过；未删减捕获断言或修改生产守卫，旧错误证据保留。

来源1102文件／证据快照、架构667源码／291目标、Editor边界与diff检查通过。离屏控件树图像不代表物理桌面、多DPI或持续使用验收；本轮无全量回归、版本修改、打包发布或用户数据清理。


## 2026-11-27 跟随系统开关的语义缺口复核

本节修正前述“系统跟随已完整等价”的范围。实际 ThemePreferencesSection.tsx::applyThemePreferences 在用户切换 followSystem 开关时，无条件调用 resolveTheme 并将七项视觉颜色复制回设置；它保留 theme.visualOverrides 和手动 activeThemeId。系统通知 installSystemThemeSync 则只重新应用主题变量，不修改该设置对象，两条路径须区分。

在 Node VM 执行实际 theme.ts 与实际 applyThemePreferences（仅移除存储 import、转换 TypeScript），捕获4组：开启系统浅色/关闭回到手动mint × 无覆盖/七项显式覆盖。全部断言通过，结果 native/build/theme-follow-actual-legacy-audit.json；同时确认棋盘格size23、对称locked和手动mint身份保留。没有执行原生窗口或修改生产代码。

当前 ThemeController::follow 仅在 draftVisuals_ 存在时重新派生默认色，否则只sync；RuntimeSettings及旧偏好导入仅保留最终颜色，没有保留覆盖身份。因此当前实现尚不能完整复现开关行为，不能直接无条件调用 select（会丢失显式覆盖）。下一实现需承接覆盖身份、编辑/恢复/主题选择/导入和持久化，再对开关重新解析颜色；已有原生配置缺失身份时必须保留用户现有颜色，不能凭颜色相等推断用户意图。本次证据不证明此缺口已实现，整体迁移仍未完成。未启动桌面，未重复构建或既有绿色测试。


## 2026-11-27 覆盖身份存储基础

RuntimeSettings 增加可选七角色 RGBA 覆盖记录，复用 editor-preferences.txt codec。缺失记录代表旧原生覆盖身份未知；明确空记录代表无覆盖，保存重开仍保持区别。保留透明度0和uint32完整颜色，非法角色、重复项、负数、溢出和不完整记录拒绝。旧版来源为 theme.ts::ThemePreferences.visualOverrides/resolveTheme 与 ThemePreferencesSection.tsx::applyThemePreferences。

editor-preferences-tests 构建退出0（build/theme-override-storage-build.log），完整 editor-preferences CTest 1/1通过0.03秒，总0.09秒；覆盖缺失/空/七色/删除后重开以及非法记录。当前仅存储基础，编辑、恢复、主题选择、旧库导入和 follow 接线尚未使用该记录，不能称系统跟随模块已修复。本步未重建正式应用、未启动桌面，整体迁移未完成。


## 覆盖记录截断拒绝（2026-11-27）

原生覆盖记录解析现区分正常尾部空白和未闭合引号引起的读取失败，拒绝首项截断及合法项后的截断，不把损坏记录接受为空或部分覆盖。editor-preferences-tests构建退出0（build/theme-override-truncated-record-build.log），完整editor-preferences通过0.03秒，CTest总0.10秒；定向diff通过。仅存储及测试修正，正式程序未重建，主题覆盖的生产/导入/系统跟随接线仍未完成，未启动桌面。


## 主题覆盖身份旧库导入（2026-11-27）

既有浏览器偏好转换现将实际旧版规范化后的 visualOverrides 角色及精确RGBA写入 RuntimeSettings.themeVisualOverrides。没有覆盖时登记明确空集合；旧独立视觉键迁移继续保留旧规范化产生的完整覆盖集合。没有更改现有最终颜色转换。

现有 legacy-preference-import 实际旧版oracle增加角色数量、颜色及第二次encode/decode保持检查。测试目标构建退出0（build/theme-override-import-build.log），oracle与完整导入2/2通过，总1.52秒（build/theme-override-import-ctest.log）。本轮未重建正式应用、未运行桌面；颜色编辑/恢复/主题选择和系统跟随控制器仍未接入覆盖记录，整体迁移未完成。

## 主题覆盖控制器接线（2026-11-27）

主题选择现在清空显式覆盖集合；切换系统跟随使用当前主题默认值与已登记覆盖解析七项颜色，并保留手动主题ID和followSystem标志。对缺少覆盖身份的旧原生配置，先登记当前七项颜色，避免推测用户意图造成颜色丢失。首选项棋盘格及网格接受不同颜色时登记覆盖；恢复默认只删除指定角色。沿用现有预览回滚、应用持久化与颜色弹窗同步。

正式 Release 构建退出0，日志 build/theme-override-controller-build.log；来源覆盖检查、编辑器边界756及定向diff通过。正式exe SHA256：AEF82BB9B959B4B1D6F557CAE781854699D189A40726DED7B2D1AAD05044CD67。本轮没有执行窗口或桌面验收；洋葱皮/对称轴独立颜色编辑生产入口的覆盖记录仍待核对，不能称主题覆盖整模块或整体迁移完成。此前存储及导入测试结果仍仅证明各自覆盖范围。


## 独立洋葱皮与对称颜色保存接线（2026-11-27）

依据实际 file-preferences.ts::themeWithInferredVisualColors/saveEditorPreferences，以及旧版实际函数6组结果 build/theme-independent-color-save-legacy.json，独立动画设置及对称设置保存后，将对应实时颜色合并到已接受主题覆盖记录。已有覆盖保留；已知覆盖身份时只记录与解析值不同的颜色；旧原生身份未知时保留当前七项颜色。首选项Apply继续使用完整草稿路径，不重复独立保存。编辑器偏好源不可读时拒绝覆盖，原子写成功后才发布内存状态。

正式Release构建退出0，日志build/theme-independent-color-save-build.log；来源1277及证据快照、编辑器边界756和定向diff通过。现有animation-settings和editor-preferences后台测试2/2通过，总1.04秒；它们验证对应配置模型/存储，不执行新增Editor接线。正式exe SHA256：A181C1ACFDC719CE487D4BAF3BA3B0A846FD6B95B2D58E525F64AB97701667D7。

本轮未执行桌面或窗口诊断。独立伴随配置文件先保存，随后发布主题覆盖；跨文件故障/中断原子性未由此解决，不宣称整批事务。主题跟随、独立编辑、失败重试与重启的实际交互仍待验收，整体迁移未完成。

## 棋盘格覆盖在Apply快照前提交

修正Apply顺序：棋盘格尺寸及颜色先提交，再捕获runtimePreferenceDraft_。此前颜色blur会新增主题覆盖，但发生在next拷贝之后，本次覆盖可能没有进入保存/已接受状态。已有smokeCheckerboardPreferences增加checkerLight覆盖值及encode/decode保持检查，窗口诊断仅编译。

正式Release构建退出0，日志build/checker-override-apply-snapshot-build.log；来源检查、编辑器边界756和定向diff通过。正式exe SHA256：D2D67F4E86D8EA16202178BF26766C768B56D12D90EC3CBA9F22320B314000CD。没有启动桌面或运行窗口诊断，整体迁移仍未完成。


## 全新设置与旧原生覆盖身份区分（2026-11-27）

实际 theme.ts 的默认主题不含 visualOverrides；新 RuntimeSettings 因而初始化为已知空覆盖。旧 editor-preferences v1 缺少覆盖记录仍解码为未知，已有颜色继续由控制器保留。无主设置但存在 canvas-checkerboard.txt、animation-settings.json、onion-skin.txt 或 symmetry.txt 时也保留未知身份，避免丢失旧独立设置。恢复默认采用新配置的明确空状态。

editor-preferences完整后台测试通过0.04秒（CTest总0.11秒，build/theme-fresh-profile-ctest.log），覆盖新状态、旧无字段记录及再次保存重开。正式Release和测试目标构建退出0（build/theme-fresh-profile-build.log）；来源登记、编辑器边界756及定向diff通过。正式exe SHA256：406B2967EB5CC9EFA2F6A69F775EF35B57C31E88F746E7820A573491FF2D68EA。未启动桌面或窗口诊断。

额外执行实际旧normalizeThemePreferences，证据build/theme-sparse-roundtrip-legacy.json：旧版空/稀疏visualOverrides在保存规范化后补齐深色默认角色，而无visualOverrides保留无覆盖。原生明确空集合还承载手动选主题后的无覆盖状态，不能直接在通用codec补齐；这项旧版保存阶段差异仍待整体核对，未据此宣称主题模块行为完全等价。


## 旧完整保存流程的稀疏覆盖证据（2026-11-27）

执行当前实际 theme.ts 与 file-preferences.ts::themeWithInferredVisualColors，再按 saveEditorPreferences 调用 saveThemePreferences 的规范化步骤检查重开结果。证据：build/theme-full-save-roundtrip-legacy.json。dark/light/mint各覆盖无对象、空对象、单pixelGrid覆盖、恢复pixelGrid后的空对象，共12组；每组七项当前颜色均与重开结果相同。无覆盖对象保持0角色，其余情况保存为7角色。该结果补充并纠正只执行normalizeThemePreferences产生的片面解释：完整保存先比较全部当前视觉设置并推断差异，不能仅用DARK默认值补齐原生记录。

当前原生known-empty同时表示“手动选主题后旧版无visualOverrides”和“恢复最后一个角色后旧版空visualOverrides”，两者保存后对后续系统跟随的身份不同。单项覆盖也尚未在Apply及独立颜色保存时按旧完整流程固化其它当前颜色。这是已确认的行为迁移缺口；需要区分无覆盖对象与显式空覆盖，并在生产保存边界复用全部七项当前颜色的推断。不得在codec无条件填入DARK默认，不得用12组旧版成功结果声称原生接线已验收。本轮只增加实际旧版执行证据及缺口定位，未改正式程序、未重复构建、未启动桌面。


## 完整保存推断接线（2026-11-27）

依据上述实际旧完整保存12组结果，新增ThemeController::inferSavedColors，在Preferences Apply捕获runtime草稿前以及独立动画/对称保存时共用。按实际顺序处理：已有非空覆盖或显式空对象先用生成的dark视觉默认补齐；逐项比较当前棋盘格、网格、洋葱皮和对称轴颜色；记录差异；新建的稀疏对象在最终保存规范化阶段补齐。旧原生身份未知仍直接保留当前七项。手动选择主题的无覆盖对象继续为空；恢复操作登记显式对象身份，即使最后一个角色已被删除，也在保存时保留旧语义。身份标记随现有values存储，保存完成后完整七项已表达身份，不再需要标记。没有改变颜色codec或直接给所有空记录补DARK值。

正式Release构建退出0（build/theme-complete-save-build.log），正式exe SHA256：5B7A6C30334C185D1B220F02940B4CD60F522C468FBBF92CC06805FFB54F9DC5。来源检查（build/theme-complete-save-provenance.log）、编辑器边界756、定向diff通过。没有重复运行未覆盖新Editor接线的配置模型测试；12组证据证明旧版目标语义，不能代替新增原生调用路径的运行验收。桌面及窗口诊断继续停止，保存失败重试、Apply/Cancel、重开及系统切换组合仍需原生交互验收，整体迁移未完成。


## 保存算法与实际旧版oracle后台回归（2026-11-27）

将刚接入的七项保存推断移入RuntimeSettings::inferSavedThemeColors；ThemeController仍采集实际已接受颜色和构建时生成的主题默认值，调用同一个模型方法。已有editor-preferences测试加入实际旧完整保存流程12组精确输入/输出（dark/light/mint各无对象、空对象、单网格覆盖、恢复空对象），并验证encode/decode及重复保存稳定。测试目标构建退出0（build/theme-save-oracle-model-build.log），完整editor-preferences通过0.03秒、CTest总0.10秒。旧原生未知身份路径同时清理不再需要的显式空对象标记。

正式Release构建退出0（build/theme-save-oracle-official-build.log）；正式exe SHA256：15D2C0A401AA018DDC7CCD4DF74A25A03E34ABC35656A39C729245BC2A6FE4B0。来源1277及证据快照、编辑器边界756和定向diff通过。现在后台测试执行的是生产共用推断方法，证明该方法与所列旧oracle一致；不覆盖Editor颜色采集、事件派发、窗口Apply/Cancel/失败及实际重开交互。未运行桌面，整体迁移仍未完成。


## 启动恢复主题视觉值（2026-11-27）

源码核对发现主题覆盖身份已读取，但启动仍只使用伴随文件颜色；现按旧effectiveThemeColors/finalResolved在所有伴随读取和首选项初始化完成后恢复一次主题解析的七项颜色。使用当前手动/系统主题和已存覆盖；保留棋盘格尺寸。同步实时棋盘格/预览、运行时网格、洋葱皮/对称轴及首选项草稿。旧原生身份未知、主记录不可读及显式外部皮肤继续保留伴随颜色。不写磁盘，不在后续刷新或系统通知中重复覆盖用户实时编辑。

正式Release构建退出0（build/theme-startup-visuals-build.log），正式exe SHA256：EED9DAF20BB876E3EFD41AF55078FD5CB471F5A1538871A24524785C776FF582。来源检查（build/theme-startup-visuals-provenance.log）、编辑器边界756和定向diff通过。未重新运行无法覆盖本次启动Editor接线的模型测试；未启动桌面或窗口诊断。伴随文件缺失/保存中断后的真实重开、显式外部皮肤和旧配置启动仍待运行验收；不据构建关闭整个主题模块或整体迁移。


## 显式选择相同颜色仍保留覆盖身份（2026-11-27）

实际ColorValueControl::applyEditorColor无条件触发onChange，PreferencesDialog::setVisualOverride因而会登记与主题默认相同的颜色。原生首选项网格颜色弹窗回调与全局颜色拖入现在在输入接受前显式登记pixelGrid/customGrid覆盖；被动Apply/blur仍保留差异判断，不因仅访问首选项生成覆盖。其它颜色弹窗提交语义仍以各自源码核对为准，不扩大本修正范围。

正式Release构建退出0（build/theme-explicit-color-action-build.log），正式exe SHA256：68DD288F63F1F08E1D7CFFC1F12529BEB6EF7385401D5366B5A823922D51B2B3。来源检查（build/theme-explicit-color-action-provenance.log）、编辑器边界756及定向diff通过。没有重复运行不覆盖新回调的模型测试；未运行桌面或窗口诊断。此结果只证明源码与构建，不证明真实弹窗/拖入交互完成验收，整体迁移仍未完成。


## 相同颜色通知的实际旧函数证据（2026-11-27）

执行当前ColorValueControl.tsx::applyEditorColor原函数，仅替换React状态setter/显示格式等外部依赖，连续传入相同RGBA两次产生两次onChange，working/emitted值一致。结果build/color-equal-action-legacy.json。该证据支持前述首选项网格弹窗/拖入显式覆盖修正，但不证明原生共享弹窗的所有提交入口均一致。

源码进一步确认ColorEditorPopup::commitHex以next!=current_过滤apply，而旧commitHex/applyHex会调用applyEditorColor，即使颜色相同。原生模式页签、关闭按钮、Close信号也复用commitHex；直接全局去除判断可能让重复关闭/页签提交额外通知，须同时核对这些调用边界和已有“模式切换不提交相同HEX”诊断，不能只改一行就称完整迁移。此为剩余具体源码差异；本轮没有修改生产代码或重建，不把旧函数执行算作原生窗口验收。桌面继续停止。


## 显式HEX相同色通知接线（2026-11-27）

共享ColorEditorPopup现在区分显式提交和内部草稿刷新。HEX Enter/blur及最终Close对有效相同RGBA也发出changed，承接旧applyHex/applyEditorColor；commitColor仍按实际旧commitEditorColor去重，避免重复onCommit。模式页签和关闭准备中的内部刷新仍只发布实际变化，保留已有模式切换不提交相同HEX诊断。既有窗口诊断新增相同HEX changed一次、commit不重复及被动刷新不重复断言，仅编译未执行。

正式Release构建退出0（build/color-equal-hex-build.log），正式exe SHA256：26A530536A758873AD15B0D904FFB4C0967D315353D4CD30D667CF9159B0DDCA。来源1277及证据快照、编辑器边界756、定向diff通过。实际旧相同动作执行证据仍为build/color-equal-action-legacy.json；它不代替原生回调运行验收。未启动桌面或窗口诊断，真实焦点/关闭组合及全部迁移完成仍未证明。


## 保存失败边界实际旧证据（2026-11-27）

执行当前legacy/core/storage.ts的writeStoredString，隔离Storage在中间key抛quota：前一项true、失败项false、后一项true，调用顺序完整且前后值均保留。证据build/theme-storage-failure-legacy.json。结合实际file-preferences.ts::saveEditorPreferences逐项调用但不读取返回值、最终saveThemePreferences，以及PreferencesDialog::persist继续发布事件，旧版没有整批回滚或失败中止保证。此证据仅证明实际存储函数和源码调用关系，不把原生当前报错/中止策略说成旧版等价。

原生明确存在另一处待处理状态边界：Editor::applyPreferences发布runtimePreferences_后才调用ThemeController::apply；后者伴随动画或对称写失败时会抛出，且尚未begin重设取消基线。此时runtime主题身份已变，旧undoPreview_仍保存应用前颜色。不能仅通过前移一个文件写入宣称整批事务，也不能把实际旧版静默失败作为忽略原生磁盘错误的依据。后续需统一保存阶段/已接受状态和取消基线；与真实窗口失败/重开矩阵一并验收。当前没有修改该生产路径、没有新构建或重复模型测试，桌面继续停止。


## 主题伴随保存先于已接受状态发布（2026-11-27）

ThemeController::prepareSave现在在Editor发布runtimePreferences_之前执行主题切换所需的动画/对称伴随保存。失败保留draftVisuals_与原有取消基线，便于重试；成功后的apply只初始化外观并重设预览基线。移除apply阶段重复覆盖实时颜色及落盘操作，避免伴随写失败时已接受主题身份更新、取消却恢复旧颜色的混合状态。没有引入跨文件事务，先写成功的伴随文件仍可能在后续文件失败时留在磁盘；实际重开行为继续按已登记边界验收。

正式Release构建退出0（build/theme-save-publication-build.log），正式exe SHA256：CBF5A6E2E86FCF69CE16E77639CA13DD5A4BC08538D5E7DC7ADFE4C369272352。来源检查（build/theme-save-publication-provenance.log）、编辑器边界756及定向diff通过。未重复运行不能覆盖此次Editor保存阶段的配置模型测试；失败重试/Cancel窗口路径未运行，桌面继续停止，整体迁移未完成。


## 首次独立颜色保存的实际旧版回归（2026-11-27）

新增执行实际theme.ts与file-preferences.ts::themeWithInferredVisualColors及最终normalizeThemePreferences：dark/light/mint各首次修改onionPrevious/onionNext/symmetryAxis，共9组。无原覆盖对象时，推断先只产生修改角色，最终规范化会给其余角色补DARK默认；light/mint的部分未修改颜色因此在重开后变化。这是实际旧版行为，不能误称首次独立保存保留全部当前颜色。

证据build/theme-first-independent-save-legacy.json；已有editor-preferences测试补入9组精确七项输出、codec重开及以实际重开颜色再次保存稳定检查。测试目标构建退出0（build/theme-first-independent-tests-build.log），完整editor-preferences通过0.05秒、CTest总0.13秒。生产算法无需修改，未重建正式程序；来源登记检查及定向diff随后通过。该结果只验证共用设置算法，不执行独立Editor入口或桌面重启，整体迁移仍未完成。


## 棋盘格显式相同颜色覆盖（2026-11-27）

补齐棋盘格浅/深色弹窗与全局拖入入口：显式选择当前相同RGB时仍登记checkerLight/checkerDark覆盖，按旧setVisualOverride强制alpha255。复用现有输入接受和实时预览；被动Apply仍不因仅访问首选项创建覆盖。

正式Release构建退出0（build/checker-explicit-color-action-build.log），正式exe SHA256：400D3F8ACC4742B27A41172C37AA07D9998710944180D7C7DC16E89554FECB46。编辑器边界756及定向diff通过；来源检查见build/checker-explicit-color-action-provenance.log。未运行窗口诊断或桌面，实际弹窗/拖入/Apply/Cancel交互尚未验收，整体迁移仍未完成。


## 保存规范化使用待保存副本（2026-11-27）

prepareRuntimeThemeSave改为接收Apply的局部next副本，对该副本推断并规范化七项覆盖，而非直接修改runtimePreferenceDraft_。沿用实际旧themeWithInferredVisualColors返回独立theme的语义。后续写入失败不会提前将交互草稿的稀疏/空覆盖固化；成功仍由既有发布路径接受next并重设基线。伴随写入与其失败报告保留，不声明跨文件事务。

正式Release构建退出0（build/theme-save-copy-build.log），正式exe SHA256：4353A216565110517C82F5A39ABD6B31064AC5E29F58F73C1842CAF27FAD59AE。编辑器边界756通过；来源检查及定向diff见本轮结果。未运行窗口或桌面，实际失败/重试/跟随系统交互尚未验收。整体迁移未完成。


## 保存副本失败控制流无窗口检查（2026-11-27）

从当前editor_theme.cpp直接提取prepareSave完整方法，在build/theme-save-copy-source-check.cpp以设置/写入器替身编译执行。分别拒绝动画与对称伴随保存，检查抛错、失败处停止后续写入、交互草稿不变、待保存副本独立规范化、draftVisuals保留及显式重试成功。MSVC编译与执行退出0。

该结果仅验证当前prepareSave方法的控制流和副本归属；inferSavedColors与磁盘写入为替身，不能证明真实文件失败、Editor Apply/Cancel、系统跟随或重启交互。生产代码和正式程序未改，未启动窗口。实际存储算法证据仍见已有设置模型测试，桌面验收继续开放。
