# 存档时间线（数据层）

一个槽位（slot）= 一次新游戏。槽位里是一棵存档树：每个节点记自己的 `parent`，
`head` 指向当前所在节点；读旧节点再保存就从那里分叉。目前只做数据层，GUI 还没有接。

## 位置（绿色存档）

```
saves/
  slots/<slotId>/slot.json
  slots/<slotId>/thumbs/<nodeId>.jpg
  slots/<slotId>/notes.txt     # 槽位级纯文本笔记
  media/                       # 拍照相册的共享媒体池
  notes-pending.txt            # 还没首次存档的新游戏笔记
```

- 默认根目录：可执行文件同级的 `saves/`（开发时是 `build/saves/`，发布包是 exe 旁边）。
- macOS：如果程序在 `.app` 里，根目录放在 `.app` 同级的 `saves/`（bundle 内部只读）。
- `PIG4_SAVE_DIR` 环境变量优先；用于测试或游戏放在只读目录时指到可写位置。
- 不做静默回退（不写到 AppData）；目录不可写时保存直接报错，保持"绿色"语义。
- `saves/` 已加入 `.gitignore`。

## 文件结构

`slot.json`：

```json
{
  "format": "pig4-timeline",
  "version": 1,
  "slot": {
    "id": "20261211-213650",
    "createdAt": "2026-12-11T21:36:50.641",
    "lastPlayedAt": "2026-12-11T21:36:50.663",
    "title": "新建游戏",
    "nextNodeId": 3
  },
  "head": 2,
  "nodes": [
    {
      "id": 1, "parent": -1, "kind": "root",
      "createdAt": "...", "playtime": 0,
      "summary": { "room": "room_301", "label": "新建游戏" },
      "thumb": "",
      "state": { "world": {...}, "player": {...}, "doors": [], "items": {...},
                 "puzzles": [], "dynamicCodes": {}, "map": {...}, "photos": [] }
    },
    {
      "id": 2, "parent": 1, "kind": "manual",
      "createdAt": "...", "playtime": 70,
      "summary": { "room": "room_303", "label": "三楼·303房" },
      "thumb": "thumbs/2.jpg",
      "state": { ... }
    }
  ]
}
```

- `state` 就是原 v3 存档快照（world facts + player/背包 + 域快照），不再带
  `format/version/savedAt`。
- `id` 单调递增（`nextNodeId`）；`parent = -1` 是根；子节点由 parent 推导，不存 children。
- `kind`：`root` / `manual`，`auto` 预留。
- `playtime`：本次新游戏累计秒数，由调用方传入。
- `head`：读档后指向读的节点，保存时在它下面追加子节点。

## 新游戏根节点

新游戏开局时抓一份状态快照放在内存里（不落盘）。存档界面会先列出这条“待保存
时间线”：只有一个根节点 `kind=root`、`label="新建游戏"`、无缩略图，`createdAt`
取开局时间，页签也只显示这个时间。首次手动或自动保存时创建槽位目录，把这份
快照写成根节点，并把当前进度作为它的第一个 `manual` 或 `auto` 子节点。如果
新游戏一次都没保存过，退出后不会留下槽位目录。

## 自动存档和循环结局

每轮在以下三种情况下请求自动存档。

- 首次解开机关（`*.solved`）或推进关键状态。分段密码、解锁后续线索、首次旋转魔方等由 `isProgressEvent` 判定。
- 首次获得道具（`got.*`），包括场景拾取、机关奖励、剧情发放和合成。消耗道具或取回已放入槽位的道具不触发。
- 首次播完一段剧情。危险门前的临时选择除外。

连续请求合并到回到实景后再写入，避免保存过场机位。

循环结局选择“继续游戏”时，保留当前槽位、累计游玩时长和读档记录。
世界重置并增加轮次，等 301 的开场播完后，在当前节点下追加一个 `auto` 子节点。
读回上一轮的节点会恢复当时的轮次、门锁和剧情进度，可以从那里再走另一条分支。
选择“提交成绩”才会写入跨档的循环结局记录。

## 缩略图

- 旁挂文件，不放 base64：320×180，JPEG q80；JPEG 插件缺失时自动退回 PNG。
- 写入顺序：先写缩略图，再原子写 `slot.json`；失败最多留下孤儿图片。
- `thumb` 存相对槽位目录的路径（`thumbs/<id>.jpg|png`），为空表示无图。

## 原子性

- `slot.json` 用 `QSaveFile` 写临时文件后 rename。
- 删除槽位 = `QDir::removeRecursively()`（只接受合法槽位 id：字母数字、`-`、`_`）。
- 每次保存重写整个 `slot.json`；目前节点状态很小，暂不做增量格式。

## 删除

- 删节点 = 只删这一个存档点：它的子节点改挂到它的父节点（打开时才会重排，不额外写结构）；
  节点缩略图一起删；id 不复用。`head` 指向被删节点时回退到父节点，正在进行的游戏不受
  影响，下次保存从父节点分叉。
- 根节点（新建游戏）不能删；清空整条用 `deleteSlot`。
- 游戏内不能删除正在游玩的时间线（会让 `activeSlotId` 悬空）；标题页和其他时间线不受限。
- 顺序：先原子写 `slot.json`，再删缩略图；失败最多留下孤儿图。

## 跨平台

- 路径统一用 `QDir`/`QDir::cleanPath`，存储里的相对路径使用 `/`；槽位 id 只含
  数字和连字符，Linux/macOS 大小写敏感也不会有歧义。
- macOS 使用 `Q_OS_MACOS` 判断 bundle 路径；非 bundle（开发版）与 Windows/Linux
  一样用 exe 同级目录。
- 时间戳用 `Qt::ISODateWithMs` 的本地时间字符串；槽位列表按该字符串倒序。

## API（game/saveslot.h）

```cpp
SaveSlotStore store;
store.listSlots(&slots);                       // 槽位列表（按创建时间倒序）
store.createSlot(state, room, label, playtime, thumbnail, &info);
store.appendNode(slotId, state, "manual", room, label, playtime, thumb, &nodeId);
store.loadSlot(slotId, &data);                 // 元数据 + 节点树
store.loadNodeState(slotId, nodeId, &state);   // 单节点快照
store.setHead(slotId, nodeId);                 // 读档后更新当前节点
store.deleteNode(slotId, nodeId);              // 删节点：子节点改挂父节点，head 回退
store.deleteSlot(slotId);
```

自检：`PIG4_SAVE_DIR=<临时目录> PIG4_SAVE_SELFTEST=1`，启动时创建槽位、追加节点、
列槽位、读节点、改 head、删槽位，并把结果打到日志。

## UI（第一版）

- 入口：标题页 “读取进度”（只读模式，无保存按钮）；游戏内 选项 → “存档 / 读档”。
  调试 `PIG4_OPEN_TIMELINE=1`（游戏内）、`PIG4_OPEN_TITLE_TIMELINE=1`（标题页）。
- 全屏网格：x = 树深度；y 按 DFS 先序分配行号（第一个子节点沿用父行，其余子节点在
  上一棵子树整体之后取新行），每个子树占连续行段，分支不会交错。
  槽位页签只显示创建时间（`yyyy-MM-dd HH:mm`），不再带标题。
  卡片 = 320×180 缩略图（卡片内缩放到 156×88）+ 房间名 + 短日期 + 类型角标；
  head 黄色描边（仅游戏内；标题页没有“当前节点”、不预选），选中蓝色描边，
  选中节点到父节点的连线同步高亮。
- 底部预览：320×180 原图、完整时间、类型、时长；`读取`（游戏内二次确认）；
  `保存当前进度`（仅游戏内、查看当前时间线时可用）；`删除节点`（选中非根节点时可用，需确认）。
- 页签旁 `删除时间线`：整条删除，需确认；游戏内正在游玩的时间线禁用。
- 操作：拖动空白平移、滚轮缩放、双击卡片读档；槽位页签切换查看。
- 保存/读取都是先关闭时间线界面，再抓帧 / 应用存档（缩略图需要干净的 3D 帧，
  `SaveController` 也要求 overlay 已关闭）。
- 调试：`PIG4_TIMELINE_SAVE=1` 直接走保存数据路径；`PIG4_TIMELINE_LOAD=<slot>:<node>`
  直接读取某个节点。

## 还没做

- 槽位上限执行（暂定 5，数据层目前不限）、重命名/导出 zip；
- 旧存档不迁移。
