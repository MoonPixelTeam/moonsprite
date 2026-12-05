# 扩展网络字符串与 URL 入口（2026-11-25）

## 来源与范围

以真实 ExtensionRuntimeHost.tsx 的 handleRequest/network.fetch 为依据：stringParam后new URL，HTTP(S)准入、fetch字符串method/body、credentials omit、15秒计时、2MiB响应。既有worker、三线程队列、异步回执、重定向、响应字节／头、取消和代际隔离继续复用，本轮不重写网络架构。

make-extension-network-oracle.cjs执行真实旧处理器与Node fetch，以本地HTTP服务捕获真实线上字节；原生通过SessionHost／RequestHost／异步worker与Winsock服务比较23份实际方法／路径／正文。涵盖前后空白／C0、内嵌TAB/CR/LF、零／单斜杠特殊scheme、反斜杠、百分号点路径、片段、Unicode／空格／反斜杠查询、编码及原始NUL/C0/DEL、有效辅助平面字符与孤立代理正文、标准PATCH、非字符串method/body默认及HEAD。

## 发现与适配

首轮真实原生请求显示http:host、http:/host被Windows Uri报路径语法错误；三种含孤立代理正文报Unicode转换错误；后续补原始NUL查询发现Windows截断URL。原失败分别保留于extension-network-input-before-result.log、diagnostic-result.log及fixed-result.log。现于既有Uri前做必要字符串入口适配：USVString将孤立代理替为U+FFFD、有效代理对保持；去掉TAB／CR／LF，去除两端C0与空格，保留位置的控制字符／空格／DEL百分号编码，HTTP(S)缺少的authority斜杠补齐。正文仅作USVString转换，原有UTF8／NUL及Content-Type不变。

测试探针首轮漏workspace.sessions夹具，补齐后捕获；Node内建HTTP解析器会拒绝混合大小写pAtCh（旧fetch返回空字节而原生自有服务接受），因此跨服务oracle使用PATCH。没有据此改生产自定义method语义；原有原生pAtCh线上精确大小写测试保留。本地Node fetch调用实际旧宿主方法，不宣称是旧WebView2浏览器运行／CORS验收。

23份原生字节对照最终全部通过（extension-network-input-final-oracle-result.log）。仍不声称Windows Uri完全等同WHATWG URL、所有非法URL错误文案或跨源浏览器策略等价；整体迁移INCOMPLETE。唯一正式Release成功（extension-network-input-final-build.log）；23组逐请求线上字节对照通过，原完整extension-network检查29.51秒通过（extension-network-input-final-ctest.log），覆盖原方法／状态／请求正文、响应头和cookie、2MiB边界、15秒超时、权限、停用取消、回调／错误和会话隔离。完整extension-js 24.17秒通过，正式--script-entry-check --hello-runtime-only 3.616秒exit0（extension-network-input-js-result.log、extension-network-input-native-result.json）。来源1218文件／快照、架构723／302及diff检查通过，strict因其它迁移缺口仍为1。无外部HTTP端点／用户数据修改／发布，WebView CORS与完整URL parser仍明确未覆盖，整体INCOMPLETE。
