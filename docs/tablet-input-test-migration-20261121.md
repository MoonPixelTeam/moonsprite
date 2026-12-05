# 原生笔输入测试区（2026-11-21）

状态：试笔、遥测、清空及页面生命周期接入与正式入口定向检查通过；整体迁移仍未完成。

## 实际旧版与原生适配

直接依据 TabletInputSettings.tsx、tablet-workspace.css、locales/tablet.ts 和 PreferencesDialog.tsx。保留独立520×100位图：按下只捕获指针并启用清空；移动更新设备／压力／按键，有按键时按max(1,pressure×8)半径绘制主题accent圆点。不是连接所有采样点的画笔轨迹，不引入作品笔刷、撤销栈或工程事务。画布尺寸映射至控件尺寸，内部仍为固定520×100。清空仅清位图并将tested=false，保留最后遥测；离开平板页或关闭首选项对应旧版组件卸载，位图、tested及遥测一起复位。

原生使用既有DialogBackground、entry.normal素材、首选项视口与滚动条、Fusion10px字体和6px／2px间距。自定义测试区取代未接通的文字占位行，清空动作复用现有按钮行，按tested动态启用；两者不是持久化设置，不开放runtimeSetting或写作品。特殊100px画布及三行遥测几何已登记统一UI规范。没有添加图标或新窗口框架。

原生MouseMessage提供PointerType、pressure和单按钮状态；笔尾类型映射pen且按浏览器笔尾按钮32显示。当前输入层不提供倾斜／笔杆旋转值，界面明确显示不可用，不用合成0冒充传感器读取。压力保留原始归一值／两位小数，不受作品压感开关影响；笔输入API停用时诊断仍能接收原始测试事件，与旧版独立测试Canvas一致。测试区本身可接收鼠标、笔和触摸，不能据此宣称作品多指导航已迁移。

## 实际验证

沿用 --device-tools-check，不新增测试目标。真实首选项控件覆盖悬停不绘制、按下不盖点、移动压力圆点、半径变化、清空／按钮启用／遥测保留、触摸原始输入、分组切换和关闭复位及作品像素／revision／history不变。原生窗口捕获在结束／隐藏／失焦／捕获丢失时释放；捕获丢失后可由其他设备继续测试。

首轮tablet-input-test-module-build和正式入口退出0；补充真实legacy卸载复位后tablet-input-test-lifecycle-final-build及入口退出0。局部control.bmp已查看，固定源stroke.bmp同时保留。最终实际结果、完整首选项图像核对和相关回归完成后追加。自动消息不是物理数位笔／倾斜／旋转／多显示器DPI或长期验收。


## 最终结果与图像范围

唯一正式Release最终构建退出0（tablet-input-test-composite-final-build.log）。--device-tools-check最终实际退出0，包含本模块完整控制／生命周期／隔离及已有笔输入／右键检查。--preferences-catalog-check实际退出0，覆盖720×600与1280×960的首选项目录、模态可达性与滚动边界；--key-display-check受影响入口实际退出0。未新增测试目标或运行全量回归。

图像核对记录：control.bmp为独立控件渲染，stroke.bmp为私有后备位图。隐藏窗口nativeSurface抓取的preferences.bmp全黑，不能当验收证据；保留该文件，改用仓库既有onPaint／paintDialog／子控件离屏渲染方式生成preferences-offscreen.bmp和preferences-narrow-offscreen.bmp。图像发现透明后备位图的默认复制覆盖了皮肤背景，改为显式SrcOver后在两种窗口下复查，画布背景／边框、遥测和清空按钮位置正常。以上文件位于native/build/Release/tablet-input-test-owned/，目录内marker标明测试所有权。

这是首选项实际组件的离屏图像核对，不是物理桌面输入／多显示器DPI验收。窄窗口上方既有未迁移的英文触控设置行仍存在长文字裁切，未把本模块称为全首选项排版统一完成。来源1088文件与快照、架构657源码／290目标、编辑器边界和diff通过。没有版本修改、发布、打包或用户数据清理。
