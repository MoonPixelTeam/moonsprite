# 查看相对明暗作用范围模块（2026-11-22）

直接依据legacy `components/app/useAppPreferences.ts` 的body class生命周期、`styles.css` 的 `body.relative-luminance-app { filter: grayscale(1); }`、App对预览面板的scope参数，以及PreferencesDialog／file-preferences的canvas默认值和app选择。

原生外观设置启用既有“画布视图内／整体（整个软件）”下拉框。保留已有画布线性光相对亮度算法；app范围额外对最终UI显示实施CSS等价的gamma编码sRGB灰度矩阵（.2126／.7152／.0722），这两个算法不能混为一谈。预览面板的继承范围参数补齐，原有显式覆盖优先级保留。参考图、色板、图标等通过显示合成处理，原素材／缓存仍保留彩色。

复用MIT许可的既有ui::Display::flipDisplay与SkiaSurface：构建从只读.cache依赖生成改编源，原始许可头保留，已有发行许可清单仍生效。以saveLayer包住原有图层循环，并在原脏区内完成整组合成后一次应用灰度；保留blend mode、alpha、软件脏区和既有GPU整帧策略。禁止逐图层分别灰度，因为非线性混合不与滤镜交换。停用时不建立中间层，无脏区时仍由原逻辑立即返回，不引入CPU扫描、像素回读或每帧偏好查询。依赖入口变动使配置失败并要求复核，不直接改.cache原件。

设置沿用既有原生草稿／预览／Cancel／Apply及偏好文件，切换作用范围、命令、当前文档或系统显示配置时使用现有窗口失效机制更新。新UI Display读取相同显示状态。范围为软件UI显示，Windows系统文件选择器、系统指针和独立Sprite HWND等不属于旧主页面body滤镜范围；不修改系统设置。显式外部皮肤仍可使用此独立显示设置。

已读取ui与LAF的MIT许可，登记实际依赖Display源码及许可证快照。实际旧版CSS已在安装的Edge中渲染，红绿蓝输出分别54／182／18，证据build/app-luminance-legacy-browser.png及json。默认Python缺Pillow，改用内置依赖运行时读取图像；未安装新依赖，未删除已有证据。

现有偏好核心覆盖默认、有效值、无效值和存储往返；唯一正式程序新增--luminance-scope-check，检查实际原生下拉框、预览／取消／应用、命令、预览继承及实际Display最终混合后的像素、无脏区不重合成、缓存／作品／历史隔离。状态：本模块实现、正式构建与定向运行完成；整体迁移仍INCOMPLETE。

首轮正式构建成功，偏好核心退出0；实际像素检查退出1。补充诊断后确认原色红为4278190335，交换后的采样为0（全透明），期望54。保持原生GPU／Display路径和矩阵断言，将诊断观察点移到完成整组合成之后、swapBuffers之前；原生窗口交换后后缓冲不可作为该帧证据。可选观察器仅诊断安装，正常运行为空，不修改生产绘图或切换软件后端。随后相同断言退出0，确认是观察时机问题；失败日志保留。

## 最终验收

唯一正式Release最终构建退出0（app-luminance-before-swap-build.log）。最新实际--luminance-scope-check在默认皮肤和显式--theme下退出均0；旧版Edge实际CSS的原色54／182／18与原生最终合成一致，含非线性Multiply混合先合成后灰度（混合结果不同量化时机允许单通道1级舍入差，纯原色严格相等）。设置／CancelApply／存储／命令／预览继承、无脏区不重合成、缓存与作品revision／history隔离通过。

受影响实际--theme-preferences-check及--preferences-catalog-check退出均0，偏好核心在模型改动后退出0。app.bmp与canvas.bmp为实际控件绘制后、交换前最终原生显示表面采样，已查看全UI灰度／画布范围彩色UI的切换；不称为物理桌面或全驱动验收。来源1103文件及快照、架构668源码／291目标、Editor边界和diff通过。原生硬件／多DPI／持续使用保留，无全量回归、版本修改、打包发布或用户数据清理。
