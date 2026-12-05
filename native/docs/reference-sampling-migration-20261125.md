# 参考图取色与有限动画末帧迁移（2026-11-25）

本模块收口已核对参考图取色入口：静态半透明通道取整、GIF／WebP 动画首帧采样，以及有限动画最后显示帧的上传。APNG 继续复用前轮已迁移的首帧采样。整体迁移仍 INCOMPLETE；SVG 完整浏览器渲染、前轮 PNG 低位深缺陷的两项用户取舍仍按独立缺口保留。

## 实际来源与证据

`legacy/src/renderer/src/components/CanvasReferences.tsx` 的 registerReferenceSampler 将指向的 HTMLImageElement 通过 1×1 Canvas、`drawImage(element, x, y, 1, 1, 0, 0, 1, 1)` 和 `getImageData` 读取颜色。播放时 DOM 图像可以显示第二／第三帧，但该 Canvas API 仍返回动画首帧。

开发生成器使用已有原生 GIF／WebP 编码器创建固定三帧样本，预期颜色来自真实已安装 Edge。实际 DOM 元素透明背景截图核对三个显示帧，显示到第三帧后按原旧版 API 逐像素裁切取色。有限及无限 GIF／WebP 四个样本均确认取色为首帧。没有把编码器生成的原始像素当成解码期望。

实测 WebCodecs ImageDecoder 对部分半透明 WebP 通道与实际 DOM／Canvas 结果不同，因此精确显示／取色断言以 DOM 截图和旧版裁切 API 为依据，ImageDecoder 仅提供时长／循环元数据。静态 PNG／BMP／基础 SVG 三个样本也按旧取色 API 生成实际预期；SVG 的 DOM 截图与 Canvas 取色存在局部通道取整差异，本模块仅确认 SVG 取色，不声称完整 SVG 显示已等价。

## 原生适配

GIF／WebP 在原 SkAnimatedImage 确认有多帧时保存首个已解码表面到前轮已有 `samplingPixels`。现有 Controller 已统一调用 `samplePixel`；播放仍更新显示 `pixels`，取色始终访问首帧，不变更帧解码器、disposal、时间轴、原始 DataURL 或工程历史。动画结束后也保留首帧采样。静态图片不增加整图缓存。

`samplePixel` 对静态图片复用 SkPixmap 的预乘／反预乘转换，模拟旧 1×1 Canvas 的通道取整；仅使用栈上两个像素，alpha=255 快速返回。原始解码像素和资源字节不变，不把采样结果写回作品或参考图。许可继续沿用已核对 Skia BSD 与仓库现有 legacy 来源。

三帧有限 GIF 回归还证明 SkAnimatedImage 在进入末帧时可能同时返回 kFinished；旧原生代码仅清除动画状态，没有读取该可用末帧，因此显示停在倒数第二帧。现复用其公开 getCurrentFrame，在结束路径上传当前可用末帧，再清理动画状态。有限 GIF／WebP 的显示末帧均按实际 DOM 核对；无限重启及第二轮也核对。

没有新增取色器、窗口、控件、坐标体系或布局；继续使用既有参考图 Controller、像素坐标映射和全局颜色采样注册。静态 SVG 显示路径不作改动，不因局部截图差异另造绘制算法。

## 验证范围

7 个实际浏览器样本包括有限／无限 GIF、有限／无限 WebP，以及静态 PNG／BMP／SVG。核对三个显示帧、期限前后、有限结束末帧、无限循环与第二轮、播放前后首帧取色、静态半透明取整、原始字节不变、工程参考图源持久化与重开，以及作品修订／历史不变。静态 PNG／BMP 另核对现有原生上传表面的显示结果；SVG 此处只比较取色预期。

初始回归先确认 GIF 后续帧采样错误；保存首帧后又暴露有限末帧未上传，均修正后才计通过。最早 WebCodecs／DOM 半透明差异已据实际入口区分，未放宽旧版取色像素断言。相关最终构建／CTest 与来源／架构结果见本轮最终日志。

最终唯一正式 Release／公共头编译成功，见 `native/build/reference-sampling-final-build.log`。9 项定向 CTest 共 22.91 秒全部通过，见 `reference-sampling-final-ctest.log`；包含 7 个本模块样本、19 个 APNG、既有 47 静态／5 动画方向样本、24064 组参考图几何／格式及实际 `canvas-references-ui` 入口（3.79 秒）。来源覆盖 1207 文件与快照、架构 723 源文件／302 目标及差异空白检查通过，strict 仍按整体未完成预期返回 1。

无新图标、版本、发布、外部工程或用户数据清理。浏览器 DOM 截图仅证明旧版语义，不冒充原生 GUI 人工图像验收；本轮没有原生人工截图或物理取色手势验收。
