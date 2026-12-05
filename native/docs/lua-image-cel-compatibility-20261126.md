# Lua Image与Cel原生接纳链

本轮推进已存在的明确兼容功能，不改变仍待选择的app/Dialog/Layer占位策略。

## 实际旧版依据

`legacy/src-tauri/src/platform_scripts/lua_api.rs` 的ScriptImage clear/drawImage/clone/set_image_pixel、Sprite.newCel，以及旧测试`supports_ase_new_cel_with_image_position_and_frame_arguments`。实际旧版要求图像局部坐标、同颜色模式drawImage、超出写入忽略、源目标颜色合成、clone独立像素；newCel的layer/frame/image/Point位置参数进入created layer结果。原生worker直接复用该源码；本轮验证的是输出结果跨到原生Document后是否保留语义，不能仅凭复用源码推断。

## 已执行链路

新增真实worker脚本调用Image(2,2,RGB)、clear、putPixel、drawPixel、clone和drawImage。脚本断言克隆改写不改变源、负向目标位置裁切、越界写入忽略、GRAY源向RGB绘制拒绝；创建图层并通过newCel(frame1,image,Point(-2,3))发布。

applyRasterResult接纳实际wire后检查2×2局部面和(-2,3)偏移，逐像素保留alpha0下RGB 17/34/51与不透明4/5/6；Undo回源图层、源画布与图层数，Redo保留创建的身份与像素。再实际encodeEditableProject→readProjectManifest→prepareEditableImport→createEditableDocument，验证创建Cel的身份、局部尺寸/位置和全部原始像素。编码重开是内存归档往返，不冒充磁盘保存或UI操作。

完整lua-script-invocation CTest通过，10.29秒（总10.38秒），日志`native/build/lua-image-cel-final-ctest.log`，当前测试目标Release构建通过`native/build/lua-image-cel-build.log`。首次使用旧invocation夹具附带空sourceArchive，编码阶段报Missing ZIP directory；该前置不适合保存检查，改用正常新建Document，未修改编码器或生产行为。首次失败日志`native/build/lua-image-cel-ctest.log`保留。

## 状态边界

本轮仅测试/来源/证据变更，没有生产行为变更，不重编正式主程序。范围是RGB图像/同模式/两维小图/已有frame1/脚本新层；没有证明全部灰度/索引/TILEMAP、混合事务、所有Cel创建参数、真实Dialog或上游Aseprite版本全面兼容。现有Lua/MSE资源/事务结果仍按专项记录，Lua占位策略和上游版本仍开放。

用户保持桌面停止，本轮没有窗口或电脑操作，没有读取用户脚本/工程/恢复目录；worker脚本在测试自有目录。整体迁移仍未完成。
