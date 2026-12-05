# 工程信息日期解析与区域格式（2026-11-24）

## 来源与实现

直接依据`legacy/src/renderer/src/components/ProjectInfoDialog.tsx`的`formatDate`及统计字段`toLocaleString`。复用仓库已固定版本的QuickJS-ng Date.parse，保留无效日期显示“-”；日期与数字由现有系统ICU路径格式化，默认使用操作系统区域与时区，独立于界面语言。图层和组数量仍为原来的普通整数文本。

原extension_js_locale.h中的SystemIcu加载器原样提取为system_locale.h，供扩展时钟和工程信息共同使用；它只依赖系统API，按现有架构规则登记为platform。扩展时钟的格式化正文不改。QuickJS继续使用已有MIT依赖及现有内存/栈限制，窗口创建一个只用于两个日期解析的上下文，不执行用户脚本。

初次对照发现V8日期格式的AM/PM前空格为普通空格，而系统ICU为窄不换行空格；只在日期输出处对齐，数字分组的窄空格保留。补充远古日期后发现ICU默认1582年儒略历切换；显式采用Intl对应的连续公历，时间戳及各时区偏移不改。

## 验证进度

540组实际legacy formatDate/Date/Intl对照通过：9区域×3时区×20日期，含偏移、无效值、闰年归一化、日期-only和本地时间、夏令时、1970年前、year0、扩展年份和最大日期；数字含0、大整数和MAX_SAFE_INTEGER。第一轮差异及修复后结果保留在build日志。

初次正式构建被正确的架构规则拒绝（提取文件曾被默认UI归类）；现已将系统ICU加载器更名并登记为platform，完整架构检查通过。最终正式Release和两个测试目标构建成功。标准CTest中project-information-format的540组实际旧版对照0.28秒通过，existing extension-js运行测试25.20秒通过（共25.55秒）。正式`--project-information-check`九语言/默认与最小窗口/只读检查5.670秒通过。

来源1166文件和快照、架构703源码/296目标、diff检查通过；strict保持1。本轮关闭此前登记的标准日期/已验证常用格式解析及系统区域显示缺口，不承诺不同JS引擎对全部实现定义日期写法完全相同；无新增人工截图，全软件替换验收仍未完成。
