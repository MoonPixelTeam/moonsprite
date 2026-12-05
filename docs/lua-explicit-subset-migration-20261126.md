# Lua 公开兼容子集与占位接口策略（2026-11-26）

用户最新委托“不用提问，直接按照你推荐的最优解解决”。本轮固定原生公开子集、将旧占位明确拒绝，并保留真正提交宿主的已有能力。这关闭此前等待产品选择的占位策略问题；没有把不支持接口写成实现完成，也不承诺全面Aseprite兼容。

## 实际基线和许可

MoonSprite实际迁移基线仍为 `legacy/src-tauri/src/platform_scripts/lua_api.rs`（SHA256 `864fc6e2d3022173fb6a8349a7b0c1c70ade63224e66cd2494a3de793f16c50e`）。Lua5.4/mlua0.10.5和原MSE/结果接纳继续复用。原旧文件不修改；原生通过构建时精确匹配的适配器修改生成文件，锚点有漂移即构建失败。

公开对标固定为本仓库缓存Aseprite提交 `14fe117e853bd642672e72018166239506060cd4`；读取了app_object.cpp、layer_class.cpp、dialog_class.cpp及EULA。它们用于区分真正刷新/撤销、真实窗口bounds和父/排序/continuous语义，不复制EULA覆盖的应用实现。原生组件仍按仓库既有MIT UI/laf边界使用；兼容目标不是一项新许可证授权。

## 按接口公开的结果

| 接口 | 本轮原生状态与原因 | 脚本迁移方式 |
| --- | --- | --- |
| app.refresh() | 不支持；旧无操作不能模拟worker中同步提交/刷新 | 正常返回文档编辑后宿主自动刷新；去掉旧无操作调用 |
| app.command.Undo()/Redo() | 不支持；没有同步历史命令/重新取快照协议，不能把在途事务假装撤销 | 本次脚本失败抛错由事务回滚；已提交结果使用编辑器Undo/Redo。Runtime JS的document.undo/redo仍是另一个已有真实入口 |
| Dialog.newrow() | 不支持；旧函数只返回自身，当前原生表单按控件列表纵向排列 | 按原生表单顺序声明控件；不得把去掉newrow声称为上游行布局等价 |
| Dialog.repaint() | 不支持；旧函数无操作，不提供自定义绘图刷新 | 已有Dialog.modify继续发布实际原生控件更新 |
| Dialog.bounds | 不支持；不再返回伪造的零矩形 | 不在worker内做窗口定位／命中；宿主负责窗口布局 |
| Layer.isContinuous读/写 | 后续已接真实宿主auto-link读写；旧代理硬编码已移除 | 见[lua自动链接模块](lua-auto-link-migration-20261126.md)，支持事务、历史与保存 |
| 已有宿主Layer.stackIndex写 | 后续已接真实宿主排序事务 | 保留旧版全局底部一基索引，移动限制在当前父组内；见[排序模块](lua-stack-host-migration-20261126.md) |
| 已有宿主Layer.parent写 | 后续已接真实宿主组移动事务 | 组ID字符串或nil，见[父组模块](lua-parent-host-migration-20261126.md) |
| 本次新建Layer.stackIndex/parent写 | 有限支持，保留真实旧版创建结果中的placement字段 | 给新建图层设置一基stackIndex和字符串组ID/nil；由既有原生创建事务接纳，保留错误/UndoRedo/保存规则 |

拒绝发生在proxy状态改变之前，错误包含 `Unsupported native Lua API`、具体接口和可用路径。返回类型存在不等于支持：没有继续返回nil、自身或零矩形来伪装宿主操作。既有Layer的parent/stackIndex读取保留其真实调用快照，Image/Cel/Palette/Frame/Tag/Range等已有有限边界继续由专项台账约束。

`app.getCompatibility()`每次返回独立能力描述表，`policy='explicit-native-subset-v1'`、固定baseline，以及上表成员的unsupported/created-layer-only/host状态。修改返回表不改变后续报告。该函数只描述这批争议成员，不是全API枚举；`mse.capabilities`继续只描述MSE，不能据此推导全部app/对象能力。

## 随附迁移例子

`assets/examples/lua/native-subset.lua`使用实际clone/newLayer/newCel及新图层parent/stackIndex复制当前Cel，没有占位refresh/Undo或伪造窗口几何。正式assets沿用同一发布目录复制，不写入用户脚本目录。旧随附moon-phase.lua和示例扩展Lua文件没有这些占位调用，因此无需更改旧资源；原生worker继续验收seed例子。

旧lua_api.rs内嵌测试中的shadow/box/连续属性脚本确实使用了无操作，生成的原生测试将它们改为明确断言拒绝，保留同一其余能力断言；这不是原旧版本运行通过声明。连续属性不再算宿主能力，新建父/排序仍被实际测试保留。

## 验证

真实worker检查全部拒绝路径、错误文字、能力表隔离、proxy拒绝前值不变、事务内queued pixel回滚、未知命令／工具继续拒绝；随附新例子在实际worker运行产生真实创建结果。原生Invocation检查新建图层parent/stack→一次宿主创建→UndoRedo→工程编码重开；逐个不支持接口前排队像素后让调用失败，实时宿主像素/历史/修订全部不变。不会把构建或worker测试当作真实桌面窗口运行。

初次Rust适配器嵌套raw string定界符错误，已修正；新Invocation夹具最初将需更新的Target误声明const，已修正。首次Rust完整检查17/18，剩余旧box夹具仍调用无操作Undo/Redo；生成测试已同步明确拒绝，最终18/18通过（0.07秒）。均保留失败日志，不通过改生产行为恢复虚假成功。

最终完整lua-script-runtime和lua-script-invocation均通过（0.20秒/7.59秒，CTest共7.85秒），见 `build/lua-explicit-subset-accepted-ctest.log`；覆盖随附例子及全部新增原生创建/拒绝检查。两项夹具错误也保留：sample的__FILE__ UTF8路径最初当窄字符路径打开导致文件找不到，现用u8path；手工构造fixture的空sourceArchive原本不具备可编码基线，现按已有新快照入口清除后编码，不改真实归档准入。

唯一正式Release构建退出0，日志 `build/lua-explicit-subset-verified-build.log`。之后只更新测试/示例和文档，正式Rust/C++行为无变化；新增例子按既有assets目标路径复制并核对源码/Release逐字节一致。Rust完整18/18检查为 `lua-explicit-subset-rust-final-tests.log`。来源覆盖1239与快照、架构和差异检查通过；strict全软件缺口继续保留。未启动桌面、不修改旧Lua源、用户工程或用户脚本。仍不支持的成员在公开表保留，不将此记录解读为全软件或全部Lua能力完成。

正式exe SHA256：`b8e339d1c3f3a6c8e52908a2e59967e522c5af889400287c369cf5f32894cc49`；相关输入和证据索引见 `build/lua-explicit-subset-result.json`。

2026-11-27补充：app.getCompatibility().api现明确报告Range.cels活动图层known-Cel限制及Layer.cels/cel调用快照已知Cel限制；实际查询行为不变。后台runtime检查与正式构建通过，详见lua-range-selection-compatibility-20261126.md末节。
