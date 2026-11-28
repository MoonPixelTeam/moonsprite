# 宠物管理脚本的原生承接（2026-11-20）

## 模块收拢与验收（2026-11-21）

**模块功能已接入，完整桌面替换验收仍未完成。** 以下为当前汇总，后文保留分阶段证据；“显示未接入”“只有16类条件”“大容量未验证”等历史边界以本节为准。模块迁移继续直接复用实际随包管理/运行时/宠物脚本；没有通用DOM/WebView兼容层。

| 能力 | 当前实现与证据 |
|---|---|
| 管理与素材 | 原生FormWindow承接创建、条件槽、上传/清除、排序、缩放镜像、包导入导出；真实QuickJS管理脚本与实际文件写入测试通过，重复导入生成独立身份 |
| 显示与输入 | 原生UILayer、后台PNG解码、逐帧/联合透明区域、原始帧时长、物理坐标、镜像、叠放、弹窗裁切、捕获与释放、气泡及关闭清理接通 |
| 条件动画 | 实际24类条件均运行到对应sprite.present帧；持续动画/悬浮/拖动/空闲退出、工具筛选、冷却立即拒绝与到期、捕获丢失后悬浮承接通过 |
| 提醒 | 保存、未保存、休息、半小时时钟、自定义文本、总开关及两个宠物最近者选择/旧提示撤销通过；九语言小时周期与两位数字使用系统ICU |
| 容量 | 合法12MiB包、接近8MiB PNG data URL真实导入，最大素材加密导出与独立再导入通过；Base64非法字符/空值/填充及非PNG拒绝保持元数据 |
| 正式入口 | 实际内置包→发现→真实菜单→渲染宠物→真实FormWindow名称输入/创建落盘→停用移除菜单、窗口与显示层，正式程序入口退出0 |

容量验收实际暴露并修正：窗口VM256MiB上限不够承接合法输入，改用已有Runtime文件入站相同的有界512MiB；QuickJS的普通数组→Uint8Array迭代创建带额外值列表，改为预分配字节数组并按1024字节让出微任务；完整Base64正则扫描改成相同字母表/尾部零至两个等号规则的分块校验。两个实际validatePetPackage调用方均等待异步校验，字节值/PNG与包限制不变。编码/分配后先让出微任务再复制，避免合法大包耗尽刚开始的复制任务预算；传输JSON准备后重新开始20ms脚本回调预算，脚本无限循环仍保留原中断。窗口消息队列128MiB保持，未取消边界或无限增大限制。

修复捕获丢失事件固定opaque=false的差异：按照旧版hitCurrentPixel读取最后物理指针在当前显示帧的alpha，并先刷新弹窗裁切；指针仍在实体像素上可恢复悬浮，在图外不恢复。正式UI用例实际通过Widget/Manager获取并释放捕获，检查两种真实事件载荷与不重新捕获。

最终正式产物为native/build/Release/moonsprite-native.exe。pet-module-final-build.log记录成功构建；本次正式主题/指针下 --script-entry-check --pet-module-only 取得实际进程退出0，证据为native/build/Release/pet-module-test-owned-3319781/pet-module-formal-passed.txt及native-pet-sprite-passed.txt。四项相关CTest一次通过：extension-js24.23秒、extension-media0.87秒、pet-companion-native6.62秒、pet-sprite-runtime11.67秒，总计43.45秒。容量专项 --capacity 已通过12MiB输入→最大素材→加密导出→独立再导入；容量准备仅在测试拥有的目录从实际校验归档解包，隔离已登记的偶发安装目录rename拒绝访问，默认管理测试和正式入口仍走真实安装器。没有给生产安装增加重试，偶发文件占用/原子替换失败的根因尚未定位，原失败数据和回滚证据保留。

为减少无意义重编译，45个CMake生成输入（44个公共头检查单元及内置Lua示例头）由无条件WRITE改为已有CONFIGURE写法。配置前后45份内容SHA256及修改时间完全一致，检查目标、内容和真实头依赖保留；未关闭检查。来源1071文件及证据快照通过，构建包含Editor边界；未运行全量测试、发行打包或清理用户数据。

**剩余替换验收**：真实桌面鼠标/硬件输入、多显示器和不同系统DPI、完整窗口图像、长时间使用；所有动画优先级/错误/取消的组合不是穷举证明。单个气泡已有图像核对，不能扩大成整个模块视觉验收。已知安装/原子替换偶发失败继续作为平台缺陷追踪。SVG宠物上传是实际legacy不支持的入口，不列为缺失迁移；参考图SVG兼容问题属于另一模块。

## 实际来源与改动边界

沿用 legacy/scripts/export-pet-package.mjs 和实际随包 pet-companion.msext 内的管理/运行时脚本。native/scripts/port-pet-companion.py 只转换原本依赖浏览器的数据操作，关键替换锚点有且仅有一个，否则构建失败；不重写创建、排序、条件槽、导入导出校验、元数据/素材隔离、失败回滚和动作确认。原清单、扩展 ID moonsprite.pet.nailong、版本、翻译、运行时及月猫 PNG 字节保留。生成包只在 native/build，属于正式程序需要的构建资源，不生成应用发行包，不提交生成物。

## 原生接口与必要适配

images.decode(data, animated=true) 接收 Base64 图片，返回 PNG 长图、帧宽高、帧数和逐帧时长。PNG/WebP/JPEG/BMP 取第一帧、时长125ms；GIF 动画逐帧保留，单帧 GIF 仍按静态125ms，动画原始时长以旧 gif_import 元数据为准，沿旧版夹到40..1000ms。最长边192px、Math.round 对应取整、最近邻缩放；最多512帧、合并最多1024帧和16000000像素。SkAnimatedImage 会合并相同画面，实际用例发现后改为 SkCodec 按帧索引解码，普通依赖帧复用上一帧，restore-previous 由编解码器恢复。沿用原生64M源像素/32768边长准入和共享512MiB工作预算；大源图的实际工作集仍可能被预算拒绝。SVG等未接格式明确仍有缺口。

encoding.encodeUtf8/decodeUtf8/toBase64/fromBase64 是纯数据宿主接口，不注入 DOM、Image、Canvas、TextEncoder 或 crypto 浏览器对象。QuickJS 自有 Uint8Array 承载字节，UTF8编码将孤立代理项替换为 U+FFFD，严格解码拒绝无效字节并处理 BOM，保留字节视图偏移。管理脚本的文件逐字节校验和导出字节数组构造按1024字节让出微任务，原输入验证与输出普通 number[] 保留。

修正脚本泵的预算耦合：外层仍按调用者时间预算安排任务，计时器泵调用和每个已经启动的微任务有独立20ms中断上限，不能因前面任务用掉预算就把最后启动的合法操作中断。无限循环仍受限；未使用加长整个泵或取消中断的方式。图片解码、合成、加密继续在有界后台队列。

images.compose 兼容原parts数组，并可接第二个sources表；parts用source索引引用。转换脚本对同一PNG去重，多个条件槽不重复序列化整张长图。动画顺序、名称、时长、水平居中和底部对齐仍按旧逻辑。

## 正式入口

构建依赖在 Release/assets/bundled-extensions 放入转换后的内部资源；仅修改转换脚本时也会 copy_if_different，无需靠重链接触发。initializeScripts 复用既有 ensureBuiltinPackage、常规原子安装及内容修订检查；相同版本可以更新程序文件，保留启停、存储、用户素材，已有卸载标记不恢复。启动失败进入现有通知，不丢弃其他脚本功能。smoke隔离目录不自动种入内置包。

宠物管理和设置沿既有菜单/原生FormWindow。显示覆盖层仍未接入，当前不能把已迁移管理功能解释为整只宠物已可显示和交互；原显示要求继续保留。

## 验收证据

pet-companion-native 使用真实转换包、实际安装器、真实QuickJS运行时和窗口VM、FormState控件/动作模型及实际原子文件写入。首轮已通过菜单打开管理、Unicode创建、条件槽/零冷却、GIF上传、镜像/缩放、加密导出与再次导入、旧月猫包重复独立导入、禁用清理。最终用例还通过透明像素/重复帧、静态PNG追加和125ms时长、删除条件槽保持IDLE、拖入管理握手与结果提示、无限微任务中断检查。

过程发现：第一次安装目录rename曾返回Access denied，事务已回滚；独立安装复核未复现，没有增加盲目重试或改写安装器，文件占用原因尚未定位。随后发现GIF重复帧合并、QuickJS字节数组构造API误用和逐字节扫描预算中断，均按实际失败修正后首轮链路通过。最终唯一正式 Release 构建退出0（pet-native-incremental-build.log）；正式主题/指针下 --script-entry-check --operation-events-only 实际退出0。CTest extension-js、extension-media、pet-companion-native 三项全部通过，分别24.82/0.24/5.13秒；合计30.25秒。来源1066文件、642源码/286目标架构边界与diff检查通过。没有全量核心测试、完整Lua回归或性能矩阵。

本轮尚无真实鼠标操作或界面截图验收；FormState展示替身不等于物理窗口视觉验收。8MiB素材/12MiB包的完整管理页往返、SVG等未接格式、显示覆盖层、透明命中、拖动、条件动画与提醒仍待迁移或实际验收。整体 INCOMPLETE。复用遵守同仓库 Source-Available License 1.0；Skia/QuickJS沿既有BSD/MIT许可，不添加第三方代码副本。

## 原生宠物显示与输入接入

后续实现已将实际 petWindowSource 的播放、条件/冷却、持续状态、拖动及相对位置状态机转换到原生 sprite 宿主边界。复用 laf UILayer、原生消息过滤器、共享图片后台任务和 Fusion Pixel/Skin，提供 sprite.load/present/bubble/capture；原生表单与宠物显示可以共存。以上进展取代前文“显示覆盖层未接入”的阶段性描述，但不代表全部条件与提醒已经运行验收。

现有 pet-sprite-runtime CTest 日志记录实际转换包通过 IDLE、撤销触发动画、5px拖动阈值、物理/逻辑缩放、位置保存、点击提示、管理窗口共存、隐藏恢复及停用清理（1.73秒）。本轮核对该记录，没有重复运行未改动的脚本测试。

本轮对照 export-pet-package.mjs 的 pointerdown 中 event.button!==0 拒绝分支，修正原生中键错误上报为左键的问题：中键为1、右键为2、左键为0。正式程序定向夹具验证中键按下/释放的真实事件载荷及不捕获拖动，继续覆盖实际 UILayer 渲染alpha与命中、镜像、奇数物理原点、捕获范围外移动、后创建宠物叠放、弹窗遮挡、气泡、隐藏/显示和关闭释放。

唯一正式 Release 增量构建退出0（native/build/pet-sprite-middle-build.log）；正式主题/指针下 --script-entry-check --sprite-ui-only 通过 Start-Process -PassThru/WaitForExit 取得实际退出0，生成 native/build/Release/script-entry-test-owned/native-pet-sprite-passed.txt。查看同目录 native-pet-bubble.bmp，中文与英文两行、原生像素边框显示正常；这只是单个气泡表面的图像核对，不能替代整窗截图或物理鼠标验收。来源1069文件及证据快照通过。没有全量测试、安装包、用户数据清理或版本修改。

仍待闭环：所有条件/优先级/提醒的实际运行矩阵，最大素材/包管理往返，SVG等未接格式，真实桌面鼠标、不同DPI/多显示器和持续使用。整体迁移保持 INCOMPLETE。

## 条件与提醒的实际脚本往返

扩展既有 pet-sprite-runtime 用例，在独立 JsSession 中执行实际安装的转换包，以旧月猫包元数据和实际内置PNG作为自建宠物输入。只设置合法的不同帧索引、40ms帧时长及零冷却，未替换条件匹配、调度、播放、通知或JS时间实现。16类宿主事件覆盖撤销、重做、采样、保存、新建/打开、导出、绘制、填充、选区、工具、图层创建/删除/激活、播放/停止；每次检查对应帧真实通过sprite.present输出。播放动画及悬浮重复等待至少两个周期，移出后检查停止旧循环并回到IDLE。

提醒复用实际runtime的notifyNearest及窗口notice-distance请求/响应，检查自定义保存提示与未保存{minutes}替换；以未来clock事件触发分钟级阈值，不等待真实分钟，不篡改Date或定时器。工程恢复clean后不再发布未保存提示。首轮保存夹具缺少协议必需的projectId而失败，修正夹具后，Release pet-sprite-runtime-tests构建及唯一一次受影响CTest通过（3.78秒，日志pet-condition-matrix-build.log及CTest LastTest.log）。本阶段仅更改测试和来源/迁移记录，没有重建正式GUI或运行无关回归。

本用例的原生presentation为边界替身，证明实际扩展脚本和宿主消息往返，不证明真实桌面操作生成全部事件。单宠物提醒距离链已运行；多宠物最近者竞争、时钟本地化、休息/空闲条件、工具不匹配、冷却与全部优先级组合，以及大容量/格式/DPI和物理桌面验收继续保留。整体INCOMPLETE。

## 时钟本地化与ICO静态上传

实际clock提醒不再依赖QuickJS忽略语言/字段选项的Date.toLocaleTimeString。确定性转换改为调用通用moonsprite.locale.formatTime，Windows系统ICU提供本地时区、语言默认小时周期和两位小时/分钟；原半小时去重、开关、通知模板和最近者协议继续复用旧逻辑。九种扩展语言的13:05样例均通过，英语为01:05 PM、韩语为오후 01:05，其余所测语言为13:05；只在测试比较时统一Unicode空白，生产输出保留系统语言数据。

ICO复用现有Skia ICO解码器和静态缩放/长图输出，保持125ms、透明与可见像素。旧默认文件筛选不变，通过所有文件选择仍可进入原上传逻辑；不将新增解码能力解释为SVG或所有浏览器图片格式已兼容。

extension-media、pet-companion-native、pet-sprite-runtime三项定向CTest通过（8.65秒），其中实际转换包clock事件完成距离查询与“时钟 13:00”气泡往返。非法日期/语言和ICO载荷有直接断言。完整多宠物提醒、休息/空闲/冷却/优先级、大容量及物理桌面矩阵仍未完成，整体INCOMPLETE。

最终生产集成：唯一正式Release构建退出0（pet-locale-ico-system-build.log），正式 --script-entry-check --sprite-ui-only 实际退出0。首轮链接曾因系统icu.lib与Skia静态ICU同名而失败，现从系统目录显式加载icu.dll C接口，保留既有Skia依赖。最终extension-media与pet-companion-native分别0.14/1.62秒通过；pet-sprite-runtime首轮安装夹具rename拒绝访问并完成回滚，确认无残留安装、进程退出及夹具目录移动权限正常后，单独复核1.14秒通过，实际clock气泡链路通过。未增加安装重试，偶发文件占用/rename根因仍未定位。来源1070文件、645源码/287目标架构边界通过；未进行物理桌面或全量回归。

## 宠物上传SVG能力边界纠正（2026-11-20）

执行真实legacy decodeImage/scaleSurface/decodeStill（与实际随包管理页逐字一致），确认PNG/ICO可经未指定MIME的Blob上传，SVG不可解码；相同SVG字节在显式image/svg+xml正向对照中正常加载，排除浏览器本身不支持SVG。证据脚本为native/scripts/check-legacy-pet-image-formats.cjs，实际Edge157.0.4341.60结果及源码SHA256位于native/build/legacy-pet-image-formats.json。

因此，本记录早期“SVG上传未迁移”的描述属于未经实际入口验证的假设，现予纠正；本轮不添加旧版没有的宠物上传能力，原生继续明确拒绝该格式。参考图的SVG入口使用另一条解码路径，其CSS/SMIL/foreignObject等兼容缺口继续保留。该结论不是用户取消SVG功能，也不证明所有浏览器版本或图片格式均已验证。未修改正式程序与旧版代码。


## 条件播放与提醒最终验收（2026-11-25）

[完整模块记录](pet-trigger-reminder-acceptance-20261125.md)替代早期空闲/冷却/多宠物最近者/休息提醒尚未验证的状态。当前24类条件、活动退出、工具匹配、重复/冷却及完整提醒链复核通过；本轮补齐首个可用槽位顺序、空帧/冷却跳过、忙碌丢弃不排队和零冷却打断。实际包源保留检查通过，最终完整pet-sprite-runtime10.05秒、CTest总10.10秒通过。仅测试/来源/文档变更，无生产或架构改动，不重复GUI构建。物理设备/DPI/长期使用、任意排列/失联竞争及独立包容量验收不由本模块证明，整体仍INCOMPLETE。
