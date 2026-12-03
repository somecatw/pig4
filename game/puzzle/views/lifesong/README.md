# 生命之歌机关

`puzzle_lifesong` 的 view、puzzle 逻辑和程序化绘制都在本目录，中央只调用
`createLifesongPuzzle`。设计参考是 `lifesong.md` 和 `1.png`~`3.png`。

- 上方矩形凹槽分成两个三角槽：粉色碎片放上面、橙色碎片放下面才正确。
- 碎片可以从背包拖入，点击已放入的碎片会取回背包；同一块碎片不能同时占两个槽。
- 下方四位数字每点一次 `+1`（0~9 循环），密码来自临时门禁卡：`2041`。
- 两个槽正确且密码为 `2041` 时完成，发布 `puzzle_lifesong.solved`。
- 完成后解锁 `room_lifesong/lifesong_manager`；机关仍可重新打开，把已经放入的
  碎片取回背包（`allowsPostSolveInteraction()`），密码和槽位状态会保留。

## Events

```text
out:
  place     { slot: int, itemId: QString }   // slot 0=上, 1=下
  take      { slot: int }
  increment { index: int }

in:
  setState { topShard: QString, bottomShard: QString, digits: [int x4] }
  feedback { text: QString, durationMs: int }
```

## Debug

```text
PIG4_OPEN_PUZZLE=puzzle_lifesong
PIG4_PUZZLE_DROP_AT=shard_pink,223,81;shard_orange,133,127
PIG4_PUZZLE_KEY=1133334   # 1/2/3/4 分别让对应一位 +1 → 2041
```
