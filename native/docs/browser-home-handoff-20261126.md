# 旧浏览器首页记录承接

范围：旧版最近文件、图库置顶、首页栏目/文件夹/顺序、文件类型筛选、活动栏目、显示密度和隐私偏好。来源为实际 home-history.ts、home-sections.ts、home-file-display.ts、HomeWorkspace.tsx 和 storage.ts。本模块不等于全部编辑器偏好迁移；通用偏好、工具参数和扩展存储仍需各自转换。

正常主实例启动及现有 --import-legacy-data 入口，在创建窗口前发现旧 LOCALAPPDATA/art.moonpx.moonsprite（以及早期 moonsprite）的 EBWebView/Default/Local Storage/leveldb。没有递归扫描磁盘，不启动浏览器或WebView。只读 http://tauri.localhost、https://tauri.localhost、tauri://localhost 的生产来源，忽略开发站点；多个生产来源同时含有应用记录时明确报错，避免悄悄选错。

先对数据库全部普通文件持有拒绝写入/删除共享的只读句柄，再读取任何内容；LOCK 字节范围也必须能够立即锁定。占用、链接、不完整/坏库、超过1024文件或256MiB均明确失败并保留原件。来源文件集在冻结前后必须相同。只将这些字节放入上游 LevelDB NewMemEnv，恢复日志、CRC校验、Snappy解压和数据库自己的恢复写入全在内存，不在旧目录创建日志、锁或manifest，也不使用Windows ANSI路径打开旧库。Chromium Latin1及UTF16LE字符串转换为原生UTF8。

复用现有原生模型和文件格式：最近记录保持置顶优先稳定分区、不丢缺失路径或重复记录；读取阶段不误用写入阶段的24条截断。路径和时间若无法无损表示则报错。栏目直接复用 home::normalize，保留自定义名称、Unicode目录及顺序；显式空格式筛选保持全关闭；图库置顶按现有原生codec去重。UI无新增浏览器兼容层。

应用层转换回调与文件承接层分离。每个转换结果按来源目录/文件名/内容SHA身份建立 intent→归档→首次播种→done 账本。已有原生文件以及早期 home-recent.txt 优先保留；所有转换结果都归档在原生数据根 legacy-handoff-v1/browser-imports/<短展示ID>/<原生记录名>，冲突不覆盖。中断重试比较已发布内容；完成后的删除不复活。来源后续修订归档新版本，不覆盖已经建立的原生偏好。不会打开或删除记录中指向的作品。

依赖：LevelDB1.23提交99b3c03b3284f5886f9ef9a4ef703d57373e61be，Snappy1.2.2提交6af9287fbdb913f0794d0148c6aa43b58e63c8e3，均已核对BSD许可。bootstrap固定提交，正式Release复制两个许可文本。没有复用Chromium源码，不引入Chromium运行时。

验证：新建隔离目录中的实际LevelDB压缩SST/日志、UTF16中文记录、生产/开发来源区分、置顶/重复/缺失路径、栏目/空筛选、源占用/字节锁/坏库、源字节不变、原生冲突、发布中断续接和删除不复活检查通过0.27秒。原资源承接完整检查通过1.79秒，两项合计2.12秒。来源覆盖1253文件通过。首轮测试夹具未创建磁盘必有的LOCK，被生产准入拒绝；补正内存环境夹具。首轮正式构建因纯数据头误分类平台层而架构检查失败；改为shared数据接口，未放宽依赖规则。最终正式构建及CLI结果待补记。实际桌面和真实用户配置未操作。

外部格式证据：Chromium131.0.6778.85的 components/services/storage/dom_storage/local_storage_impl.cc（Git blob adce04404040e194301e5242e0f2ab1d181edec3）说明 _ + StorageKey + NUL + script key；third_party/blink/renderer/modules/storage/cached_storage_area.cc（608a13c2af5f7f83ab8f8e510b339999c32b9c11）定义UTF16=0/Latin1=1及字节编码；third_party/blink/common/storage_key/storage_key.cc（a77ff35a89621ea5c2c764d6c8eb50396c42997f）SerializeForLocalStorage对第一方使用origin.Serialize。仅据此实现文件格式适配，没有复制Chromium代码。缓存证据位于 native/.cache/chromium-local-storage-131。

正式CLI首轮在较深中文路径出现Windows3：完整64位SHA目录叠加原生记录名和原子临时后缀超出传统路径长度。归档已改为20位展示ID加冲突后缀，完整SHA保留账本身份；不移动测试根、不删除旧输出，以同一目录原意图继续恢复验证。

最终结果：`legacy-browser-final-build.log`及路径修正后的`legacy-browser-path-fix-build.log`正式Release构建退出0，最后源码对象时间晚于最后修改。更新后的模型/真实数据库/承接测试重新链接通过0.56秒（CTest总计0.61秒）。最终架构740源码/307目标通过，来源1253文件通过。正式exe在`legacy-browser-cli-owned-20261126-a`同一测试根续接旧意图退出0（6条新增、1条已完成）；再次运行退出0（0条新增、7条已处理）。七个实际原生文件齐全，密度large/显式空筛选保持，旧数据库各文件SHA不变。结果及正式exe SHA256见`build/legacy-browser-cli-result.json`；LevelDB和Snappy两份许可文件存在。失败日志和旧输出均保留，没有移动/删除测试目录规避路径问题。没有创建原生窗口，没有操作真实用户AppData、剪贴板或工程。全软件仍为INCOMPLETE。
