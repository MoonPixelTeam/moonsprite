# 文件格式后缀入口一致性（2026-11-25）

本模块对齐前端已支持的打开、保存与缩略图入口对最终文件后缀的处理，特别是 `.png`／`.ASE` 等前导句点文件名。整体迁移仍 INCOMPLETE；命令行启动的旧 Rust 路径接纳是独立边界，本轮没有扩大其规则。

## 实际旧版契约

`document-files.ts::fileExtension` 按最后一个句点取后缀；`saveImageKindForPath`、`sourceRasterImageKindForPath` 及文档打开入口使用该结果，允许 `.png` 等文件。`normalizeSaveDialogPath` 用已知格式的最终后缀正则，保留已有合法 JPEG／ASE 别名和大小写；改格式时替换已知后缀，未知后缀才追加。实际旧函数已执行并记录 42 个名称／目标格式结果，见 `native/build/file-extension-legacy-oracle.json`；扩展名显示标签仅由最小宿主提供，规范化函数未重写。

此前原生部分入口使用 filesystem::extension，将 `.png` 当作无扩展名；而笔刷和 GIF 拖入前轮已对齐，导致同一合法文件在打开、原格式保存和预览分派时表现不一致。filesystem::replace_extension 还会将 `.png` 改存 JPEG 变为 `.png.jpg`，旧版应为 `.jpg`。

## 实现

复用已有文件识别头 `image_file_signature.h`，增加最终文件名句点提取与替换 helper。已支持格式后缀都是 ASCII，仅对 ASCII A–Z 折叠，未知 Unicode 后缀仍保持未知；避免将宽字符缩窄成字节造成错误匹配。

接入现有 Editor 打开／扩展包入口、普通栅格解码、saveImageFormat、原格式保存目标、ASE 保存策略、另存为／导出选择器后缀校验、已知后缀替换及最近图片／ASE／PSD／原生工程和备份预览。图片笔刷复用共同 helper，去掉前轮局部的相同解析。没有新增格式、猜测内容或另建文件路由，既有 GIF 内容签名优先仍保留。

原生工程备份仍禁止作为直接保存目标；无效已保存身份不回退覆盖来源，JPEG／ASE 家族别名保持，未知后缀仍追加。预览只修正原来错误的格式分派，不改变解码／缓存／采样算法；原来不能成功生成的点文件工程预览不存在需清除的合法旧缓存，不删用户缓存或改变应用版本。

## 检查范围

扩展既有 imported-image-names 测试：三种名称前缀 × 九种格式及 GIF 内容 PNG，共 28 个真实文件。检查完整名称、来源、干净／无历史、原生工程名称像素重开、原文件字节和每个图片的缩略图尺寸；另检查 `.moonsprite` 与 `.moonsprite.BAK` 的实际工程缩略图分派。

既有 image-save 测试补入已支持前导句点格式的保存目标矩阵及已知后缀替换、未知后缀追加、ASE 别名、原生工程点文件路径；继续原格式保存、备份拒绝、像素隔离、透明度／结构损失及 GIF 帧时长断言。没有为低影响字符串处理新增重复测试目标。

前导句点格式与旧前端规则一致，属于迁移修正，不是新增产品取舍。前轮低位深灰度／索引色 PNG 缺陷的两项选择继续待回复，不通过本轮默认替用户决定。

最终 3 项 CTest 共 2.01 秒通过，见 `native/build/file-extension-final-ctest.log`；实际 `--aseprite-save-check` 在最后原生保存回退修正后 exit 0，7.4294622 秒，见 `file-extension-final-native-save-result.json`。唯一正式 Release／公共头编译与最后回退修正构建均成功，见 `file-extension-final-build.log`、`file-extension-fallback-final-build.log`。来源覆盖 1208 文件与快照、架构 723 源文件／302 目标及差异空白检查通过，strict 因整体未完成预期返回 1。最后仅改 Editor 回退后缀，不重复无生产变化的图片核心矩阵。

源码核对和实际程序检查不等于人工文件选择器、多显示器或启动参数验收。无新增控件、布局、图标、版本、打包、发布、外部工程或用户数据清理。
