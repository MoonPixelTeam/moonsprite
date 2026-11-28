# 喷枪自适应预览模块（2026-11-21）

状态：本模块接入与定向验证完成；整体功能迁移及替换验收仍未完成。

## 旧版契约与承接

直接依据 canvas-render-airbrush.ts 的源点、重复映射、边界路径、粒子与最后一次stroke，以及 canvas-adaptive-contrast.ts 的 AUTO_CONTRAST_FILTER、backingBounds、adaptiveSurface 和冻结背景模式。对照其真实测试；没有按常见绘图软件习惯另造行为。

散布区域使用网格吸附中心，粒子预览使用指针位置；对称、重复坐标及绘制中选区过滤保留。邻点键使用与旧版相同的重复映射，完整覆盖重复画布时不在内部边界画线。路径由暴露的四向边组成，保持独立 moveTo/lineTo 与butt端点。粒子先合成显示，最后绘制整个自适应路径，颜色取自实际已渲染背景，包含棋盘格、图层效果、蒙版、显示模式和粒子。

描边宽度按旧版max(1,min(2,view.zoom/4))，适配为原生物理像素。大于160的空闲散布预览保留旧版只画第一位置包围框、跳过精确蒙版与粒子的处理；正常绘制中继续使用原有精确路径，正式GUI最大散布半径64未改变。专项仅以受控较大状态验证保留的空闲分支，没有新增入口或扩大参数范围。

## 原生渲染适配

复用MIT许可的LAF Graphics/Paint/Skia公开接口；不修改缓存上游源码、不恢复WebView2，不添加图标或替换既有素材。沿用已有视图旋转、镜像、矩阵、裁切和Graphics内部偏移，输入均为显示器相对的物理像素。

按描边映射后的范围和设备裁切冻结小区域背景，再通过逆矩阵把该快照作为只读着色器。位图后端直接复制裁切像素到可复用SkSurface，保留旧版多余容量超过25%才缩回的策略，并在色彩空间/像素格式变化时更换缓冲；快照由Skia COW保证不可变。GPU后端使用原生SkSurface子区域快照，避免整窗CPU回读。没有按每一边或每一像素复制画布。

最初的直接目标混合器方案被真实样本否决：路径交叉点会读到同一次stroke先前修改过的背景，破坏冻结背景语义，故已移除。最终使用不可变裁切，路径和普通SrcOver由Skia处理，保留半透明和交叉段多次覆盖。

实际浏览器的RGBA8滤镜中间值在灰度、亮度阶段量化。探针对灰145/146、邻近绿色及半透明显示：未量化浮点公式在阈值处不同。保留8位量化后，亮度literal 0.8793103448 对整数灰度字节的舍入可精确表达为 floor((51*gray+28)/58)，因为该literal略小于51/58，精确半点向下；随后仍使用contrast(10000)/invert(1)公式。不是把滤镜近似为自行指定的黑白阈值。

## 定向像素证据

make-canvas-adaptive-contrast-oracle.cjs 只擦除TS类型与模块导出语法，实际执行未修改的旧版滤镜函数与常量；真实Edge生成24组像素，包含六种矩阵、两种线宽、两种透明度、裁切与非零Graphics偏移，背景含阈值灰、邻近绿色、随机RGB和已绘制半透明粒子。输出与源码SHA256位于 native/build/canvas-adaptive-contrast-oracle-evidence.json，旧版阶段探针位于 adaptive-contrast-browser-probes.json。

12组整数变换同时与浏览器整图逐像素比较，8位通道容差2。全部24组使用浏览器已滤镜背景作为独立全尺寸只读参考，再由标准原生Skia在设备坐标绘制相同路径；生产实现则使用裁切与局部逆矩阵，两者颜色最大通道差2。标准路径覆盖率来自另一张纯色掩码，不复用生产着色器。

亚像素情况下，浏览器Skia与本机Skia124的AA覆盖率最大差49/255，最终边缘通道也可差49；分别记录而非冒充逐像素浏览器等价。整数样本仍保留严格整图断言；亚像素样本严格比较相同滤镜在本机标准覆盖率下的输出，并拒绝路径完整内部与完全外部错位。此差异是原生栅格后端适配，不是滤镜颜色断言被放宽。

## 正式入口与剩余验收

--tile-repeat-check 配合 MOONSPRITE_TILE_REPEAT_CHECK_PHASE=adaptive-airbrush：覆盖RGBA/索引工程的粒子覆盖轮廓、重复内部边界、较大空闲预览、只读内容/历史/修订和实际位图。indexed-tools既有入口作为受影响预览回归。唯一正式Release构建退出0，最终代码日志 native/build/canvas-adaptive-contrast-qa-build.log。上述adaptive-airbrush入口及受影响的indexed-tools入口以Start-Process实际取得进程退出0（两项合计2.17秒）。阶段轨迹分别位于 adaptive-airbrush-render-final-trace.tsv、indexed-tools-render-final-trace.tsv。RGBA/索引的80×64结果位图位于 native/build/Release/adaptive-airbrush-test-owned/，已单独目视检查两张：轮廓在粒子之后可见、内部保持对应普通/索引色，未把裁切小图当作整窗或DPI验收。

最终canvas-adaptive-contrast-tests执行退出0（0.54秒），最大滤镜/本机参考通道差2；早期浮点阈值、直接目标混合器、亚像素AA断言和接口编译失败均保留原日志与样本。最终参考以浏览器真实滤镜+独立标准原生路径为准，整数变换额外保留浏览器整图断言，不把后端AA差异通过大容差隐藏。

CTest已登记浏览器oracle为fixture setup及原生对照为required fixture（ctest -N核对两项），本轮已直接执行脚本/目标，不再重复生成相同样本。来源1075文件及快照、647源码/288目标架构与diff检查通过。无全量回归、版本修改、打包发布或用户数据清理。

真实鼠标、不同显示器/DPI、GPU硬件及长期使用仍未验收；不以CPU位图与文档检查替代。全软件其余模块仍继续迁移。
