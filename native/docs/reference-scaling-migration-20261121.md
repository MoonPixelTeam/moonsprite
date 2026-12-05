# 画布参考图缩放显示（2026-11-21）

状态：功能接入及正式入口定向验收通过；整体迁移仍未完成。

旧版直接来源为 CanvasReferences.tsx 的 img.imageRendering，以及 PreferencesDialog.tsx／file-preferences.ts 和 file-preferences.test.ts 的设置。默认 smooth，pixelated 为硬边缘。此设置的实际消费者仅为画布参考图；参考图库／独立参考窗口不是该设置消费者，保持其已有显示行为，不擅自扩大产品范围。

原生 CanvasReferenceController 已有 Linear／Nearest 采样分支，但 runtimeSetting 仍拒绝其设置，导致控件不可用。本模块开放既有控件及编码写入，复用原有加载缓存、绘制矩阵、动画帧和合成。原生选项以0／1索引保存，默认平滑；错误用户输入按现有原生设置契约拒绝。不改参考图数据、取色源坐标、透明度、历史、位置或用户指定的选中素材／命中。

扩展既有 editor-preferences 测试：默认、两个模式持久化、非法索引拒绝。扩展现有 --canvas-references-check：真实解码黑白图在两种采样、0／37度旋转、镜像与1／0.5透明度下的渲染差异；平滑内部过渡／硬边缘原色、原图取色不变、缓存surface／原始数据身份、作品历史隔离；实际原生首选项可用、草稿／取消／应用。继续复用该入口原有变换／选中素材逐像素alpha命中等验证，不新增同义测试目标或全量回归。

完成后追加实际构建、入口结果和局部图像核对。不以源码核对或定向自动检查代替物理鼠标、多显示器／DPI与长期使用验收。


## 实际结果

唯一正式 Release 构建退出0（reference-scaling-module-build.log），既有 --canvas-references-check 实际进程退出0，包含新增16种采样／角度／镜像／透明度组合、实际设置UI与原有参考图完整检查。editor-preferences核心目标构建及运行通过；受影响 --reference-panel-check、--key-display-check 实际进程退出均0。查看 native/build/Release/reference-scaling-test-owned/ 下 smooth.bmp 与 pixelated.bmp 两张96×64局部图，平滑过渡与硬边缘原色可见。

来源登记1084文件及证据快照通过，架构653源码／290目标与编辑器边界通过，diff检查通过。未新增测试目标、重复全量回归、改版本、发布或清理用户数据。源码／文档核对、正式自动检查与局部图像核对分别完成；物理鼠标、多显示器／DPI及持续使用仍未验收。
