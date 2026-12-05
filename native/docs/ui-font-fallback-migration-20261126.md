# 九语言缺字回退模块（2026-11-26）

用户最新授权“不用提问，直接按照你推荐的最优解解决”，本轮据此采用此前推荐的仅缺字备用像素字体，取代暂时搁置。Fusion Pixel 10px 主文件不变，字号与默认整体2×不变，不改翻译或移除语言，也不修改用户作品字体。

## 来源、许可和必要适配

实际九语言legacy字典共每种3397条；旧报告已发现俄文59种、语言名6种及韩文U+2047缺字。Ark Pixel正式10px包2026.11.10同样没有这些字形，因此没有接入该包。网络获取的失败记录不作为字体缺字证明；最终使用取得的真实字库内容核对。

备用来源为公有领域Misc Fixed 6x10 revision1.35，保留原始BDF及上游COPYING，完整URL、SHA和再生成方法见[字体来源](../assets/fonts/README-ui-fallback.md)。字体自身和上游COPYING均明确public domain，允许再分发和修改。此许可独立于原Fusion OFL，两者各自保留。

`make-ui-font-fallback.py`固定源SHA，完整承接66个俄文字母的原始位图；只将BBX y从-2移到-1以适应现有9/1行基线，十像素高、六像素前进宽度。U+2047用原始问号五像素墨迹并排组合为十像素单字形，保留Unicode字符/光标/长度，不替换翻译字符串或输出问号占位。生成字体采用独立MoonSprite名称，共67字形。

PixelFont先加载现有Fusion，再从同目录加载补充BDF；已存在字形优先，补充资源不覆盖主字形。draw/measure/inkBounds/缓存继续共用同一字形表，无系统字体安装、动态系统字体回退或隐藏浏览器。未知其它字符仍采用原有缺字标记。正式assets目录复制沿用现有CMake流程。

## 检查和边界

`check-ui-font-coverage.cjs --strict --output native/docs/ui-font-fallback-coverage-20261126.json`逐一加载实际九套legacy目录，全部缺字为0；主25314字形加67补充字形，共25381。静态覆盖仅证明当前目录的非空白字符存在，不等于全部窗口布局或用户任意输入均覆盖。

`ui-font-fallback`离屏检查通过（CTest0.49秒）：完整俄文字母/U+2047存在、未知字符保留缺字标记；原Fusion中英混排宽度不变；全部67补充及A/中/缺字标记共70字形的实际native绘制逐像素/advance与独立BDF行解析在1×和2×一致。既有全部字形ink bounds及透明度/裁切/缓存绘制等价检查仍执行。只创建内存表面，不创建窗口或接收输入。

实际混合语言1×/2×样张由同一native绘制路径生成至 `build/ui-font-fallback-owned/font-1x.bmp` 和 `font-2x.bmp`。已检查1×和2×图，俄文字母、重音和双问号清楚可见，中英日韩与拉丁重音未变。该图为离屏样张，不作实际桌面控件/IME/多DPI通过声明。

首次来源登记误将两个新记录放在assetTransfers数组，覆盖门禁明确拒绝；已移回files数组并保持原有assetTransfers，最终覆盖1235文件/来源快照通过。架构728源/304目标通过。尚有其它已知迁移缺口，strict整体不宣称通过。

唯一正式Release构建退出0，日志 `build/ui-font-fallback-formal-build.log`。exe SHA256为 `d6a342bbf730dbd8057750f7f55b57304b494d8d27153d0cd6c7b670a1c67b13`。正式目录的主字体、补充字体、未修改来源和COPYING均与源码资源逐字节一致；主Fusion SHA继续为 `08f9ccc3866282137c8b1f56697c0a4d12fb367b34b0f7ad17f4608cc1ae515d`。结果和九个相关输入SHA见 `build/ui-font-fallback-result.json`。没有启动正式应用或窗口。实际九语言窗口布局、长标签/输入、系统DPI与设备验收继续按总验收清单执行。缺字源问题不再作为产品取舍或源码阻碍；不由本模块宣称全软件已完成。
