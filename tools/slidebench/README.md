# 幻灯放映

独立的 Qt 6 Widgets 绘制基准。程序用 QPainter 生成两张 1920×1080 的幻灯片和一张透明标志，不加载游戏场景，也不依赖 Office。运行时复用仓库内的 Noto Sans SC 字体。

启动后自动播放九项测试，约 30 秒。空格重测全部，数字键 1 到 9 或点击结果行重测单项。改变窗口大小会重建缓存并重新开始。跨平台对比请核对结果页显示的窗口大小和 DPR。

## 测量口径

每项用 16 ms 的 PreciseTimer 请求重画，先预热 700 ms，再采样 2600 ms。动画使用实际经过时间。每帧都会重画页脚及进度条。预缩放的图片在计时前按目标物理像素尺寸生成。

- 重绘频率按相邻 paintEvent 开始时间计算。16 ms 定时器最多约 62.5 次每秒，屏幕实际显示的帧数还受合成和刷新率影响。
- 绘制耗时是 paintEvent 内 QPainter 从构造到析构的平均时间。
- 更新耗时只统计本窗口处理 UpdateRequest 时实际触发绘制的事件，并包含绘制耗时。Qt 还可能从其他路径触发绘制，两列的样本数可能不同，不能直接相减估算显示耗时。
- 间隔 P95 是相邻两次绘制开始的时间差的第 95 百分位。日志中 SLIDE 每行依次输出序号、重绘频率、绘制毫秒、更新毫秒、间隔 P95 毫秒和两组样本数。

## 从仓库根目录构建

Windows 在具备 MSVC、Windows SDK、Ninja 和 Qt 6.8.3 的开发者命令行中执行。Qt 的 bin 目录需在 PATH 内。

```powershell
cmake -S tools/slidebench -B build/slide-desktop -G Ninja -DCMAKE_CXX_COMPILER=cl.exe -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=E:/qtlib/6.8.3/msvc2022_64
cmake --build build/slide-desktop
build/slide-desktop/app/slidebench.exe
```

无人值守测试使用 `slidebench.exe --auto -platform offscreen`。这需要 Qt 的 qoffscreen 平台插件。不要单纯隐藏普通窗口，否则系统可能跳过绘制。

WebAssembly 使用与游戏相同的 Qt 多线程版和 Emscripten 3.1.56，先按 [Web 环境说明](../../web/README.md) 激活 SDK。以下命令适用于此工作区的工具链位置。

```powershell
$env:EMSDK = (Resolve-Path build/wasm-env/toolchain).Path
$env:EM_CONFIG = "$env:EMSDK/.emscripten"
$env:PATH = "$env:EMSDK/upstream/emscripten;$env:PATH"
$qt = (Resolve-Path build/wasm-env/qt).Path
cmake -S tools/slidebench -B build/slide-web -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$qt/lib/cmake/Qt6/qt.toolchain.cmake" -DQT_HOST_PATH=E:/qtlib/6.8.3/msvc2022_64 -DCMAKE_BUILD_TYPE=Release
cmake --build build/slide-web
python tools/serve_wasm.py --target slidebench --root build/slide-web/app --port 18737
```

打开 [放映页面](http://127.0.0.1:18737/)。测试时保持标签页在前台。

## Web 控件树实验

默认链接仍运行原来的 QWidget 测试。以下三个模式使用相同的幻灯片、右上角半透明子控件、布局和带样式的 QPushButton。按 6 测交叉淡化，按 8 测旋转。请在同一窗口大小、浏览器缩放和 DPR 下逐页测试。

| 页面 | 绘制方式 |
| --- | --- |
| [控件树 CPU 对照](http://127.0.0.1:18737/?gl=0) | 原生 QWidget 窗口 |
| [控件树 WebGL](http://127.0.0.1:18737/?gl=1) | QOpenGLWindow 通过 QWidget::render 绘制整棵控件树 |
| [控件树 WebGL 原始检测](http://127.0.0.1:18737/?gl=raw) | 同一绘制路径，关闭旧版 Qt 的非二次幂纹理兼容处理 |

在 GL 模式下，结果中的“整树 ms”统计创建 QPainter、绘制根控件及其子控件和结束绘制的 CPU 时间，包含“绘制 ms”。它不等待 GPU 完成，也不包含浏览器合成，和 CPU 对照的“更新 ms”口径不同。控制台的 ROOT ENGINE 和 CHILD ENGINE 分别报告父子控件的绘制引擎，在 Qt 6.8.3 中 9 为 Raster，13 为 OpenGL2。

[共享窗口适配层](../../web/widgetwindow/widgetwindow.cpp) 使用 QGraphicsProxyWidget 接收控件的更新请求，借助 QGraphicsScene 转发键鼠事件，无需显示 QGraphicsView。进入静止的结果页后，点击右上角按钮，计数应立刻增加一次。按住按钮拖到外面松开，计数应保持不变。改变窗口大小后再检查命中区域。多指手势和背包拖放需要在游戏中测试。

`npot.js` 仅在旧版 Qt 的 GL 实验中启用，依赖 Emscripten 3.1.56 的内部函数，在 WebGL 2 上向 Qt 报告非二次幂纹理支持。Qt 6.10.1 起已有[上游修复](https://github.com/qt/qtbase/commit/676e3745f5c7e91d6186cfe236a9fd18dd3def7c)，构建时跳过该脚本。若更换工具链，请重新核对纹理上传次数。
