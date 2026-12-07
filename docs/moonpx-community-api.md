# moonpx 社区昨日最佳接口与扩展

本功能是用户 2026-12-08 明确要求的新扩展。界面使用原生 FormWindow / PixelDialog，不运行网页。

## 网站需要提供的接口

`GET https://moonpx.art/api/community/daily-best?date=YYYY-MM-DD`

date 按 Asia/Shanghai（UTC+8）计算，客户端请求昨日。200 返回 UTF-8 JSON（不超过 64 KiB）：

```json
{
  "date": "2026-12-06",
  "timezone": "Asia/Shanghai",
  "originalRank": 1,
  "selection": "first-authorized-in-locked-daily-top-10",
  "artwork": {
    "id": "322863085863964672",
    "title": "千年之旅 神光",
    "description": "😊",
    "author": {
      "id": "226194746551439360",
      "nickname": "秋鱼"
    },
    "url": "https://moonpx.art/artwork/322863085863964672",
    "image": {
      "url": "https://moonpx.art/api/community/daily-best/image?date=2026-12-06&artworkId=322863085863964672&imageId=322863095707996160&variant=original",
      "mimeType": "image/png",
      "width": 3840,
      "height": 3840,
      "bytes": 161535,
      "sha256": "c4cdabf4c5ba1a857647e7f8c32898322fe28456411735a701a7e9501450c0d0"
    },
    "importImage": {
      "url": "https://moonpx.art/api/community/daily-best/image?date=2026-12-06&artworkId=322863085863964672&imageId=322863095707996160&variant=import",
      "mimeType": "image/png",
      "width": 3840,
      "height": 3840,
      "bytes": 161535,
      "sha256": "c4cdabf4c5ba1a857647e7f8c32898322fe28456411735a701a7e9501450c0d0"
    },
    "animatedSource": false,
    "authorization": {
      "downloadAllowed": true,
      "displayAllowed": true,
      "license": "allow-with-attribution",
      "originalityType": "original",
      "attributionRequired": true,
      "attribution": "秋鱼 · 千年之旅 神光 · https://moonpx.art/artwork/322863085863964672",
      "notice": "作者允许下载和规范转载。展示时须保留作者署名、作品标题及原作链接。下载或导入不代表取得任意转载、商用、再授权或二次创作许可；其他用途需另行确认权利。动画仅导入首帧。"
    }
  }
}
```

- 无作品返回 204；服务错误用相应 4xx/5xx，不用 200 包裹错误。
- 接口与图片均为公开 HTTPS，不需要 Cookie、登录或客户端内置密钥。原生网络不需要 CORS。
- 同一日期评选结果稳定，网站负责评选；客户端不自行决定“最佳”。评选规则尚待网站确认。
- 只提供允许客户端展示和下载的公开作品；authorization.notice 明确授权边界，下载不等于自由转载。
- 客户端使用 importImage；它必须是静态 PNG，最多 2 MiB，单边 1..4096px，bytes 必须等于实际下载字节数。客户端验证 PNG 签名和尺寸，宿主完整解码成功后才创建工程。超限时由网站提供保持比例的导入版本。
- 图片 URL 在下一天仍可用；支持直接 GET，避免短于客户端展示期的临时签名链接。
- 已确认默认接口 https://moonpx.art/api/community/daily-best；作者读取 nickname，兼容旧 name。authorization 保留作者原始设置和说明，不参与展示或下载可用性判断；在弹窗保留作者、原作链接及署名。提供 sha256 时验证下载哈希。

## 使用和行为

运行 `python scripts/package-moonpx.py` 生成 `build/moonpx-community.msext`，在软件首选项的扩展管理中安装，正式接口已内置，无需用户设置。菜单“moonpx → 查看昨日最佳”可手动检查。

固定每日自动展示。启动时以及跨北京时间零点后检查一次；同一天成功展示后持久记录，不重复自动弹出。手动检查不受去重限制。当天网络失败不循环重试，可以手动重试或下次启动重试。可通过扩展管理停用整个扩展。

弹窗包含预览、作品名、作者、尺寸、简介、来源网址、授权说明和“在画布中打开”按钮。仅点击此按钮才导入，保留已有工程；下载内容保存在当前运行内存中，不落地为缓存工程文件。下载、解码或导入失败均保留错误提示。旧版本保存的接口和自动展示设置不再读取。

## 通用宿主 API

`moonsprite.workspace.openImage({bytes: number[], name: string})`，需要 `workspace.write` 权限。只接收上述限制的 PNG；返回新工程摘要。创建独立工程，不覆盖当前工程；当前有绘制/变换等未结束操作时拒绝导入。其他扩展也可调用，不包含 Moonpx 专属宿主逻辑。

## 验证范围

`node tests/moonpx_community_test.cjs` 验证日界线、自动去重、手动重试、204、接口错误、尺寸/字节验证、表单消息和点击导入。宿主请求测试验证权限与非法参数。网站正式联调需要真实接口地址和至少一张可访问作品，不能以本地模拟通过代替。

### 本次实际检查（2026-12-08）

- 正式 `build/Release/moonsprite-native.exe` 与 `extension-request-host-tests` 编译成功，`start-native.bat` 指向该正式程序。
- `extension-request-host-tests`：权限、非法字节/尺寸拒绝、导入回调与已有请求调度检查通过。
- 正式程序 `--extension-workspace-check`：退出码 0。
- `node tests/moonpx_community_test.cjs`：通过；扩展包清单与声明资源核对通过。
- 来源登记覆盖检查通过；仓库其他已登记旧版迁移缺口仍存在，不声称严格对等完成。
- 尚未做真实网站接口联调，也未做该作品弹窗的实际图像验收；需可访问的正式接口和作品。

### 真实接口联调（1.0.1）

- 2026-12-06 的已锁定结果：接口 HTTP 200；作者 nickname、importImage、authorization、animatedSource 字段适配完成。
- 导入 PNG HTTP 200，161535 字节、3840×3840，SHA-256 与返回值完全一致。仅保存在 build/moonpx-validation 中用于验证，未随扩展包附带作者图片。
- 客户端请求昨日 2026-12-07，接口返回 HTTP 204，表示当天无符合条件的结果；不会回退到前天冒充昨日。
- 已用实际响应作为回归样本，并验证授权拒绝、必须署名、哈希不一致及空设置回退到正式接口。
- 本轮只更新扩展脚本、清单和文档，无 C++ 变更，复用上一轮已编译并通过宿主测试的正式程序。未宣称完成实际弹窗图像验收。

### 1.0.2：移除配置页

按用户要求删除 settingsUi 和“社区设置”命令。正式 HTTPS 地址及每日检查由扩展内置，忽略 1.0.0/1.0.1 留下的 preferences 设置。保留“查看昨日最佳”手动入口。无作品提示包含请求日期，不回退到前日冒充昨日。

2026-12-08 再次实测：date=2026-12-07 返回 HTTP 204，date=2026-12-06 返回 HTTP 200，作品 ID 322863085863964672。此为网站结果，并非客户端解析失败。若 12 月 7 日应有作品，需要网站检查锁定排行榜及授权筛选结果。

### 1.0.3：昨日最佳不按授权筛选

用户确认接口直接返回昨日最佳。客户端不根据 displayAllowed、downloadAllowed、license、attributionRequired 或是否提供 notice 拒绝作品。authorization 作为原始说明保留；署名为空时由作者昵称、作品名和原作链接组合显示。使用 artwork.importImage 的 URL 和图片元数据，继续校验 PNG 格式、尺寸、字节数及可选哈希。

实测 2026-12-07 返回 HTTP 200，作品 ID 323270592025464832；importImage 下载 HTTP 200，字节数与 SHA-256 匹配，扩展实际校验函数通过。权限字段为 false／license 为 forbidden 的模拟响应也能预览并点击导入。

### 1.0.4：图片校验执行时间

用户截图显示 QuickJS 在 sha256 内抛出 InternalError: interrupted。SHA-256 和 Base64 每约2ms交还执行权给原生计时器，保留完整校验，不放宽宿主20ms任务预算。补充实际 JsEngine 下2MiB图片处理回归，避免仅依赖Node运行结果。

1.0.4 验证：Node 功能回归通过；实际 JsEngine 的20ms单任务限制下，2MiB图片SHA-256与Base64处理通过，哈希与标准结果一致。只更新扩展包，主程序无需重新编译。

### 1.0.5：紧凑作品卡片

用户截图598f9c7e要求方形封面、仅保留基本信息。弹窗改为左侧200×200逻辑像素方形中心裁剪封面，右侧作品名/作者/日期/来源提示，底部仅保留导入操作及原生关闭按钮。去掉描述、重复署名和授权长文；原始authorization仍保留在数据中。图片导入继续使用完整原图。声明弹窗360×300，窗口尺寸缓存按声明宽高区分，避免继承早期大窗口。

图片裁剪使用共享 images.cover({src,size}) 原生媒体接口，异步解码和编码，限制size为16..512。

1.0.5 检查：正式主程序与媒体测试编译通过；extension-media-tests（含方形裁剪、尺寸拒绝）与Moonpx脚本回归通过。未作安装后实际弹窗截图验收。

### 1.0.6：纵向居中布局

按用户红框顺序：220×220方形封面居中 → 标题居中 → 作者与时间同一行居中 → 底部作品链接/在画布中打开/完成。隐藏默认重复页脚，仅该视图启用customFooter。新增共享align:center行与文本布局；作品链接通过HTTPS外部链接请求在系统浏览器打开。

收到的新联调文档（MoonSprite授权与发布联调文档.pdf）明确OAuth及发布仅部署于https://staging.moonpx.art，正式站未部署。后续授权/发布应独立接入测试环境，不能将该文档示例当正式站能力。

1.0.6 已编译正式主程序并更新已安装扩展。--extension-form-check 与Moonpx脚本回归通过；实际打开昨日作品窗口，核对封面/标题/作者时间/三按钮纵向居中且无重复页脚。测试站发布规则GET实测200，仅原创可用。OAuth登录和发布功能尚未接入客户端。

### 1.0.7：公共间距与内容尺寸

方形封面220px，左右各6px，总宽232px；封面后6px，标题和作者时间之间2px，操作组前6px，按钮20px高，底部6px。fitContent按内容计算高度，移除未溢出时的预留滚动条空间，保留居中。

1.0.7 正式编译、原生表单检查和脚本回归通过，已更新本机安装扩展。实际窗口核对因用户正在操作软件而停止，未宣称完成新布局图像验收。

### 1.0.8：默认间距与再次打开

保持232px宽的紧凑竖版，四周6px，文字关联2px，信息与操作分组6px。该卡片所有悬浮说明关闭（共享组件tooltip:false）。同一运行期间缓存已验证的昨日作品原图和220px方形封面；当天再次打开不再联网、哈希或裁剪。次日重新获取，重启软件后首次仍需获取。

1.0.8：正式编译、--extension-form-check、脚本回归通过；已更新本机安装扩展。缓存测试确认再次打开无新增网络请求，封面数据复用。来源登记检查本轮因共享仓库start-native.bat缺失未通过（与本次修改文件无关），未重建或删除用户启动文件。

### 1.0.9：点击立即打开

无缓存时手动打开先显示原生弹窗及加载中占位，随后网络、校验和封面裁剪完成后替换内容，不再次新开窗口；失败和暂无作品在弹窗内显示。自动每日展示仍只在作品准备后弹出。延迟网络回归通过。

### 1.0.10：以封面决定尺寸

用户明确要求覆盖此前6px规范：此卡片正文padding=2px，封面、标题、作者时间、按钮之间统一2px。220px封面+左右各2px，总宽224px。fitContent的contentWidth让渲染内容覆盖旧窗口宽度，不再继承左右空白；正文起点为标题21px+2px，底部2px。其他表单保留原默认规范。

1.0.10 已编译正式程序、通过--extension-form-check和脚本间距回归，更新已安装扩展。窗口视觉检查遇用户输入后停止，未声称像素截图验收完成。


### 1.1.0：测试站授权与作品发布

按《MoonSprite授权与发布联调文档.pdf》接入 https://staging.moonpx.art。新增社区账号与发布当前作品菜单，昨日最佳仍从正式站读取。正式站尚未部署 OAuth/发布接口，不回退到正式站请求。

- 设备码授权在系统浏览器由用户核对并确认，轮询处理 pending/slow_down/拒绝/过期/429；关闭或取消窗口终止后续轮询。
- access token 仅在运行内存；refresh token 按扩展命名空间使用 Windows PasswordVault。刷新串行并在请求前移除旧旋转令牌，响应丢失后重新登录，绝不重放旧 refresh token。退出先撤销服务端授权，成功后清理本地凭据。
- `document.exportImage` 需 document.read，调用既有 PNG 导出，读取当前帧完整合成画布；发布预览固定快照，限4096单边/10MB。暂不发布动画或多图，界面明确显示当前帧PNG。
- 从实时 rules 生成分类、标题/标签限制、原创与授权声明。可见性、评论、原创、下载、转载和反馈均由用户明确选择；核对后再次点击确认才上传并创建作品。
- multipart 由系统库生成 boundary。上传与创建分别保存稳定幂等键，按用户ID、内容和PNG SHA256区分，失败保持原键供用户重试；pending显示等待审核，不误报公开成功。
- 通用 network.fetch 支持受限自定义头（Authorization、Idempotency-Key、Content-Type），授权只允许HTTPS，携带自定义头/文件的请求不跟随重定向。文件大小在base64解码前后限制。
- 原生表单支持每项 maxLength1..1000（默认64不变），主窗口关闭通知扩展取消授权等待。

回归：`node tests/moonpx_account_test.cjs`、`node tests/moonpx_community_test.cjs`。不使用自动化替用户同意授权，不为验收自动发布真实作品。真实账号登录及服务端创建需用户实际操作后确认；尚未声明通过。

## 昨日最佳扁平响应

新响应直接提供 title、author.nickname、time、coverUrl 和 url。扩展使用 time 显示日期，通过 coverUrl 加载唯一的 1:1 封面。PNG 封面直接进入现有封面处理，常见其他位图格式经原生解码后再显示。新格式的「在画布中打开」导入弹窗显示的 PNG 封面。旧响应仍从 importImage 校验并导入原图。

1.1.0 验证：正式 exe 与宿主/网络/QuickJS测试目标构建成功；宿主测试包含隔离的Windows PasswordVault写入读取删除、导出权限与工程修订检查，网络测试包含大小写授权头的HTTPS限制、CRLF拒绝、自定义JSON Content-Type和重定向拒绝。两个Node回归及生产QuickJS 2MiB哈希/base64检查通过。测试站 rules GET200。实际程序菜单的三个入口已观察，账号/发布窗口的图像检查因用户正在输入而停止；未执行真人授权或真实作品发布。


### 1.1.1：紧凑账号与三字段发布

用户明确覆盖1.1.0的繁杂表单：仅保留标题、简介、标签。新建作品请求体严格为 title、description、tags、imageUploadIds，不发送分类、可见性、评论、原创/下载/转载/反馈声明或submitAction，也不填隐藏默认值。沿用既有上传及创建端点、浏览器授权和幂等重试；幂等身份增加simple-v1，避免与旧格式操作混用。

账号正文宽256px，发布304px，两者按内容自动收高，左右6px；相关内容2px、分组6px。发布预览缩为96px，与名称/尺寸并列；操作集中为一行居右，完成在最右。去掉重复登录描述和多余长文。复用现有原生弹窗与输入框，没有变更主程序组件或重新构建要求。

Node账号/表单/精确请求体及幂等重试、昨日最佳回归通过。未用真实账号自动上传或发布作品。

实际界面检查：正式程序已重载1.1.1，打开社区账号弹窗，确认按内容收高、两行账号状态、底部右对齐登录/完成，背景遮罩正常；点击完成正常关闭。未登录，发布表单只完成脚本布局验收，未执行真实发布。


### 1.1.2：菜单账号状态与直接发布

菜单顺序：昨日最佳作品、发布作品至社区、分割线、登陆社区账号。最后一项通过宿主menus.setItems复用原生动态菜单，登录后改为退出账号登录，启动恢复/登录/撤销后刷新。

未登录点击发布，原生提示“账号未登录，请登陆后重试”，按钮“登录社区账号、关闭”；登录按钮打开授权弹窗并开始设备码流程。已登录点击账号项，只展示“当前账号：{nickname}，是否退出登录？”，按钮“关闭、退出登录”，关闭不撤销，明确点击退出才调用revoke。

发布正文仅标题/简介/标签输入，底部“关闭、发布作品”；移除封面、尺寸、测试站说明和额外预览/确认步骤，点击发布后验证并提交同样四字段payload。状态/错误仅需要时出现，不固定占位。测试站端点保持不变。

Node菜单状态/分割线、未登录发布零导出上传、退出前零revoke与确认后revoke、表单三字段两按钮和精确四键提交/幂等重试、昨日最佳回归通过。真实授权及发布不由测试自动执行。

1.1.2补充：昨日作品、账号登录、未登录提示、退出确认和发布弹窗全部启用共享minimumContentSize，阻止缩小到控件/按钮不可见。最小宽度由声明内容宽度和素材内边距确定，高度按当前页内容确定；主动放大不提高缩小下限。

最小尺寸验收：正式Release增量构建通过；--extension-form-check退出0并生成新extension-form-smoke.bmp，含内容最小尺寸、放大不抬高下限、缩小到下限内自动纠正的原生FormWindow检查。社区菜单/登录退出提示/三字段提交及昨日最佳Node回归通过。未执行真实授权或作品上传。


### 1.1.3：修正菜单顺序与发布接口版本诊断

共享宿主presentTopMenu实际先绘制动态项、再绘制未被同ID替换的静态项。1.1.2只动态设置账号项导致账号被提前，改为一次提交完整动态顺序daily-best/publish/account-status，前两者同ID替换静态项，仅账号dividerBefore=true。未改宿主旧版菜单语义。

发布validation_error排查：本地网站create-input.ts已允许最简字段并由网站提供其他默认值；但实测https://staging.moonpx.art/api/community/artworks/rules仍返回explicitDeclarationRequired=true且无requiredFields/defaults，说明当前连接环境未更新到该契约。扩展每次提交前重新读取规则，旧契约时停止上传并提示网站需部署新接口。不会在客户端偷偷加回已删除的字段或授权声明。网站更新后直接重试即可读取新规则，保留现有幂等键与上传记录。

接口校验错误会显示字段名称与错误详情，不再只显示validation_error。Node完整菜单顺序/分割线、旧契约零上传和更新后重试、字段错误及既有发布/昨日最佳回归通过。没有替用户发布真实作品；没有改动或部署网站工程。


### 1.1.4：多行简介与内容尺寸

短错误/结果提示使用宿主autoContentWidth按实际字体和操作按钮测量宽度，切换layoutKey时重新按内容收高收宽；保留minimumContentSize下限。发布准备失败（例如未打开工程）切为error页，不再错误保留加载状态。

简介改为48px高的多行input，直接复用文本工具的PixelTextArea和同一TextAreaResizeGrip，支持Enter换行、文本本地撤销、底部32..180px拖动高度和ns-resize指针；字段高度改变同步移动标签、后续字段/按钮并调整弹窗。模型刷新/窗口缩放保留同一多行控件。

自动标题仅去掉最后的.moonsprite，大小写不敏感，用户手动输入标题仍保留。标签可用英文逗号、中文逗号或顿号分隔；重复项稳定去重，空项忽略，再按网站规则验证数量和长度。因此qwq,qwq,qwq提交为单个qwq标签。
