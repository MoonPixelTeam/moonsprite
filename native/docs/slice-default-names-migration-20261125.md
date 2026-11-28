# 切片默认名称：普通操作与 Lua／MSE（2026-11-25）

## 旧版语义与发现

workspace-commands-slice.ts 的 createSlice／createSlices 使用当前语言 tr('workspace.slice.defaultName',{index})；lua-script-operations.ts 的 slices.create 调用同一工作区命令。已有切片名称属于作品元数据，切语言不能回头翻译；UndoRedo恢复原始名称。名称索引按创建时既有切片数递增。显式重命名仍走core/slices.ts的trim及文件名非法字符清理，导入缺失名称的英文回退另有旧语义，不在此改变。

原生document_slices.cpp和lua_script_result.cpp各自写死“切片 N”。参数／选区／切片事务已有实现，本轮不另造替代，而修复这条跨普通创建和脚本创建的共同缺口。

## 原生适配

新增document_slice_names.h小型宿主格式化边界，沿用已有history_label_language的事件线程／owner绑定模式：core只索取格式化名称，不依赖Widget、资源路径或UI模块。Editor通过已有configurePreferencesLanguage／preferenceMessage解析旧语言包的workspace.slice.defaultName，替换index；析构只解除自己拥有的回调。无宿主的核心测试保留原中文默认值。普通创建／自动切片及Lua创建均调用同一入口；脚本LiteralHistoryLabels只影响历史标签，不屏蔽元数据语言。

九语言原文按实际legacy locale表承接，包括已有德／法／西／葡等历史译文，不在迁移中自行重译。导入、显式名称、复制、保存、撤销和重做不重新调用创建命名入口，因此切换语言不改已有名称。无新增设置、控件、图标、持久化格式或整个文档序列化。

## 验证

源码证据是旧createSlice／createSlices、Lua操作分支和九份真实locale表。原生Lua调用测试绑定同一命名入口，普通创建Slice 1后由真实Rust Lua/MSE创建Slice 2，切换格式化语言再UndoRedo，仍保留Slice 2。完整lua-script-invocation CTest8.63秒通过（lua-slice-names-ctest.log）；沿用原参数／遮罩／混合像素切片事务、失败回滚和已有资源／回调检查。

正式切片检查增加九语言实际Editor语言包加载和元数据创建检查，包含两条默认名称和UndoRedo，随后恢复原语言及smoke状态，执行原画布手势／工具属性／切片表单／保存导出流程。唯一正式Release／公共头构建成功（lua-slice-names-build.log），正式--slice-check10.260秒exit0（lua-slice-names-native-result.json），九语言实际元数据和原切片流程检查通过。来源1221文件及证据快照、架构724源文件／302目标和差异检查通过；strict因其它已知迁移缺口仍退出1。自动验证与图像验收分开；本轮没有布局或字形修改，不新增图像验收结论。整体迁移仍INCOMPLETE。
