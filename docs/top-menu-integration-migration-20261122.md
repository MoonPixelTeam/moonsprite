# 原生菜单入口迁移收拢（2026-11-22）

## 实际旧版依据

`legacy/src/renderer/src/components/app/AppMenuBar.tsx`只输出内置菜单和按位置排列的真实启用扩展菜单，不插入固定的宠物占位。`core/extension-contributions.ts::listExtensionTopMenuContributions`保留安装顺序、过滤disabled扩展、由扩展id/menuId组成稳定身份。`legacy/scripts/export-pet-package.mjs`声明pet-menu，位置after:window，并通过menus.setItems发布当前宠物、管理和设置项。

实际`AppMenuBar.test.tsx`的宠物测试要求运行时动态列表到达之前就能打开安装声明的菜单；动态项到达后按原id及事件派发，checked及列表清空恢复声明项。其文件导入测试明确：没有工程时可以从文件导入精灵表，当前工程和选区来源禁用。组件库Help入口无session限制。

## 原生修正与复用

移除`editor_lifecycle.cpp`中早期原型固定插入的禁用“宠物”。真实宠物菜单继续完全由既有ExtensionMenuAdapter/RuntimeDirectory/SessionHost提供；不删扩展，不改包，不另加入口或分派器。沿原有关闭菜单后重建、More折叠恢复、原Home前缀、按来源位置排序、动态名称/可见性/选中、过期代次拒绝、停用及卸载清理。修正适配器原说明中错误保留占位的描述。

公共菜单available谓词补入openComponentLibrary和importSpriteSheet，使二者在首页可用，保留pending约束。组件库沿UserGuide/Tips非取消编辑事务的信息窗口路径；文件导入复用原有chooseSheetSource及原生系统选择器。当前工程/选区导入仍要求打开文档。没有改快捷键、作品格式、图标、UI素材、版本或数据路径。

## 验证边界

旧版原始AppMenuBar.test.tsx四项已通过，日志build/top-menu-legacy-tests.log。原生已有组件库诊断改为实际菜单项validateItem/Click，核对首页与工程状态可达性；同一首页检查通过既有文件选择器边界注入Cancel，验证实际菜单调用并保持首页/未打开工程/pending状态，不能将注入称为目视点击系统窗口。

正式内置宠物模块诊断核对实际主菜单只有Home可以是非子菜单，且真实pet-menu恰好一个；继续原有实际Runtime、sprite、原生管理窗口、创建存储及停用清理。既有extension-menus检查覆盖静态/动态菜单、顺序、可见选中状态、命令、宿主设置、过期代次、启停和移除。

唯一正式Release最终构建退出0：build/top-menu-final-build.log。实际`--help-check --component-library-only`、`--extension-menus-check`、`--script-entry-check --pet-module-only`均退出0（build/top-menu-runtime-validation.json）。组件库从真实首页菜单项打开并通过原40预览及作品历史隔离检查；来源1125文件及快照、架构678源码/291目标、Editor边界与diff检查通过，strict因整体其它缺口退出1。原来的组件库命令级专项绕过了菜单available，未发现首页入口缺陷；本轮改用真实菜单项，保留原检查范围而不以直接Commands::invoke冒充可达性。没有新增像素绘制，故不新增图像验收；实际菜单展开鼠标、混合DPI、多语言和长期替换验收仍保留。总体迁移INCOMPLETE。
