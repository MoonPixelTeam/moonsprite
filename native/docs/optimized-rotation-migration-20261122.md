# 优化旋转算法设置与笔刷遮罩（2026-11-22）

状态：本模块功能接入与定向验证收拢，整体迁移仍INCOMPLETE。

实际legacy tools-brush.ts的optimizedRotation布尔参数只选择非零角度线形笔刷的遮罩算法；图片笔刷提前返回不受此项影响，选区内容变换的RotSprite是独立参数。默认true。原生既有selectionBrushFootprint固定使用开启分支，本轮补实际关闭分支：输出像素中心逆映射到原始方形印章，JS舍入后只保留源水平线行。

BrushOptions增加默认true的事务值，Editor从全局偏好派生普通画笔／橡皮、选区笔刷、柔化和形状的参数副本，不覆盖用户独立笔刷预设。预览和实际收集共用同一mask；16项FIFO缓存包含算法开关，切换不命中另一算法的旧轮廓。已有Document动态笔画、自由源委托、索引／RGBA采样、选择裁切、对称和平铺／历史继续复用。

初轮2640真实旧版形状／尺寸／角度／开关对照在size2,line,-135°,disabled出现1像素差异。定位两项浮点边界：Windows CRT与V8三角函数末位不同，且floor(value+.5)在value略小于.5时可能先舍入成1，不能完全替代JS Math.round。由旧版oracle执行器生成[-360,360]整数角度的721组cos/sin常量，并使用floor与fraction比较实现JS舍入，不放宽像素容差。表仅替代这些实际工具角度的数学末位，其他角度仍用原生三角函数。

同时移除动态遮罩路径对小数角度的先行取整，将形状工具重复的小数遮罩实现改为复用公共helper；柔化和瓦片源路径保留原小数角度。真实旧版oracle扩展到4080组，包含12种小数角度。新定向核心目标检查确切行跨度、算法区别／缓存和真实Document动态笔画像素、UndoRedo；正式入口检查实际选区笔刷、单次mask历史、Cancel／UndoRedo和设置Cancel／Apply，不把本开关混同RotSprite。

初轮核心构建成功，设置默认／持久化核心检查通过；上述像素差异仍在修正验证中。唯一正式Release与正式入口待完成。

## 核心对照结果

`optimized-rotation-exact-core-build.log`构建退出0，实际optimized-rotation-tests读取4080组真实legacy行跨度全部通过，并通过动态笔画像素／单次提交／UndoRedo。721组整数角度表由本机Node v24.19.0执行同一旧版计算表达式生成。初次加入三角表后仍在同例失败，进一步确认floor(v+.5)的加法舍入问题；改用整数部分／分数部分的JS舍入后通过，没有删减失败角度或放宽容差。小数角度直接复用公共helper，形状原有重复实现已移除；没有将全局开关绑定到图片笔刷或选区RotSprite。

首选项核心默认true、false编码往返检查已通过；正式Release／真实工具与设置入口仍待验证。

## 最终边界补齐

继续按实际源分支补齐abs(angle%360)<0.0001的零角度判定；oracle增加阈值两侧到4560组。小数27.5°加入真实Document动态绘制／UndoRedo，不只对照遮罩。`optimized-rotation-boundary-core-build.log`构建退出0，4560组及动态历史检查实际退出0。

实际useCanvasShapeCommit.ts显式将optimizedRotationEnabled传给paintBrushPath，因此曲线预览和提交也从同一全局偏好派生BrushOptions。正式夹具固定replace选择模式并排除图片笔刷，避免读取用户工具配置影响几何检查。中间official构建经核实PID43520属于本轮CMake构建后主动终止其进程树，取得终止状态后才修改源码；不是超时重开或编译期间写入。最终构建保留唯一正式产物路径，日志optimized-rotation-final-build.log；运行验证待完成。

## 正式程序与最终验证

唯一正式Release最终构建退出0：`native/build/optimized-rotation-final-build.log`。实际`--optimized-rotation-check`通过Start-Process -Wait -PassThru获取退出0，包含真实原生选区笔刷两算法的精确占用、可区分的不同遮罩、单次mask历史／作品像素不变、Undo／Redo／取消／捕获释放、真实设置控件启用与Cancel／Apply，以及与选区RotSprite独立。主画笔／橡皮由activeStrokeBrush派生全局值，曲线的预览和提交均传同一派生副本；不保存为用户单独笔刷预设。

最终editor-preferences核心实际退出0。受影响`--gradient-shape-check`、`--tile-repeat-check`的adaptive-feedback阶段实际退出均0，复核共享形状／曲线和自适应画布反馈。4560组实际legacy核心对照及动态像素／历史已通过，未重复无关全量测试。来源1097文件及证据快照、架构664源码／291目标、Editor边界和diff检查通过。

没有新增布局／字体／图标，无新整窗图像或物理输入验收，也没有发布／打包／修改版本／删除用户工程或缓存。物理鼠标／数位笔、多显示器DPI／GPU与持续使用替换验收保留；本结果只收拢该算法设置及相关笔刷路由，不代表全部软件功能迁移完成。
