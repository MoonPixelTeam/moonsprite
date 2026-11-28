# 切片与画布视图旋转迁移

切片来源：core/slices.ts、workspace-commands-slice.ts、canvas-input-slice.ts、EditorToolOptions.tsx、project-format-*、document-file-service.ts、document-export.worker.ts。来源具体SHA256和逐文件适配登记在legacy-provenance.json。覆盖元数据历史、选择、创建/组移/Alt复制/缩放、自动切片预览/取消、工程/恢复、静态/动画/精灵表切片裁切和批量文件名去重。自动切片图标直接复用PixelUtilityIcon.tsx路径。

2026-11-23更新：此前JSON切片坐标仅接受数字的差异已通过既有legacyjson::number和JS ID trim接入关闭，144个实际旧版生成的工程／导入／原生及恢复往返样本通过。切片完整交互1×／2×及属性／自动切片原生字段也已复核，见[切片编辑模块](slice-editing-module-migration-20261123.md)。不以来源覆盖替代整体软件验收。

视图旋转来源：view-geometry.ts、document-view-state.ts、canvas-input-navigation.ts、CanvasStage.tsx、AppMenuBar.tsx与app-view-shortcuts.ts。原生适配保留镜像后旋转/逆序逆变换、22.5度吸附、三种旋转指示位置、缩放锚点/屏幕平移、会话及文档视图存储、平板复位。旋转指示器7张PNG逐字节复用，光标使用原rotate素材。原生画布在物理像素坐标中绘制和命中。

文档来源检查、模型回归与正式窗口运行验收分开报告。构建与实际运行结果追加到本轮交付记录；本文件不预先声明通过，也不把provenance覆盖当成行为等价。
