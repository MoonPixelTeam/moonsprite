# 最近工程重复记录排序兼容

依据 `legacy/src/renderer/src/core/home-history.ts::getRecentProjects/reorderRecentProjects`。读取不会主动去重；先稳定分区固定项。显式拖排用Map（当前分区后列表的同路径最后记录获胜），同一显式路径只取一次；未指定的旧记录逐条追加，不更新seen，所以未指定路径的重复记录仍保留。写入最后稳定固定项分区并截到24条。

原生reorder原先取同路径第一条，且在追加时统一去重，改变了旧版已保存重复数据的时间、固定状态和数量。现在使用path→最后record映射，并仅对显式排序路径去重。没有改变首次记录/重新打开的去重规则、24上限、精确原字符串身份、清空保留固定项或显式移除语义。不重写用户元数据。

实际旧版原函数经Node stripTypeScriptTypes/VM执行，3组场景通过：全部显式路径及重复/未知输入、只指定部分路径、空拖排；原始结果在 `native/build/recent-reorder-legacy-oracle.json`。原生recent-projects-tests通过，包含显式Map最后项、未指定重复保留、持久化往返后的空排序、重新打开仍去重，并保留原有固定/排序/清空/路径身份/24上限/旧原生格式回退断言。

来源覆盖1230文件和来源快照通过。唯一正式Release构建退出0，SHA-256：`d561e8cd9963af79dd102354096b03684ea662cbf76dfca664ea92b8e3fdf67d`，日志 `native/build/recent-reorder-build.log`。未启动桌面，实际卡片拖放未由此重新验收；仅后台模型和原函数对照，未操作用户最近记录或删除工程。整个最近工程/最近导出路径模块仍需按各自已登记证据和剩余兼容边界核对，不据此关闭完整工作区迁移。
