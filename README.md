# TDSB · the-damn-small-bili（该死的小哔哩）

**TDSB = the-damn-small-bili = 该死的小哔哩。**

> 名字说明：名字里的 **damn / 该死** 是作者的自嘲，骂的是 **TDSB 这个又小又破的软件自己**，不是哔哩哔哩，也不是任何个人或公司。TDSB 是独立开源的第三方客户端，不是哔哩哔哩官方产品，与哔哩哔哩官方无关。

> **地区与合规提示：本软件未取得中国大陆互联网电视牌照（互联网电视集成业务 / 内容服务许可）。为降低合规风险，我们不推荐在中国大陆地区安装、预装或分发本软件；电视版、手机版和 Windows 版均正常提供安装，不按 IP 地区强制拦截。非中国大陆地区可正常安装使用，但请遵守当地法律法规。**

[官网 / 项目主页](https://xiaowu152.github.io/the-damn-small-bili/) · [下载最新版](https://github.com/xiaowu152/the-damn-small-bili/releases/latest) · [宣传片（B站）](https://www.bilibili.com/video/BV1LNUkzSE6z/) · MIT 开源

搜索关键词：TDSB、the-damn-small-bili、该死的小哔哩、小哔哩、bilibili 客户端、第三方哔哩哔哩客户端、Windows 7、Win32、C 语言、极简客户端。

**独立第三方项目：TDSB 不是哔哩哔哩官方产品，与哔哩哔哩 App、站长徐逸（Bishi）及运营主体上海幻电信息科技有限公司（及其关联公司）均无关联，未获授权、认可或合作。**

有 bug 请提 issues，也欢迎 PR。

一个用 C 写的极简第三方客户端，用来刷哔哩哔哩：Windows 7+ 桌面版（Win32/GDI + WinINet，单 exe 静态编译）和 Android 版（NativeActivity + JNI）。

## 宣传片

30 秒，全代码绘制的 SVG 画面：[在哔哩哔哩观看 TDSB gui-48 宣传片](https://www.bilibili.com/video/BV1LNUkzSE6z/)

## 功能

- 首页推荐 / 热门 / 直播、搜索、视频详情与播放
- 电视模式（Android TV）：支持遥控器方向键虚拟光标、OK 确认、频道键/翻页键滚动列表，并声明 LEANBACK_LAUNCHER 入口；**电视模式会隐藏番剧/影视分区并拦截番剧、付费视频、付费课程与充电专属内容**；**未取得中国大陆互联网电视牌照，中国大陆地区不推荐安装**
- **Windows 版自动识别电视遥控器**：启动时扫描蓝牙与 USB/无线 HID 设备；设备名称或 HID 产品名包含 `CMCC`、`遥控`、`Remote` 等关键字，或某个注册为键盘的 HID 设备没有字母/数字键区、只声明方向键/回车/ESC/音量等少量按键时，自动按电视模式启用上述屏蔽；普通 Windows 键盘、鼠标与桌面模式保留番剧/影视与付费内容
- 普通视频：默认使用 Windows 自带 Media Foundation + DXVA2 硬解，无需安装第三方解码器；设置页可切换「硬解 / 软解」；支持 0.25x～200x 倍速
- 画质控制：播放底栏按 360P / 480P / 720P / 1080P 循环切换，显示实际返回清晰度（含 480P/720P60/1080P+/1080P60/4K 等标签修正）
- 续播进度：按 bvid+cid 自动记录播放位置（每 5 秒写入，暂停/退出/切清晰度时补写），历史页显示进度条，再次打开自动续播；接近片尾看完自动清除
- CC 字幕：多轨切换 / 关闭、记住语言选择，字幕列表与正文落盘，离线缓存视频也能显示；下载完成自动预取字幕
- 直播播放：本地回环中继补 UA/Referer，MF 播放 FLV
- 弹幕、评论、点赞/投币/收藏/关注、稍后再看、收藏夹、历史
- 个人中心、登录（扫码 / 账号密码 / 短信验证码，带极验拼图与滑块处理）
- 下载设置弹层：下载清晰度独立于播放清晰度（360P/480P/720P/1080P，持久化），多 P/合集视频支持一键批量下载全部 P（后台逐页解析，避免卡界面）
- 下载并发：默认 2 个下载线程并行，可在设置页切换 1/2/4；设置页同时可切换默认下载清晰度
- 下载任务管理、离线缓存、流式缓存自动清理
- 6 语言界面：简体中文、繁體中文（中國台灣）、繁體中文（中國香港）、English、日本語、한국어
- 在线更新：读取 GitHub Releases，按版本号比较，更新时直接替换安装目录 exe
- Windows NSIS 安装器：开始菜单/桌面快捷方式、控制面板卸载项、卸载时可选择清理数据

## 下载

前往 [Releases](https://github.com/xiaowu152/the-damn-small-bili/releases/latest)：

- `the-damn-small-bili-setup-gui-N.exe`：安装器（推荐）
- `the-damn-small-bili-win.exe`：Windows 便携版单文件
- `the-damn-small-bili.apk`：Android 版

Windows 版签名证书是作者自签（签名者 `xiaowu152`），首次运行系统可能提示“无法验证发布者”，确认来源后选择运行即可。仓库根目录的 `the-damn-small-bili-cert.cer` 即这张 `xiaowu152` 自签证书，可手动导入“受信任的发布者”。

## 构建

### Windows（在 Linux 上交叉编译）

依赖：`i686-w64-mingw32-gcc`、`mingw-w64-tools`（windres/objcopy）、`libz-mingw-w64-dev`、`nsis`。

```sh
i686-w64-mingw32-objcopy -I binary -O pe-i386 -B i386 font16.bin /tmp/font16_win.o
i686-w64-mingw32-windres app.rc -o /tmp/app_win.o
i686-w64-mingw32-gcc -std=gnu99 -O2 -DBILI_EMBED_FONT -mwindows -static -s \
  -o the-damn-small-bili-win.exe gui.c /tmp/font16_win.o /tmp/app_win.o \
  -lgdi32 -luser32 -lwininet -lwinhttp -lws2_32 -lmfplat -lmfreadwrite -lmfuuid \
  -lole32 -loleaut32 -lshlwapi -lshell32 -luuid -ladvapi32 -lwinmm -lm \
  -lstrmiids -lquartz -lz

makensis installer.nsi   # 生成 the-damn-small-bili-setup-*.exe（先确认 installer.nsi 里的版本号和 OutFile）
```

### Android

需要 Android NDK r26b、Android build-tools 34、platform 33 的 `android.jar`、JDK 17。见 `apk/build.sh`，把 `font16.bin` 复制到 `apk/assets/font16.bin` 后执行：

```sh
sh apk/build.sh
```

## 源码结构

| 文件 | 说明 |
| --- | --- |
| `gui.c` | 桌面/Android 共用主程序源码 |
| `i18n.h` | 基础界面字符串表（6 语言） |
| `i18n_lx.h` | 英/日/韩翻译表 |
| `i18n_zh.h` | 简→繁转换表（台湾/香港用词） |
| `font16.bin` | 内置 16px 点阵字体 |
| `stb_image.h` | 图片解码（第三方，public domain / MIT） |
| `installer.nsi` | Windows NSIS 安装器脚本 |
| `app.rc` / `app.manifest` / `app.ico` | Windows 资源、清单、图标 |
| `apk/` | Android 构建脚本、Manifest、Java 桥接源码 |
| `BUILD.txt` | 各版本构建记录与校验值 |
| `the-damn-small-bili.c` | 早期版本源码（历史存档） |

## 配置与数据

Windows 版配置、缓存和登录数据保存在 `%APPDATA%\the-damn-small-bili`。卸载时默认保留，安装器/卸载器会询问是否一并删除。

## 许可证

本项目使用 [MIT License](LICENSE) 开源。
