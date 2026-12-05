# 完整另存为原生表单（2026-11-23）

## 实际来源与范围

对照legacy/components/dialogs/SaveAsDialog.tsx、app/useAppDocumentDialogs.tsx、FileLocationPicker.tsx、NumberInput.tsx、CheckboxField.tsx、platform/export-location.ts及测试、store/document-file-service.ts、core/document-files.ts及中文原文。范围为显式另存为菜单／快捷键入口、完整表单、提交与取消／失败恢复、实际格式／路径参数链路和最近保存位置。普通首次保存仍复用旧saveActive对应的原生选择器fallback，脚本options仍沿原低层API；不把显式表单与服务fallback混为一套入口。

## 迁移接线

完整名称、所选目录、12种格式、图片倍率／SVG倍数和预设、flattened说明、原生工程携带checkbox及保存／取消／关闭，全部复用现有原生组件和legacy已有图标。scale默认100、includeTimelapse默认false，格式切换保留表单状态；图片1..6400%、SVG1..64x，原非live草稿／算式／步进／标签拖动沿ScriptNumberEntry／Label，算式Enter只提交字段，普通Enter提交表单，空白名称禁用保存。

位置菜单复用已有PixelMenu、recent_export_paths的规范化／去重／10条／原子记录算法，保存与导出分别存储。选择路径／本地图库／工程根目录／最近保存目录按旧版语义处理，浏览结果只更新名称与目录、不改变用户格式，取消不改字段。最近保存路径仅成功确认后更新，新存储文件加入已有设置重置归档列表，不删除用户原配置。

原生旧saveProject脚本options未识别png-auto/png-rgba，且encodeSaveImage固定automatic=true；本轮将两别名映射既有PNG，并把独立pngRgba标志随原SaveTask／CapturedSaveRequest传到同一个PNG编码器，不新增编码算法。既有非显式PNG调用默认行为不变。名称卫生与目录trim复用已有legacy等价helper。

显式打开／取消表单不提交浮动内容或渐变；保存时才调用已有saveProject(true,identity,options)，其原决策／浮动提交／录制刷新／格式损失确认／快照／后台编码／原子发布／exact确认／恢复清理全部复用。表单提交期间隐藏并防重复／关闭，失败或取消恢复同一表单；保存错误由原保存服务捕获，再显示在原表单以允许改路径重试。另存为对象身份和原路径经确认后复核，不把结果写到另一文档。携带录像沿上一模块已经验证的独立副本／基线隔离，不新造便携写入。

## 当前验收状态

初次完整正式构建save-as-form-module-build.log已成功；后续固定尺寸／提示／SVG预设／隐藏携带选项的增量property构建成功。固定标记首轮误用addProperty，已改为现有setProperty，未修改其它窗口默认行为。最后blank-browse同步构建及实际checkbox携带验收夹具的唯一正式构建save-as-form-module-checkbox-build.log均成功exit0；全部构建／运行句柄已结束。原native-save综合检查增加实际菜单表单的取消浮动／空名／数值草稿／算式／非法恢复、12格式字段／SVG／实际编码字节／重开、位置菜单／最近保存、真实写盘失败恢复和重试，保留原完整保存检查。原待提交渐变菜单检查改为先提交实际新表单，再执行原有Continue／Discard／Apply断言。核心captured-save增加PNG自动type3与RGBA type6以及实际倍率／像素检查。

## 保留边界

本模块未重写原保存并发、格式编解码、恢复与备份，不以表单通过代替全软件所有格式／资源极限和长期替换验收。保留全局allLegacyAligned=false／strict失败；用户工程／录像／恢复／会话／缓存与旧日志不删除，无版本／发布／分支改动。


## 已取得的运行证据与最后复核

旧版platform/export-location及store/document-save-format两文件39项全部通过，日志build/save-as-form-module-legacy-tests.log。保存核心captured-save通过（2.00秒），保留便携8组合与256实际失败／重试，并验证PNG自动type3／RGBA type6、倍率与像素，以及图像输出忽略隐藏的携带checkbox、不读取录像。

初次完整native-save-check1×／2× exit0（7.33／6.84秒），含12格式实际文件字节／原生重开、字段显隐、SVG0.5x预设、空名禁用／取消保留浮动、路径浏览取消／format ownership、数值草稿／算式Enter／步进／非法恢复、最近保存菜单和真实写盘失败恢复重试。pending-gradient-io2× exit0（7.50秒），实际Save As表单提交后执行原Continue／Discard／Apply及其余73决策／脚本断言。报告build/save-as-form-module-ui-validation.json。

已查看实际2×原生工程、PNG RGBA、SVG和错误恢复四张合成帧：标题／输入／checkbox／倍率与预设／说明／错误／底部按钮完整，无文字控件重叠。所选目录按旧版单行裁剪，完整目录已接原生悬停提示。原表单resizable=false通过共享PixelPopupWindow的既有Property扩展点承接，未设置标记的窗口保留原几何行为。

原SVG输入min1x不等于预设最小值：旧preset50%可以保持0.5x并提交50%。仅聚焦草稿在提交时归一化，不能把未聚焦的preset重钳到100%；实际SVG50%编码字节检查已通过。切换到图片时隐藏的includeTimelapse值不允许触发图片输出读取录像，沿旧service只有native分支携带的边界。

最后复核补browse后显式name onChange，保障用户先清空名称再选择路径时保存按钮恢复；并将实际native表单checkbox设为true、跨格式保留，再验证便携工程独立重开与live local引用／空基线不变。最终完整native-save1×／2× exit0（9.95／6.72秒），报告build/save-as-form-module-final-ui-validation.json；12种格式及原完整保存生命周期断言全部保留通过。实际勾选的portable工程无local引用、内嵌PNG字节准确、live引用仍为local且未安装首次便携基线；最终勾选状态截图已重新查看。最后变化只涉及browse名称通知和checkbox夹具，核心与渐变边界实现不变，不重跑无关检查。


## 功能—证据矩阵与最终状态

| 旧版完整路径 | 原生承接与证据 |
| --- | --- |
| 菜单／快捷键打开、名称／默认格式／默认目录 | 同一showSaveAs入口，实际useAppDocumentDialogs默认名剥离规则、原保存位置偏好／图库fallback；真实菜单检查 |
| 打开／取消与作品隔离 | 新表单不提前commit；实际floating／revision／history取消保持，原渐变Continue／Discard／Apply在表单提交后验证 |
| 12格式 | Native／PNGauto／PNGrgba／JPEG／WebP／SVG／ICO／GIF／BMP／PSD／ASE／ASEPRITE，实际文件与既有encoder字节比较，native完整重开 |
| PNG编码选项 | 原SaveTask／CapturedSaveRequest多一个explicitPNG位，auto3与RGBA6／倍率像素实际检查，其余调用默认不变 |
| 数值／单位／预设 | 原ScriptNumberEntry-Label的nonlive／表达式／步进／非法恢复及物理像素拖动；SVGmin1x输入与50%预设0.5x区别保留，实际50%SVG字节通过 |
| 路径选择／目录说明 | 选择路径、图库、工程根目录、最近保存目录；浏览取消不变／AllFiles结果保持格式／空名浏览恢复保存；完整目录原生悬停提示 |
| 最近保存与配置生命周期 | 复用原recent_export_paths算法，单独recent-save文件；只成功保存后记录，设置重置将其归档原件 |
| 携带录像 | 原checkbox默认false且只native显示，跨格式保留；实际勾选输出独立重开／live local与增量基线保持；图片不hydrate隐藏选项 |
| 提交／损失确认／失败重试 | 同一saveProject(true,identity,options)及原confirm／worker／atomic／recovery，隐藏并防重复，失败恢复同一字段和路径、真实改路径重试 |
| 原生布局／素材 | PixelDialog／共享控件／原save-folder-export-close素材，fixed-size标记按旧resizablefalse，实际2×native／PNG／SVG／error四帧正常 |

最终来源1140文件及快照、diff检查通过；strict仍exit1、allLegacyAligned=false。此前“完整另存为表单待迁”缺口已由本模块已登记路径关闭，不能以此代表所有格式／资源极限、长期使用或全软件替换验收完成。旧native-save-error.txt等历史错误文件保留；本轮只引用新PID／新报告，未删除或修改旧错误来伪造通过。
