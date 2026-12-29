# WebAssembly 试运行

在项目根目录用 PowerShell 执行以下命令。已经编译过时只需启动服务器。

```powershell
./tools/build_wasm.ps1
python tools/serve_wasm.py
```

打开 [本地游戏](http://127.0.0.1:18736/)。请使用根目录的 `index.html` 入口。Qt 自动生成的 `pig4.html` 没有本项目的触控检测和启动提示。

## 窗口绘制

默认检测 WebGL 2。可用时由 `QOpenGLWindow` 绘制原来的 QWidget 控件树，3D 场景仍由 CPU 渲染。浏览器无法创建 WebGL 2 测试上下文时，启动原来的 QWidget 窗口。遇到黑屏或驱动兼容问题可打开 [强制软件绘制](http://127.0.0.1:18736/?gl=0) 进行对照。输入模式与绘制方式独立，参数可以组合，例如 [触屏与软件绘制](http://127.0.0.1:18736/?touch=1&gl=0)。

游戏和 [幻灯片基准](../tools/slidebench/README.md) 共用 [窗口适配层](widgetwindow/widgetwindow.cpp)。Qt 6.10.1 之前的构建会链接 `npot.js`，在 WebGL 2 上补报非二次幂纹理支持。该脚本依赖 Emscripten 3.1.56 的内部接口。升级 SDK 后请复测大图的纹理上传次数。诊断参数 `?gl=raw` 可临时关闭此脚本。

## 构建环境

本机的 Qt WASM 组件和 Emscripten 位于 `build/wasm-env`，清空整个 `build` 会一并删除它们。只清理本目标时用 `build/wasm`。构建脚本在退出时恢复环境变量。

换机器时需要以下组件。

- Qt 6.8.3 桌面版和同版本 WebAssembly 多线程版，使用 Qt Base 即可。
- [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html) 3.1.56。安装并激活对应版本后运行 `emsdk_env.bat`，再从该终端打开 PowerShell。
- CMake、Ninja、Python 3 和 Node.js。

可以通过参数指定安装位置。示例中的路径按本机实际位置调整。

```powershell
./tools/build_wasm.ps1 -Emsdk D:/emsdk -QtWasm D:/Qt/6.8.3/wasm_multithread -QtHost D:/Qt/6.8.3/msvc2022_64
```

## 运行与部署

- 默认根据浏览器主指针选择输入模式。[强制键鼠](http://127.0.0.1:18736/?touch=0) 用 WASD 移动，按住左键拖动视角，F 交互，空格跳跃。[强制触控](http://127.0.0.1:18736/?touch=1) 使用 Android 的双指操作、跳跃和交互按钮，建议横屏。飞镖在两种模式下都用拖动瞄准和屏幕按钮。
- 只发布 `build/wasm/www` 的运行文件，包括 `index.html`、`qtloader.js`、`pig4.js`、`pig4.worker.js`、`pig4.wasm` 和 `pig4.data`。服务器需要正确的 `application/wasm` MIME 类型。
- [多线程](https://emscripten.org/docs/porting/pthreads.html)依赖共享内存。使用 HTTPS 或本机回环地址，响应头配置为 `Cross-Origin-Opener-Policy: same-origin` 和 `Cross-Origin-Embedder-Policy: require-corp`。本地脚本已配置这两项。手机通过 USB 调试可执行 `adb reverse tcp:18736 tcp:18736`，再在手机浏览器打开同一个回环地址。
- 预启动 8 个 Worker，渲染线程上限为 6，场景和贴图加载各用一个。WASM 初始内存 256 MiB，可增长到 2 GiB。这些数值不包含浏览器资源缓存、页面和其他 JS 内存。
- 资源清单与 Android 共用。首次启动需加载完整的 `pig4.data` 并在内存文件系统挂载 `/assets`。中文字体取自 [Noto Sans SC](https://github.com/google/fonts/tree/main/ofl/notosanssc)，使用常规字重的子集，包含 GB2312 和项目文本中的汉字。[OFL 授权](fonts/OFL.txt) 随包提供。
- `/saves` 通过 [IDBFS](https://emscripten.org/docs/api_reference/Filesystem-API.html#filesystem-api-idbfs) 保存到 IndexedDB。启动先读取，再允许写回。写入异步完成，存档后立即关闭页面可能丢失最后一次修改。存档按浏览器及站点来源隔离，切换域名或端口会看到不同的存档。避免同时打开多个游戏页写入同一份存档。
