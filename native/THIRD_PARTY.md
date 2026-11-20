# 原生底座依赖与许可

仅用于开发构建；首次接入日期 2026-10-12。下载缓存放 `.cache/`，不把整个 Aseprite 项目作为 MoonSprite 应用编译。复现入口为 `scripts/bootstrap.ps1`，固定提交和下载校验值均在脚本中。

| 依赖 | 固定来源 | 许可及范围 |
| --- | --- | --- |
| Aseprite UI | aseprite/aseprite `14fe117e853bd642672e72018166239506060cd4` | 仅 src/ui，自带 MIT LICENSE.txt；没有复制 app 或业务界面；默认皮肤素材现按下列独立许可接入 |
| Aseprite Default Theme | 同一 Aseprite 固定提交的 data/extensions/aseprite-theme | CC BY 4.0；原 sheet.png 和切片坐标保留，MoonSprite 样式映射有修改。署名及修改说明见 assets/themes/aseprite-default/ATTRIBUTION.md，许可原文随资源分发 |
| laf | aseprite/laf `500768cccc6447e3b7816bedbfcb378a5c5222e5` | MIT；Windows 窗口、输入、Skia 表面与字体 |
| observable | aseprite/observable `b21d07fb046b2422e940e7171340317af6518b88` | MIT；UI 信号 |
| fmt | aseprite/fmt `f781d2b9321934f881de1ddb5be1db69fae1632e` | MIT |
| clip | aseprite/clip `964847c26261f00c5e5bf9ceab622347b75cf85d` | MIT；laf Windows DND 及已有色卡等剪贴板后端；共享文本输入现经MIT UI delegate接入，验证范围见[文本剪贴板](docs/text-input-clipboard-20261031.md) |
| zlib | aseprite/zlib `51b7f2abdade71cd9bb0e7a373ef2610ec6f9daf` | zlib 许可 |
| libvpx | webmproject/libvpx v1.15.2，commit `d168454ecd099805c675d4a98c66f4891373302a` | BSD 3-Clause，保留 LICENSE 和 PATENTS；原生 VP9／VP8 视频编码，不修改上游源码 |
| libwebm | 上述 libvpx 的 `third_party/libwebm`；上游来源 `3b630045052e1e4d563207ab9e3be8d137c26067` | BSD 3-Clause，保留 LICENSE.TXT、PATENTS.TXT；直接编译原封装库 |
| Skia | aseprite/skia `m124-08a5439a6b` Windows Release x64 | BSD 及其第三方许可；含 FreeType、HarfBuzz、libpng、ICU。保留下载包 LICENSE 和 third_party 通知，发布前整理完整分发清单 |
| Windows 系统 ICU | Windows SDK `icu.h` / `icu.lib`，运行时由 Windows 提供 | 本地历史路径身份通过系统 `u_strToLower` 适配旧版 JavaScript 按区域 Unicode 小写转换；没有复制或随程序分发 ICU DLL。该接口要求 Windows 10 1703 或更新系统 |
| Fusion Pixel | TakWolf/fusion-pixel-font `2026.09.25`，10px monospaced zh_hans BDF | SIL OFL 1.1；原字体及完整 LICENSES/OFL.txt 在 assets/fonts，未修改字形。发布包 SHA256：4E0F328F55E07A971DEE491CADB5472FA71587D29C33042F799FA209EBE53E2A |

Fusion 官方源：[项目](https://github.com/TakWolf/fusion-pixel-font)、[固定发布](https://github.com/TakWolf/fusion-pixel-font/releases/tag/2026.09.25)。`fusion-ascii.png` 仅为 laf 内部字符测量准备等高图集，由 `scripts/prepare-font.py` 从同一 BDF 原样排列；实际界面直接按 BDF 的字形边界、基线和前进宽度绘制。拉丁字符可以是 5px 前进宽度，中文通常为 10px，均属同一个 10px 字号；不拉伸成等宽方块。

所有上游完整许可文本保留在对应缓存源码中；可执行文件旁需附带的 MIT 原文由构建复制。当前不创建安装包、不作发行许可完备声明。

WebM 构建工具固定为 NASM 2.16.03（BSD 2-Clause）和 GNU Make 4.4.1（GPLv3+）；仅在 `.cache/video-tools` 构建时使用，不链接到应用，不随程序分发。下载 SHA256 固定在 `scripts/bootstrap-video.ps1`；构建生成的上游脚本副本保留原版权，只适配响应源列表、Windows 长命令、Unicode 路径和 XML 转义。libvpx／libwebm 的许可与专利授权原文随正式程序复制到 licenses。

2026-10-31：构建时从锁定laf的`os/win/window.cpp`生成保留版权头的副本，仅将WM_IME_CHAR的UTF16代理对合成从错误的按位OR改为加法；原缓存源码不修改。生成副本替代原编译单元，许可仍为laf MIT，详见[原生输入法接线](docs/text-input-ime-20261031.md)。

2026-11-03：PSD 导入将旧版实际依赖 ag-psd 31.0.2 的 psdReader.ts、helpers.ts、additionalInfo.ts 中相关读取算法适配为有界 C++，应用不运行 JavaScript。MIT 版权与许可原文保留在 assets/licenses/ag-psd-LICENSE.txt，并随正式程序复制到 licenses。文档语义来自 legacy/core/psd.ts；未编译或链接 Aseprite 的 PSD 库。

2026-11-03：PSD导出继续适配同一MIT ag-psd的 psdWriter.ts、descriptor.ts、helpers.ts，涉及文件结构、五类效果的action descriptor及PackBits RLE。许可沿用 assets/licenses/ag-psd-LICENSE.txt，应用不运行脚本。


## QuickJS-ng 0.11.0

Native JavaScript execution approved by the user on 2026-11-19; MIT license. Source: https://github.com/quickjs-ng/quickjs at commit `6a9fe9af5ca0bf7c49ae697edef44864272317d1`; pinned source archive SHA-256 `bae12d2c4daae37afeb7eab563b9cfaa8bfc4b6cda70a1cf2d494116f634814d`. Full notice: `assets/licenses/quickjs-ng-LICENSE.txt`. Only the core engine is linked; quickjs-libc, CLI, native module loading and OS APIs are not enabled. The existing MoonSprite source-available license governs reused legacy Runtime bootstrap code, separately from QuickJS MIT.

2026-11-19：原生扩展素材事务使用 Windows 系统自带 `winsqlite3.dll`（Windows SDK `winsqlite/winsqlite3.h` / `winsqlite3.lib`），不复制SQLite源码或分发额外DLL；以SQLite事务适配旧版IndexedDB存储。

2026-11-20：在同一保留版权的 laf Windows 生成副本中修正拖放适配器 COM 生命周期。窗口明确持有一份引用，先 RevokeDragDrop，再释放自身引用；注册失败同样平衡释放，HWND 销毁前解除注册。修复原有 unique_ptr 提前删除与 OLE Release 访问已释放对象的问题；不修改锁定缓存源码，许可仍为 MIT。
