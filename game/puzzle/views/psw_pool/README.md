# 游泳池密码器

`puzzle_pool` 的九宫格数字密码器，密码 `591274638`。view、puzzle 逻辑和
程序化绘制都放在 `psw_pool/` 内；中央 `createPuzzle` 只调用
`createPoolKeypadPuzzle`。外观由 `poolart.cpp` 生成，`pool_1.png` 是关闭
状态参考图，`pool_2.png` 是滑开后露出临时门禁卡的参考图。

- 密码正确后柜门向左滑开，3D sprite 也会同步成滑开状态。
- 内部是临时门禁卡；点击面板只会发出通用 `click`，由
  `PoolKeypadPuzzle` 判断已解锁后再发 `rewardItem("idcard")`。奖励道具
  属于 puzzle 逻辑，不写进 `building.json`。
- 中途关闭界面不会重置已解锁状态；再次打开直接显示滑开后的柜子。
- `PIG4_OPEN_PUZZLE=puzzle_pool` + `PIG4_PUZZLE_KEY=591274638` 可直接测试；
  `PIG4_POOL_CARD=1` 会每帧向面板中心发送鼠标点击，动画结束后自动取卡。

## Events

```text
out:
  digit    { value: int }
  click    { }

in:
  setState { unlocked: bool, cardTaken: bool, animate: bool }
  feedback { text: QString, durationMs: int }
```
