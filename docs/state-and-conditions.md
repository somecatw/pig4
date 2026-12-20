# 状态与条件（WorldState / predicate）

这份文档描述 pig4 的"世界状态"和"前置条件"设计：什么状态放在哪里、谁可以读、用什么方式读、
以及条件应该写成什么形式。目标是避免同一份状态出现两个真相，同时让剧情、机关、交互物都能
用同一种方式表达"在满足某些条件时才发生"。

## 三条事件通道

| 通道 | 载体 | 用途 |
|---|---|---|
| view → 实体（MVC） | PuzzleView 的 typed 信号 | 谜题内部：按键、拖放、刷卡……只在同一个机关内流转 |
| 实体之间 | `GameEvents` 总线（瞬时） | 谜题/门/电梯/剧情/物品之间的玩法事件 |
| 历史记录 | WorldState 的 `event.*` 事实 | "发生过没有"的持久查询；由 GameEvents 旁路观察者自动记录 |

不要把三者混用：MVC 信号不进总线，总线事件不是状态，事件事实不能表达"当前值"。

## 核心边界

一句话：**有自己 class 的实体自己存状态；没有 class 的东西进 WorldState；跨实体一律通过
WorldState 或事件事实读取，不直接访问对方。**

| 条件的主体 | 状态归属 | 条件怎么写 |
|---|---|---|
| 剧情、拾取、InteractTarget（无独立 class） | WorldState facts | 剧情用 JSON predicate；交互用代码条件 |
| 谜题 / 门 / 电梯（有 class） | 实体自己的 `saveState()` | 谜题门槛写在谜题类自己的判定点里 |
| 谜题 → 谜题 | 对方发的事件事实 | `world->hasFact("event.<peer>.solved")` |
| 谜题 → 世界（剧情/道具等） | WorldState facts | 直接读 facts |
| 世界 → 实体当前状态 | resolver | `placed.<item>.<room>.<marker>` 等 |

补充裁定：
- **blocker 属于门的边界**，继续保持 `items.blockers` 快照，不进 WorldState；
- **谜题门槛不加 `unlockWhen` 配置、不做基类虚函数**：每个谜题在自己的提交点写普通的
  C++ 判断；只有"世界事实"和"事件事实"是共享接口；
- **交互物条件不走配置**：`MainWindow::targetAvailable()` 按 `room + marker` 写代码规则，
  不满足时在准星扫描阶段直接跳过——无高亮、无提示、不可 F（静默）。当前规则：
  302 枕头需要 `event.diary.page.2`，401 衣服需要 `event.diary.page.10`（原版日记隐藏物品）。

## 事实（facts）

事实是持久化的布尔集合，存在 WorldState 里，是它唯一序列化的内容。

| 命名空间 | 语义 | 写入者 |
|---|---|---|
| `event.<事件名>` | 该事件发生过（单调，永不清除） | GameEvents 观察者自动记录 |
| `got.<itemId>` | 该道具获得过（不等于当前持有） | `MainWindow::addItem` |
| `visited.<roomId>` | 房间访问过 | `MapState::roomVisited` 信号 |
| `flag.<名字>` | 剧情/机关手动标记（开场、看过某线索……） | 剧情命令、机关代码 |
| `flag.known.xuyang` / `flag.known.ruxin` | 知道胥洋、如心的身份，对应原作 `knowName[7]` / `knowName[3]` | 胥洋剧情在各自揭名时写入 |
| `trigger.<id>` | 一次性剧情触发器已触发 | StoryDirector |
| `taken.<room>.<marker>` | 该拾取点已被取走 | `MainWindow` 拾取成功时 |
| `flag.story.<room>.<marker>` | story 型交互已触发 | `MainWindow` 交互时 |

注意：

- `event.*` 是**历史**。想知道"现在是否转着"之类，用 resolver，不要用正反两条事件去模拟开关。
- 命名允许任意前缀，但没有注册 resolver 的叶子一律按事实精确查找；调试面板可以看到全部事实。
- 旧存档没有的事实，读档时按需派生：背包 → `got.*`，地图访问 → `visited.*`。

## Resolvers（现态查询）

resolver 按前缀注册，求值时直接询问真正的持有者，不复制状态。

| 前缀 | 语义 | 实现 |
|---|---|---|
| `item.<id>` | 当前背包含该 id | MainWindow |
| `selected.<id>` | 背包当前选中该物品，供机关面板点击槽位时查询 | MainWindow |
| `here.<roomId>` | 当前房间 | MainWindow |
| `floors.rotated` | 楼层当前是否旋转 | RoomManager |
| `placed.<item>.<room>.<marker>` | 该机关槽位当前是否持有该物品 | `Puzzle::holdsItem()` |

机关想让别人查询自己的"当前状态"，实现 `holdsItem()`；想让别人知道"发生过"，发事件。
两者都不做，内部状态就只属于自己。

## JSON predicate（只给数据用）

JSON 里的条件使用结构化节点，不写表达式字符串：

```json
"when": {
  "all": [
    "item.idcard",
    "got.shard_pink",
    "got.shard_orange",
    { "not": "placed.shard_pink.room_3wcorridor.puzzle_3W" }
  ]
}
```

- 节点：字符串叶子、`{"all": [...]}`、`{"any": [...]}`、`{"not": 节点}`；也接受 `true/false`。
- 叶子交给 WorldState：前缀命中 resolver 就现查，否则按事实精确查找。
- 结构错误（未知键、`all` 不是数组、一个对象里多个键）返回错误；条件不满足时返回
  "第一个不满足的叶子"，供日志和 F3 使用。
- 目前唯一的消费者是 `storyTriggers.when`。它不是通用脚本语言，也不需要代码侧再包一层。

## C++ 条件（代码里直接写）

条件只在代码内部使用时，直接写普通 C++，不使用 predicate：

```cpp
// 谜题门槛：电视没开时，正确密码也按错误处理（原版行为）
if (!worldState()->hasFact("event.tv.on")) {
    showKeypadFeedback(view, keypadErrorText());
    return;
}
```

```cpp
// 需要现态时，走 resolver 叶子
bool v = false;
worldState()->evaluateLeaf("placed.shard_pink.room_3wcorridor.puzzle_3W", &v);
```

谜题门槛的形态固定为"在置 `solved` / 产生副作用之前，自己的类里做判断"。
样板：`PoolKeypadPuzzle::submitCode()` 检查 `event.tv.on`。

## 存档 v3

WorldState 保存布尔事实 `world.facts` 和可选的整数计数 `world.counters`。旧档缺少计数时按 0 处理。
其中 `shadow.passages` 记录五西击毙黑影后到达 301 的过门次数，达到 8 次即停止增长。其余各域快照仍由 SaveController 汇总。

```json
{
  "format": "pig4-save",
  "version": 3,
  "world":     { "facts": ["event.tv.on", "got.gold_key", "..."] },
  "player":    { "position": [...], "look": [...], "room": "...",
                 "inventoryIndex": 0, "inventoryPage": 0,
                 "inventory": ["gold_key", "..."] },
  "doors":     [ ... ],
  "items":     { "blockers": [...] },
  "puzzles":   [ { "room": "...", "marker": "...", "kind": "...", "state": { ... } } ],
  "dynamicCodes": { ... },
  "map":       { "visitedRooms": [...] }
}
```

- 不存的：道具名称/图标/详情视图（按 id 解析）、表现层状态（角度、动画、相机平滑）。
- `story` 段已取消：触发器一次性标记 → `trigger.*`，开场 → `flag.intro_started`。
- 迁移：v1/v2 读取时 `firedTriggers → trigger.*`（旧的 `\n` 键改写为 `@`）、
  `introStarted → flag.intro_started`、`completed` 丢弃；`items.pickups → taken.*`、
  `items.interactions → flag.story.*`；`got/visited` 从背包/地图派生。
- 读档回填：facts 恢复后由 `RoomManager::applyInteractionFacts()` 设置
  `collected/storyPlayed` 并恢复世界 sprite 可见性。
- 计划收编：`map.visitedRooms` 改为纯读 `visited.*`；blocker 保持快照。

## Story / 交互 / 谜题的三种消费方式

| 消费者 | 条件形式 | 原因 |
|---|---|---|
| 剧情触发器 | JSON predicate | 剧情是数据驱动的内容，没有独立 class |
| 交互物 | 代码条件（`targetAvailable()` 里的 room+marker 规则） | 数量少、逻辑特殊，需要完全静默 |
| 谜题 | 代码判断 | 每个谜题有自己的提交点；需要访问事件事实/resolver |

## 调试

- F3 面板：事实数量、resolver 前缀、事实预览。
- `PIG4_FLAG=a,b`：注入事实。
- `PIG4_LEAF=leaf1,leaf2`：逐个求值叶子。
- `PIG4_PRED='{"all":[...]}'`：求值结构化条件并打印原因。
- `PIG4_WORLD_DUMP=1`：启动结束时把所有事实打到日志。

## 规则清单

1. 状态归它的持有者；WorldState 不复制实体内部状态。
2. 需要"发生过"→ 事件事实；需要"当前值"→ resolver。
3. 实体对外可观察的状态必须显式发事件或实现 `holdsItem()`。
4. 数据条件用 JSON predicate，代码条件直接写 C++。
5. 条件不满足默认静默；需要反馈时走对应 view 的反馈通道（对话条在全屏界面下不可见）。
6. 不新增 `unlockWhen` 之类的通用门槛配置；需要时在谜题的判定点加代码。
7. 不把 blocker 并入 WorldState（门域）。

## 当前状态

- 已完成：WorldState（facts/resolvers/save v3/F3）、结构化 predicate + 剧情 `when`、
  StoryDirector 无状态化与旧档迁移、TV→游泳池密码器门槛样板、交互物条件（日记页门控）
  与 interact 状态迁 facts（v3 的 `items` 只剩 blockers）。
- 待办：`map.visitedRooms` 收编为纯 `visited.*`；按需给其他谜题补门槛；之后是存档树与拍照相册。
