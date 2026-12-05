# 图层属性显示颜色状态（2026-11-24）

依据 `legacy/src/renderer/src/components/panels/LayerPropertyEditor.tsx`：自定义颜色控件使用 `displayColor ?? defaultLayerDisplayColor`，默认RGB为41/121/255；无色按钮只在null时选中，预设通过sameColor比较显式颜色。透明RGBA仍是显式颜色。

原生过去将缺失值映射到透明黑色，打开自定义编辑器起点错误，也没有设置无色按钮活动状态。现保留独立无色状态，用原有PixelButton active表示，编辑器起点恢复旧版蓝色。预设、自定义编辑和拖入取色清除无色状态；无色操作恢复默认编辑起点，不写入默认蓝色。预设活动状态不再由回退颜色误判。沿用现有控件、原生皮肤、事务及历史，无新增设计或图标。

唯一正式Release构建成功。完整 `--metadata-normal-grid-check` 17.389秒exit0：新增实际按钮和ColorEditorPopup打开不修改无色图层、预设选中、清除、透明自定义、单次历史、撤销重做及重开检查；既有九语言、组属性、选择随动和预览生命周期检查通过。来源1178文件及快照、diff检查通过；无新增人工图像验收。不以该颜色流程证明全部LayerPropertyEditor或全软件替换验收完成，整体INCOMPLETE。
