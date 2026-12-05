# 文字字号与字体使用偏好承接（2026-11-26）

实际来源 legacy/src/renderer/src/platform/font-service.ts 的 loadLastTextFontSize、readFontUsage、sortTextFontsByUsage 和 recordTextFontUsage；默认字号/内置顺序来自 text-cel-data.ts。两个localStorage键是 moonsprite:text-font-size:v1 和 moonsprite:text-font-usage:v1。承接到原生已有 text-font-usage.txt，正常启动/显式导入共用现有浏览器转换及持久意图。

字号按JS Number转换，先验证有限且1–512再Math.round，否则原生默认10。使用记录只接受有限正数并向下取整；Object.entries兼容对象/数组，非法JSON回退空。保留存储的原始属性名；只在实际字体查询与新记录时trim/lowercase，不能把旧大写或带空格的未命中键变成命中。原生计数由int扩大为double，沿用v1文本格式并17位精度读写，避免旧有效大计数溢出或改变排序；取消旧原生INT_MAX累加上限。

原有已存在的原生记录优先并归档旧记录；已承接后用户修改/删除不被重复导入恢复。字体资源承接见 font-library-handoff-20261126.md。本模块不改UI字体或文档内容。

实际旧版oracle通过直接执行font-service.ts；唯一依赖text-raster仅转发TEXT_FONT_FAMILIES，因此测试定向链接到实际text-cel-data.ts，避开无关渲染图依赖。覆盖空/进制/浮点/Unicode空格/越界字号，非法/数组/非有限及大计数、原始键排序。真实压缩LevelDB覆盖接线、原生修改及删除不复活；真实TextFontService覆盖大计数持久排序。集成测试发现原读取器只接受moonsprite.前缀，已补两个实际moonsprite:字体键，保留来源/锁定规则。实际旧版29组字体oracle及原109组偏好对照通过；preference-import与真实text-font通过，补读取入口/夹具换行后legacy-browser-storage通过5.02秒，覆盖原生修改/删除。曾一次出现既有brush-priority断言失败，加入错误输出后未复现，没有据此宣称发现或修复其根因。来源1266及编辑器749源码/架构309目标通过；唯一正式Release构建退出0，日志build/font-preferences-official-build.log，exe SHA256 CD11C1B593533CDAC7AF1662C5E5993889E1431A6050B5796ED4926DF7C4A8EC，桌面保持停止，整体未完成。
