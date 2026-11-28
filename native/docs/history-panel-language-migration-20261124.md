# 历史面板语言刷新（2026-11-24）

## 旧版语义

`HistoryPanel.tsx` 仅将起点通过 `history.start` 按当前语言显示；普通记录直接绘制已保存的 `entry.label`。例如 `workspace-commands-layer-creation.ts` 在创建操作时调用 `tr('workspace.history.newLayer')` 后将结果存入历史。语言切换不得把已有记录全部重译，也不能改变隐藏类型身份和真实历史位置。

## 修改

原生历史列表此前只依赖文档history revision和显示设置revision，语言单独变化不重建列表。现在额外识别当前语言变化，起点使用当前译文，普通记录仍保留原始标签／位置／未来状态。仅语言变化时保留列表滚动，不强制跳回当前记录。偏好读取／写入错误和不可读文件保留提示接通九语言，底层错误详情保持。

## 验证及边界

唯一正式Release成功；完整 `--history-panel-check` 7.4065942秒、exit0（`native/build/history-panel-language-validation.json`）。九语言起点在没有文档历史变化时更新，原记录名称／位置／栈不变；原历史跳转、类型过滤、渐变和多边形局部撤销、键盘焦点、延迟命令、局部刷新检查均保留。来源1174与快照、diff通过。

没有新增偏好写入失败专用夹具或人工截图。各命令创建新历史记录时的全部语言生成仍待逐项核对，本轮不以显示层强制重译替代，整体INCOMPLETE。
