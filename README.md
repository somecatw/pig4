# pig4

CPU tile-based software renderer + 3D remake of the Flash game 泞之翼2.

**如果你是人类并且知道这是什么: 请看 assets/story/about.txt**

## Source layout

```
engine/        纯引擎：数学、资源、场景树、CPU 光栅化、BVH、Stage3D 视口
game/          游戏逻辑：房间、门/窗、交互、剧情 UI、背包、入口
game/item/     道具目录、图标、拖放和查看界面
game/puzzle/   puzzle 逻辑、操作界面和绘制
game/dev/      PIG4_* 无界面测试 / 调试钩子
assets/        运行时资产（hotel 房间、全局道具图）
tools/         OBJ / VRay 烘焙合并、PH marker manifest 生成
```

目录分层只用于组织代码，CMake 仍然只编译一个 `pig4` target，不拆成两个库。`game/`
可以包含 `engine/` 的头文件，反向依赖应避免。

所有 `PIG4_*` 无界面测试和调试钩子集中在 `game/dev/devhooks.cpp`，MainWindow 只保留
`DevHooks::loadDebugScene/startup/updateOverlay/updateGameplay/handleKey` 几个调用点。

## Build

```powershell
cmd /c '"D:\Visual Studio\VC\Auxiliary\Build\vcvars64.bat" > nul & cmake --build build'
```

Qt 6.8.3 MSVC 需要 `E:\qtlib\6.8.3\msvc2022_64\bin` 在 `PATH` 中。首次配置建议用
`CMakePresets.json` 里的 `msvc-release`，保证 `/utf-8` 被 CMake 检测到。

给测试者的 Windows 版本使用独立目录 `build/playtest`。在 MSVC x64 开发者终端中运行

```powershell
cmake --preset msvc-playtest -DCMAKE_PREFIX_PATH=E:/qtlib/6.8.3/msvc2022_64
cmake --build --preset msvc-playtest --parallel
```

这个预设启用 `PIG4_DISABLE_CHEATS`，编译时移除 Z 穿墙和 X 解锁快捷键，并用
`PIG4_WINDOWS_CONSOLE=OFF` 隐藏控制台。常用的 `msvc-release` 保留这两个快捷键和控制台。

MSVC 的 `/showIncludes` 前缀会按当前控制台代码页输出 GBK 或 UTF-8，Qt Creator
和终端可能不同，Ninja 只记一种前缀就会静默丢掉头文件依赖。CMake 会通过
`tools/msvc_deps_wrapper.py` 统一成 ASCII 前缀，所以配置时需要能找到
`python`/`python3`。

### WebAssembly

使用 Qt 6.8.3 的 wasm_multithread 工具链、同版本的 Qt Image Formats、匹配的
Emscripten 和 Python 3.9 以上版本。在仓库根目录运行

```powershell
python -m pip install Pillow
./tools/build_wasm.ps1 -Package
python tools/serve_wasm.py
```

开发时可省略 `-Package`。网页在 `build/wasm/www`，ZIP 在
`build/wasm/pig4-web.zip`。部署时解压到站点根目录，启用 HTTPS、COOP
`same-origin` 和 COEP `require-corp`。为 `.data`、`.wasm` 和 JS 启用
Brotli 或 gzip 才能减少网络传输量。本地测试服务器默认返回未压缩文件。

Web 构建根据 MTL 的 `map_Kd` 筛选酒店材质，按内容缓存 WebP Q95，
成对保留 `_lit`，并在转码变大时沿用 PNG。原始素材和原生构建不受影响。
新增直接按文件名读取的酒店 PNG 时，在 `tools/stage_web_assets.py` 中保留该路径。
没有 Qt WebP 插件或 Pillow 时，可用 CMake 选项 `-DPIG4_WEBP=OFF` 保留 PNG 材质。

## Controls

触屏模式下，左下角摇杆移动，从屏幕右侧三分之二区域起手滑动转向。
单击背包道具选中，双击查看详情，按住拖动可使用道具。

`WASD` 移动，鼠标拖动转视角，`Space` 跳跃，`F` 交互；`Q/E` 切换物品，
点击页码切换背包页，`R` 查看当前选中道具，`M` 打开楼层平面图。钥匙锁必须先把对应钥匙切为当前
选中物品，准星提示才会变成 `[F] 用 <key> 开锁`；F 只开锁，再按一次 F 才开门。
选中放大镜，将准星移到空处，按 `F` 搜索当前房间。搜索耗时一秒，需要先找到相应线索。
按 `F3` 打开 Minecraft 风格调试叠层，显示相机世界坐标、朝向、准星命中的
交互目标/场景网格和命中点坐标，以及当前房间 cell、room render set、渲染
房间数量，以及 front clip / 投影 / 分箱 / tile 光栅化各阶段耗时和线程数。

无界面测试时可用 `PIG4_DEBUG_OVERLAY=1` 在启动时直接展开叠层。

默认在视锥测试后用大型静态网格做遮挡剔除。F3 的 `Occlusion` 行显示深度表构建和查询耗时、
遮挡物数量、跳过的网格数 / 测试网格数，以及省去的三角形数（近裁剪前）。
启动时设置 `PIG4_OCCLUSION=0` 可以关闭此步骤做对照。

对话条和准星提示支持 Qt 的 rich text 子集（`QLabel` / `QTextDocument`），
可以直接写颜色标签，例如：

```html
锁住了，需要 <span style="color:#38c838">“8号钥匙”</span>
```

调试 `PIG4_DIALOGUE_TEST=rich` 会显示一条带绿色锁名的测试对话；
`PIG4_RICH_PROMPT_TEST=1` 会显示带同样标签的准星提示。

调试 alpha-test 面片的 UV 时，可设置 `PIG4_DUMP_UV=<输出前缀>` 和
`PIG4_DUMP_UV_FRAMES=<帧号>`（默认 12）。会输出：

- `<前缀>_stage1_uv.png`：按三角形完整重算的 UV 图（R=u，G=v）；
- `<前缀>_stage1_alpha.png` / `_stage1_tex.png`：同一 UV 下的 alpha 采样和贴图。

例如：
`PIG4_DUMP_UV=build/uv PIG4_DUMP_UV_FRAMES=20`。

## Minimap

`M` 打开当前楼层平面图。地图由 `game/map/mapdocument.*` 从房间 OBJ 提取：

- 房间壳体 object 按“XZ 包围盒≈整间房、Y 覆盖整层高度”识别；
- 壳体里的垂直墙面投影成黑色墙线，内墙和门洞自然保留；同一楼层内
  近重合、平行的内外墙面会合并成单条中心线，避免墙线时粗时细；
- 绿色区域暂用 `cell/span` 矩形，后续可以换地板 polygon；
- 门来自 `PH_DOOR_*` / `Door`；楼梯按房间 object 名里的 `stair`/`楼梯`
  识别，不用门的标注；楼梯符号按 XZ 投影长边旋转，箭头指向较高的一端；
  电梯门不特殊标注，按未锁定门显示；
- 门状态直接引用运行时 `Door`，地图重绘会反映锁定/打开；未锁定门是白框黑块，
  钥匙锁是黑框 + 对应钥匙颜色（数字钥匙中间显示数字），其他锁定门是黑框
  `0xffcc00` 黄底 + 右上到左下黑对角线；窗户也按门显示。
- 鼠标悬浮房间时显示房间名；悬浮门时显示锁状态：未锁为绿色，钥匙锁和其他
  锁定门为 `0x8B008B`，钥匙名来自 `building.json` 的 lock label。
- 地图整体顺时针旋转 90°，缩放和平移都固定按建筑的整个 3×3 平面范围
  计算；所有楼层的 3×3 区域大小一致并居中。
- 只绘制已访问过的房间及其墙线、门和楼梯；访问状态由
  `game/map/mapstate.*` 维护，随存档保存/恢复。
- 如果房间本身只有向下的楼梯（无向上楼梯），按 `building.json` 的
  `verticalLinks` 检查下方房间并把通向本层的楼梯也绘制出来。
- 右侧道具栏顶部嵌入常驻小地图（`game/map/minimapwidget.*`），与全屏地图
  共用 `game/map/maprender.*` 绘制逻辑：玩家居中、固定朝向（不旋转）、
  固定比例，按需刷新。

当前暂不做旗帜、房间预览、任务文本和缩放。调试：`PIG4_OPEN_MAP=1` 启动时
直接打开地图；`PIG4_VISIT_ALL=1` 把所有房间标记为已访问，便于截完整地图。

## Title / Top Bar / Save & Load

- **主页面 (`game/titleview.*`)**：启动默认进入主页面（`assets/cg/主界面.jpg`
  + 旋转黑色底衬 + `assets/cg/logo.png`），提供“新的游戏 / 读取进度 / 成就一览 /
  后日谈”入口；设置了 `PIG4_STORY`、`PIG4_OPEN_MAP`、`PIG4_LOAD`、
  `PIG4_SKIP_TITLE` 等调试环境变量时自动跳过主页面。
- **顶部栏与外层比例容器**：左侧为 60px 独立黑色顶栏（房间名 + 居中自绘的
  相册 / 拍照 / 笔记 / 选项四图标）+ 3D 视口（严格 3:2），右侧为小地图与道具栏；
  窗口比例不匹配时黑边统一留在最外圈。
- **选项界面 (`game/optionsui.*`)**：点击顶栏第四个图标或按 `Esc` 打开“选项”
  （存档/读档入口、鼠标灵敏度、帧率上限 60/120/不限、音效/音乐/提示框开关、
  退出游戏）；存档与读档统一走时间线，3D 设置存在 `saves/settings.json`。
- 状态序列化由 `game/savecontroller.*` 采集/恢复，`game/savegame.*` 负责
  版本化 JSON 和原子写入；绿色存档目录见 `docs/save-timeline.md`。

已保存：

- 玩家房间、位置、朝向、背包顺序和当前选中物品；
- 门的物理状态和剧情交互状态；
- 世界拾取物、一次性剧情交互、楼梯挡板；
- 每个 puzzle 自己的状态（盘面、槽位、数字轮、电视种子、动态密码等）；
- 剧情触发记录、开场标记和已完成剧情 key。

`Puzzle` 的持久化接口是 `saveState()` / `restoreState()`；读档后调用
`refreshWorldState()` 重建 3D 外观和电视定时器，不依赖已经关闭的 view。
剧情/拼图/道具界面打开期间和翻窗过场期间禁止存读档。

调试：

```text
PIG4_SAVE=build/test_save.json   # 启动时保存当前状态
PIG4_LOAD=build/test_save.json   # 启动时读档
```

## Story

片尾署名在 [assets/story/cast.txt](assets/story/cast.txt)，每次播放时重新读取。
普通行显示为大字。说明行开头留空格或 Tab，就会用浅灰小字居中显示。
长句自动换行，空行保留间距。例如

```text
Somecat
  古法编程
```

启动时设置 `PIG4_OPEN_CAST=1` 可直接预览，按 Esc 回到标题页。

剧情期间移动、交互和背包拖放被冻结，3D 场景继续渲染。
`setCamera` 临时切镜，剧情结束恢复玩家视角。`teleport` 则实际移动玩家。

复杂剧情按原作的 plot 拆分，每个 C++ 文件管理多个 module。参见
[`MeetShadowPlot`](game/story/plots/meetshadow.cpp) 和 [剧情接口](game/story/storyplot.h)。

1. 在 `StoryDirector` 注册 plot。用 `events()` 声明订阅，`onEvent()` 响应事件，
   `checkRoom()` 检查房间及道具条件。进房、背包变化、剧情结束都可能触发复查。
   需要区分从哪一侧过门时用 `onPassage(from, to, world)`。步行跨房间或翻窗抵达后，
   它在 `checkRoom()` 前执行。飞行调试、读档、剧情传送和临时切镜不触发。
   参见 [胥洋回访](game/story/plots/xuyang.cpp) 和 [赶回 301](game/story/plots/meetshadow.cpp)。
2. 返回模块名与一次性标记 `trigger.*`，可重复的剧情留空标记。迁移时沿用旧存档的标记。
3. `compose()` 用 `StorySequence` 编排台词、立绘、切镜与操作。需要临场判断时，
   用 `action()` 放入回调，按值捕获所需参数，播放到该步骤才修改世界。
4. C++ 和 JSON 共用 `StoryView`。手动播放时先找 C++ 模块，未迁移的模块仍从 JSON 读取。

- 有说话人时逐字打出（打字机效果），旁白整行直接显示；打字过程中按推进键先
  补全当前整行，再按一次进入下一行。
- 点击画面、`Space`、`F` 或回车推进；最后一行的下一次推进结束剧情。
- 右下角绿色箭头和 `Esc` 切换 **8 倍速自动播放**。打字机、立绘和 CG 时间轴
  同步提速，普通 CG 淡入淡出保持原速。再次点按钮、按 `Esc` 或点击画面可取消快进。
- 8 倍速和同步跳过都会执行沿途的剧情操作，遇到 `select` 停下来等玩家选择。
- 剧情层自底向上为 **CG / 黑白屏层 → 立绘层 → 对话框与快进按钮**；立绘按
  AVG 比例（1.25×）显示，两人及以上同屏时在对话框顶上显示白色说话人指示三角
  并轻微压暗非说话人。
- `plots.json` 里的原始 `raw` 步骤只是 export 迁移参考，运行时不会执行。
  手写脚本放在 `assets/story/custom/<plotId>.json`（一个 plot 一个文件），
  按 `<plotId>` / `<module>` 覆盖同名内容，并可以包含我们自己的命令步骤。
- 命令表在 `StoryDirector::handleCommand()`，目前支持：
  - `teleport x y z [lookX lookY lookZ [roomId]]` 传送玩家。省略目标时保留原朝向。
    `teleport` 和 `setCamera` 默认使用世界坐标，第七项指定房间时使用该房间的 OBJ 坐标。
  - `setCamera x y z lookX lookY lookZ [roomId]` / `resetCamera` 临时切到指定剧情机位，
    不改变玩家实际站位，剧情结束时自动恢复（若期间执行了 `teleport` 则不恢复）。
  - `showPortraits [...]` / `clearPortraits`：从 `assets/chara/` 显示或淡出
    单人/多人立绘。对象格式支持 `brightness`，范围 0–1，默认 1，透明度保持不变。
  - `showCg name [transition] [frame]`（别名 `pic`）/ `clearCg [transition]`：显示
    `assets/cg/<name>.png/.jpg` 或内置 `黑屏`/`白屏`；`transition` 支持
    `迅速`/`立即` 或默认淡入。`showCg` 的过渡参数设为 `白屏` 时，
    CG 上的白色遮罩每 50 毫秒淡去 5%，共 20 步。`黑底` 用同样的节奏揭开黑幕，
    `覆盖` 把黑屏或白屏盖在上一个镜头上。可选的 `frame` 对象按原作 600×400
    舞台裁切，`scale` 先缩放位图，`x`、`y` 再按舞台像素平移，`brightness` 取 0–1。
  - `shake amplitude interval` 仅震动 3D 画面。振幅为画面高度的比例，每隔指定毫秒
    依次下移、复位、上移、复位，结束后自动继续。
  - `cgSequence name first last [wait]` 播放 `assets/cg/<name>.json` 的指定片段。
    帧号从 1 开始，包含首尾帧，末帧须大于首帧。播放结束后默认自动执行下一步，
    加 `"wait"` 会在末帧等待输入。开场和普通剧情模块都可以在 `steps` 中写
    `{"type":"command","name":"cgSequence","args":["opening/film",109,184]}`。
    末帧画面沿用到下一条 CG 指令或剧情结束，空画面帧会露出下层背景。
  - `setBackground name` / `clearBackground`：常驻场景背景（同名 `assets/cg`
    图片），铺满视口并位于 CG/立绘层之下；`showCg`、`clearCg` 和立绘都叠在
    它上面，剧情结束或重新开始剧本时自动清掉。
  - `giveItem itemId`：把 `items.json` 里定义的道具发进背包，名字和图标
    也从道具定义解析。
  - `setDoorState roomId doorId state`：设置门的剧情交互状态。0/1 对应
    锁定/未锁定；2 及以上读取 `building.json` 的 `doorStates` 表，
    显示该状态配置的准星提示和交互文本。
  - `lockDoor roomId doorId` / `unlockDoor roomId doorId`：在剧情中锁定/解锁门。
    门处于自定义状态（>=2）时普通连接和这类动作不会覆盖状态，需要用
    `setDoorState` 显式切回。
- 剧情生命周期会发布 `story.<plot:module>.started` / `.finished` 事件，
  需要时仍可写进 `building.json` 的 `connections`。
- 拾取通用 item 会发布 `pickup.<itemId>`；`storyTriggers` 把事件映射到
  `<plotId>[:<moduleName>]`，`once` 默认为 true。带 `room` 的 trigger 在进房、
  拾取/移除道具和剧情结束时检查，可用 `when` 配置触发条件。
- 开场白运行时读取 `assets/story/movie_text.json` 的 `KaiChangBai`；
  `opening.json` 只是兼容回退。`plots.json` / `movie_text.json` 由
  `python -I tools/extract_flash_story.py` 从 `flash_export/` 生成。
  修改 `movie_text.json` 后重启游戏即可生效，不需要重新编译。

手写命令示例（`assets/story/custom/<plotId>.json`）：

```json
{
  "type": "command",
  "name": "teleport",
  "args": [5234.13, -2832.15, 616.89, 5236.91, -2832.15, 1266.88]
},
{
  "type": "command",
  "name": "giveItem",
  "args": ["note_2044"]
},
{
  "type": "command",
  "name": "lockDoor",
  "args": ["room_5wcorridor", "5W_billard"]
},
{
  "type": "command",
  "name": "setDoorState",
  "args": ["room_5wcorridor", "5W_billard", 2]
}
```

门状态表：

```json
"doorStates": [
  {
    "room": "room_5wcorridor",
    "marker": "5W_billard",
    "state": 2,
    "prompt": "[F] 开门",
    "notice": "危险！不要把门打开……",
    "action": "none"
  }
]
```

`action` 支持 `none` / `unlock` / `lock` / `open` / `close` / `toggle`；
`none` 状态下按 F 只显示 `notice`，不改变门。

剧情事件配置示例：

```json
"storyTriggers": [
  { "event": "hexagram.board.opened", "story": "Change:board", "once": true }
]
```

当前主线触发：

- 新游戏在 301 出生，自动播放 `opening` + `_7_Ruby:module_1`；
  手写脚本在“这是……”之后用 `giveItem note_2044` 发放写着“2044年4月4日”
  的神秘纸条。这是独立道具，和大堂里的纸团线索不是同一个 item。
- 首次进入大堂播放 `_7_Ruby:module_2`（哭声）。
- 大堂大门按 F 首次播放 `_7_Ruby:module_6`，之后回退到普通 notice。
- 首次拿起娱乐室的三号钥匙触发 `_5_MeetShadow:module_1`；手写脚本用
  `teleport` 把玩家送到五楼西走廊门外，再用 `lockDoor` 锁门并把门切到
  状态 2。之后交互娱乐室门只会提示“危险！不要把门打开……”。
- 取得过粉色、橙色碎片，粉色碎片已从三西取下，背包里有临时门禁卡时，
  五楼西走廊触发 `_5_MeetShadow:module_2`。玩家逃进生命之歌，娱乐室门
  恢复正常，`5W_lifesong` 锁定并切到状态 2。
- 404 挂架上没有霰弹枪时，进入泳池触发 `_5_MeetShadow:module_3`。
  黑影逃进厨房，从厨房侧反锁 `kitchen_pool`，玩家获得大号干电池
  `big_battery`。存档标记 `trigger.pool_shadow` 防止重复发放。
- 取得过 6 号钥匙后进档案室触发 `_13_XuYang:module_1`，前往研究室并获得
  `revolver` 和 `walkie_talkie`。初遇标记为 `trigger.xuyang_meeting`。
  尚未获得能量源时，再从档案室走进研究室会播放 `_13_XuYang:module_2`。

开发测试：

- `T` 键播放开场白；
- `PIG4_STORY=opening` 启动时播放开场白，
  `PIG4_STORY=_0_Dian:module_1` 播放指定 plot/module；
- `PIG4_STORY_ADVANCE=3` 在第一帧推进 3 行，方便截图；
- `PIG4_STORY_FAST_FORWARD=1`（兼容旧名 `PIG4_STORY_SKIP=1`）
  在第一帧对剩余剧情执行快进，验证命令执行与恢复控制；
- `PIG4_SOLVE=pickup.key_3` 可用于测试剧情 trigger；
- `PIG4_SHOW_STORIES=1` 让截图/调试模式也自动触发主线剧情；
- `PIG4_SKIP_INTRO=1` 跳过 301 开场，`PIG4_SKIP_STORY=1` 跳过房间自动剧情。

## Overlay framework

全屏界面只有一层外壳 `StageOverlay`：它负责背景压暗、拦截鼠标、管理焦点和
`setContent(QWidget*)`。内容 widget 继承很小的 `OverlayContent`，只需要：

- `handleContentKey()`：处理自己的按键；
- `closeRequested()` / `finishedRequested()`：请求关闭或结束；
- `backdropOpacity()`：告诉外壳要不要压暗场景。

`PuzzleView`、`ItemDetailView`、`StoryView` 都是内容 widget，不再是“半个外壳”。
`MainWindow::showOverlay()` / `hideOverlay()` 统一冻结/恢复玩家、准星和侧栏。

`StageOverlay` 直接挂在 `Stage3D` 下、几何等于整个 3D 视图（不放进带 16/10 边距
的 HUD 布局），所以背景压暗和 CG 都能铺满画面；小地图、对话条、调试叠层这些
真正的 HUD 元素仍保留边距。

道具查看的中间区域由 `Item::createView()` 提供：纯 icon 道具用默认的放大图标视图，
月亮积木、纸团、门禁卡、日记本各自返回自己的内容 widget，状态机都放在内容里。

## Puzzles

### 机关与门的约定

1. **解锁文案固定，破解过程静默**：所有跟门绑定的机关解开时只显示
   `门锁解除。`；`solvedText` 写这个字符串，或留空使用默认值，不要写
   自定义文案。破解过程中不要显示任何文字提示（`errorText`、view 内的
   feedback、错误/进度提示都算），只用画面反馈。
2. **只解锁，不自动开门**：`connections` 里只写 `unlock`，不要写 `open`。
   门锁解除后由玩家自己按 F 开门。

Puzzle 是挂在 SPR 上的可交互实体。`building.json` 的 `puzzles` 按
`room + marker` 找到目标：

```json
"puzzles": [
  {
    "room": "room_303",
    "marker": "puzzle_303",
    "kind": "keypad",
    "interactive": true,
    "title": "机关",
    "prompt": "启动机关",
    "solution": "9132",
    "event": "puzzle_303.solved",
    "solvedText": "密码正确，门锁解除"
  }
]
```

- `interactive: false` 是线索类 puzzle：准星靠近时会高亮，但不响应 F。
- 解开后默认不再参与准星/交互（`Puzzle::blocksFurtherInteraction()`）；需要
  解完后回来取道具的机关覆写 `allowsPostSolveInteraction()` 才能重新打开界面。
- 每种 puzzle 继承 `Puzzle` 基类并实现自己的 `createView()`；目前实现了
  `KeypadPuzzle`（3×3 数字键盘，`KeypadPuzzleView`）、
  `PoolKeypadPuzzle`（游泳池九宫格，滑开柜门取门禁卡；view、puzzle 逻辑
  和绘制都在 `psw_pool/` 内）、
  `LifesongPuzzle`（生命之歌双碎片槽 + 四位数字轮；同样全部在
  `lifesong/` 内）、
  `LabPuzzle`（六楼北走廊八数码 + 刷卡器；在 `lab/` 内）、
  `PasswordKeypadPuzzle`（可配置字母密码器）、
  `MoonPuzzle`（四楼西走廊月形凹槽 + 六位数码管；在 `4wmoon/` 内）和 `CluePuzzle`。
- `letter_keypad` / `password_keypad` 是可复用字母密码器：木纹面板和按键都由
  `puzzleart.cpp` 程序绘制，2D 界面和 3D sprite 共用同一张图。
- 2D 操作界面是外观的唯一来源：`PuzzleView::appearanceWidget()` 指向真正的
  puzzle 画面，`syncAppearance()` 把它渲染成一张图并通过
  `Puzzle::setWorldTexture()` 同步为 3D sprite 的贴图。2D 状态变化时只需再调用
  `syncAppearance()`，不需要维护第二套 3D 素材。
- `solution` 当前是 `9132`，来自月亮积木背面；事件由 `event` 发布。
  puzzle 只负责解锁，开门仍然是玩家的显式动作（按 F），不会在解谜时自动开门。
- 操作界面打开时玩家移动/视角冻结，鼠标可以自由点击；Esc 或下方三角关闭。
- `elevator_panel` 是电梯选层面板：面板本身就是传送锚点。选中楼层后按
  玩家相对当前面板的局部变换映射到目标楼层的同 id 面板，不做 3D 移动。
- id/name 含 `elevator` 的门使用灰色长方体占位，单扇门沿 marker `basisX`
  平移一个门宽（当前 3F 走廊是向西滑开），不依赖 door_9 样式资源。

### 字母密码器

`keys` 按行优先配置键面，`columns` 控制每行按键数，`solution` 的字符数就是
密码位数。`clearKey` / `backspaceKey` / `submitKey` 分别绑定清空、删一位、
提交动作（标签必须出现在 `keys` 中）；不配置 `submitKey` 时输满自动校验。
显示屏只画输入位数对应数量的绿色记号，不直接显示字母。

```json
{
  "room": "room_5wcorridor",
  "marker": "5W_puzzle1",
  "kind": "letter_keypad",
  "require": "event.paper.unfolded",
  "interactive": true,
  "solution": "retaw",
  "keys": ["a", "b", "c", "d", "e", "f", "r", "s", "t", "w", "z", "C"],
  "columns": 3,
  "clearKey": "C",
  "event": "5W_puzzle1.solved"
}
```

展开纸团后才能用 `RETAW` 解开五西的密码器，也才能将纸团浸入池水。
绿色 `C` 是清空键；普通小写 `c` 和清除键 `C` 按大小写区分。解开会解锁
旁边的台球室门 `5W_billard`，但不会自动开门，仍需玩家按 F。

`kind: "chess"` 是一楼东走廊的井字棋机关，玩家先手执 O，机关执 X。
机关优先走自己的胜着，其次堵玩家，否则随机选择非中心空格；玩家连成
三子后机关解除。

`kind: "tv"` 是 301 的电视：选中 5F lifesong 房间里的遥控器按 F 打开。
它不打开全屏界面，雪花屏和字符直接显示在 3D 电视 sprite 上；屏幕按
手机九宫格编号 1~9，把 "2 0 4 4 年 4 月 4 日" 依次显示在
5 9 1 2 7 4 6 3 8 号格，每 0.5 秒一个字符，轮间保留 1.3 秒纯雪花。
第 6、13、20…轮的后五格采用本局固定的随机排列，隐藏码和播放进度随存档保存。

`kind: "pool_keypad"` 是游泳池的九宫格密码器（`puzzle_pool`）。开电视后可用普通码
`591274638` 或隐藏码开柜。隐藏解额外显示放大镜线索，并记录 `event.pool.hidden`。
密码正确后面板向左滑开，露出临时门禁卡。点击面板中心只会
发出一个通用 `click` 事件，由 `PoolKeypadPuzzle` 判断已解锁后再发道具。
奖励道具写在 puzzle 代码里，不放进 manifest；后续四碎片顺序机关也由
puzzle 自己维护规则。中途关闭界面不会丢失已解锁状态，再次打开会直接
显示滑开后的柜子。

```json
{
  "room": "room_pool",
  "marker": "puzzle_pool",
  "kind": "pool_keypad",
  "solution": "591274638",
  "solvedText": "密码正确。",
  "errorText": "密码错误。"
}
```

`kind: "lifesong"` 是五楼生命之歌机关（`puzzle_lifesong`）：上方矩形凹槽分成
两个三角槽，粉色碎片在上、橙色碎片在下；下方四位数字每点一次 `+1`，密码是
`2041`。需要取得过临时门禁卡，刷掉后仍然有效。解开后可以取回碎片，不能再放入。全部正确后发布
`puzzle_lifesong.solved`，解锁 `room_lifesong/lifesong_manager`。所有规则都在
`game/puzzle/views/lifesong/` 内，manifest 只写 kind 和 solution。

```json
{
  "room": "room_lifesong",
  "marker": "puzzle_lifesong",
  "kind": "lifesong",
  "solution": "2041",
  "event": "puzzle_lifesong.solved",
  "solvedText": "门锁解除。"
}
```

`kind: "lab"` 是六楼北走廊的八数码华容道（`puzzle_6N_lab`）：滑块还原成
白色正方形回路后，面板向上滑开露出刷卡器。可以选中临时门禁卡再点击刷卡器，或把卡片
拖上去，两种操作都发同一个 `swipe` 事件，消耗卡片并解锁
`room_6ncorridor/6N_lab`。初始/目标盘面、复位、刷卡逻辑都在
`game/puzzle/views/lab/` 内。

```json
{
  "room": "room_6ncorridor",
  "marker": "puzzle_6N_lab",
  "kind": "lab",
  "event": "puzzle_6N_lab.solved",
  "solvedText": "门锁解除。"
}
```

### 月形凹槽（4F 西走廊）

`kind: "4wmoon"` 是四楼西走廊的月形凹槽，三块板依次向下滑开：

- 先把 303 拾到的「月亮积木」拖进凹槽（插入即消耗，和原作 `_30_Moon` 一致），
  盖板下滑露出六位数字板；
- 六位密码是「`0` + 二楼西走廊 RLUD 的四位密码 + `0`」：RLUD 解出 `2727`
  就在这里输 `027270`。每一位点一下 +1，9 之后回到 0，七段数码管显示当前值；
- 输入正确后数字板也下滑，暗格里显示五位密码和 5 号钥匙（开 `4w_405` 的门）。
  那五位在原版是控制室电脑的密码，这里由本机关先占位生成（`codeId: "pc_code"`），
  以后实现电脑密码机关时用 `bindDynamicCodes()` 读同一个键，不要各自生成。

```json
{
  "room": "room_4wcorridor",
  "marker": "puzzle_4wmoon",
  "kind": "4wmoon",
  "event": "puzzle_4wmoon.solved",
  "spriteSize": [20.5, 14.0],
  "spriteOffset": [0.0, 2.0, 0.0]
}
```

`marker` 只有 5×5，实际外观靠 `spriteSize` 覆盖（宽高比按 606×414 的画布给）。
破解过程不显示任何文字，只用板子滑动作为反馈。

调试：`PIG4_OPEN_PUZZLE=puzzle_4wmoon`、`PIG4_GIVE=moon_block`、
`PIG4_PUZZLE_DROP_AT=moon_block,476,178`（凹槽中心，面板坐标）、
`PIG4_PUZZLE_CLICK=303,131`（点暗格里的钥匙）。

### View events

`PuzzleView` 与 puzzle 之间走通用事件，view 不需要 include `puzzle.h`：

```cpp
struct PuzzleViewEvent
{
    QString type;
    QVariantMap payload;
};
```

- 出站：`viewEvent(PuzzleViewEvent)`，只描述用户做了什么；
- 入站：`applyEvent(PuzzleViewEvent)`，由 puzzle 推送显示状态或反馈；
- `appearanceChanged(QImage)`、`closeRequested()` 仍是基类的通用信号。

`PasswordKeypadView` 的当前事件表：

```text
out:
  key      { label: QString }
  closeRequested

in:
  setInput { text: QString }
  feedback { text: QString, durationMs: int }
```

`KeypadPuzzleView` 的当前事件表：

```text
out:
  digit    { value: int }

in:
  feedback { text: QString, durationMs: int }
```

`ShardPinkPuzzleView` 的当前事件表：

```text
out:
  take     { }
  drop     { itemId: QString }

in:
  setState { filled: bool, itemId: QString }
  feedback { text: QString, durationMs: int }
```

`PoolKeypadView` 的当前事件表：

```text
out:
  digit    { value: int }
  click    { }

in:
  setState { unlocked: bool, cardTaken: bool, animate: bool }
  feedback { text: QString, durationMs: int }
```

`LifesongView` 的当前事件表：

```text
out:
  place     { slot: int, itemId: QString }
  take      { slot: int }
  increment { index: int }

in:
  setState { topShard: QString, bottomShard: QString, digits: [int x4] }
  feedback { text: QString, durationMs: int }
```

`LabView` 的当前事件表：

```text
out:
  slide { index: int }
  reset { }
  swipe { itemId: QString }

in:
  setState { board: [int x9], readerOpen: bool }
  feedback { text: QString, durationMs: int }
```

`ElevatorPanelView` 的当前事件表：

```text
out:
  floor    { floorId: QString }
  openDoor { }

in:
  setPanel { floors: QStringList, currentFloor: QString }
  feedback { text: QString, durationMs: int }
```

view 只保存临时显示状态；密码、槽位等持久状态仍在 `Puzzle` 里。每个 view 的
详细说明和参考图放在 `game/puzzle/views/<view>/README.md`；password、
elevator、chess、TV 和 psw_pool 已经迁入各自目录，keypad/shard_pink
暂时留在 `puzzleui.cpp`。

## Item detail

背包只保存 item id；名称、图标、说明和详情视图都由 `ItemDatabase`
按 id 解析。选中道具后按 `R` 打开放大查看界面：

- 大多数道具是纯 icon 道具：放大显示图标 + `assets/items.json` 的
  `description`；图标在启动时由 `icon` 描述符生成（`key` / `shard` /
  `coin` / `image`）。
- 自带程序的道具用 `type` 声明：`paper`（折叠/展开，沾水后叠红色图案）、
  `paper_wet`、`moon_block`（正反面 + 动态密码）、`door_card`、
  `diary`（翻页阅读，读到指定跨页发 `diary.page.*` 事件）、
  `chest`（选中金质小钥匙或金币，点击对应宝箱直接领取奖励）。
- `X`、`Esc` 或 `R` 关闭；底部显示当前状态的说明文本。
- `combines` 仍写在 `assets/items.json`；把另一个道具拖到当前道具上完成组合。

调试时 `PIG4_GIVE=combine` 给手电筒和电池，`PIG4_GIVE=all` 发全部道具，
`PIG4_GIVE=<任意道具 id>` 只发指定道具，例如 `PIG4_GIVE=key_8`。
`PIG4_OPEN_ITEM=moon_block` 直接打开查看界面；`PIG4_SELECT_ITEM=gold_key`
切换背包选中项；`PIG4_ITEM_CLICK=N` 会点击内容区 N 次（每帧一次）。

调试入口：`PIG4_OPEN_PUZZLE=puzzle_303` 直接打开操作界面，
`PIG4_PUZZLE_KEY=8` 在第一帧模拟点击数字 8。
`PIG4_OPEN_PUZZLE=5W_puzzle1` 打开字母密码器，
`PIG4_PUZZLE_TEXT=retaw` 逐键输入密码。
`PIG4_OPEN_PUZZLE=puzzle_pool` 打开游泳池密码器，
配合 `PIG4_PUZZLE_KEY=591274638`；`PIG4_POOL_CARD=1` 会持续点击面板中心，
滑开动画结束后取走临时门禁卡。

`PIG4_OPEN_PUZZLE=puzzle_lifesong` 打开生命之歌机关；`PIG4_PUZZLE_DROP_AT`
可以按 `itemId,x,y` 的格式模拟把碎片放到面板坐标（多条用 `;` 分隔），
`PIG4_PUZZLE_KEY=1133334` 让 1~4 号位分别 +1 得到 2041。用 `PIG4_FLAG=got.idcard` 模拟已拿过卡。
`PIG4_PUZZLE_DROP_AT=shard_pink,223,81;shard_orange,133,127`。

`PIG4_OPEN_PUZZLE=puzzle_6N_lab` 打开六楼华容道；`PIG4_PUZZLE_KEY` 可以逐位
模拟点击 1~9 号格，例如解序列
`PIG4_PUZZLE_KEY=8963254785632147856985`。`PIG4_POOL_CARD=1` 会在刷卡器
露出后点击面板中心完成刷卡。

## 状态与条件

世界状态、事实/resolver、结构化 predicate 和"谁可以读谁"的边界，见
[docs/state-and-conditions.md](docs/state-and-conditions.md)。要点：无 class 的东西进
WorldState，有 class 的实体自己存状态；"发生过"查 `event.*` 事实，"当前值"查 resolver；
JSON 里的条件用 `all/any/not`，代码里的条件直接写 C++。

存档时间线的数据层（槽位目录、树节点、旁挂缩略图、绿色路径与跨平台处理）见
[docs/save-timeline.md](docs/save-timeline.md)。拍照/相册与槽位级笔记见
[docs/photo-notes.md](docs/photo-notes.md)。

## Assets

- `assets/hotel/building.json`：房间 grid、portal、相机落点；
- `assets/hotel/styles.json`：全局门/窗样式表；
- `assets/items.json`：道具放大视图和组合配方；
- `assets/images/`：原版导出的道具图；
- `assets/chara/`：角色立绘与表情差分；
- `assets/cg/`：剧情 CG 与主页面背景/Logo；
- `assets/hotel/README.md`：PH marker、manifest 和烘焙流程。

## Roadmap（待完成系统）

- **成就一览页面**：结局与成就记录展示。
