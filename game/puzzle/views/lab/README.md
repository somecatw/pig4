# 六楼北走廊八数码华容道

`puzzle_6N_lab` 的 view、puzzle 逻辑和程序化绘制都在本目录。参考图是
`lab1.png`（初始）、`lab2.png`（还原）、`lab3.png`（刷卡器）。

- 3×3 滑块，点击空位旁边的 tile 滑动；初始状态固定为
  `2 7 8 / 6 空 5 / 1 3 4`。
- 还原状态是白色正方形回路：`1 2 3 / 4 空 5 / 6 7 8`。
- `RESET` 回到初始状态。
- 还原后整个面板向上滑开，露出刷卡器；可以点击刷卡器，或把背包里的
  `idcard`（临时门禁卡）拖到刷卡器上。两条路径都走同一个 `swipe` 事件，
  puzzle 消耗门禁卡并发布 `puzzle_6N_lab.solved`。
- 进入机关前需要在背包中选中 `idcard`（manifest `requireItem`）；刷卡后
  门禁卡被消耗，`room_6ncorridor/6N_lab` 解锁。

## Events

```text
out:
  slide { index: int }
  reset { }
  swipe { itemId: QString }

in:
  setState { board: [int x9], readerOpen: bool }
  feedback { text: QString, durationMs: int }
```

## Debug

```text
PIG4_OPEN_PUZZLE=puzzle_6N_lab
PIG4_GIVE=idcard
PIG4_PUZZLE_KEY=8963254785632147856985   # 一组 22 步解
PIG4_POOL_CARD=1                         # 面板打开后点击刷卡器中心
```
