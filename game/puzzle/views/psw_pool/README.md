# 游泳池密码器

`puzzle_pool` 的普通码为 `591274638`，隐藏码来自 301 电视的 `tv_hidden_code`。
和 303 共用 `keypad/` 的九宫格绘制、点击区域和输入逻辑，泳池使用蓝色主题。
鼠标和数字键共用同一组按键，每个数字每轮只能按一次。输错时按满九格才提示并复位。
`psw_pool/` 负责两种密码的判定、滑盖和取卡。`pool_1.png` 和 `pool_2.png` 是参考图。

- 两种密码都要求电视已开机（`event.tv.on`）。密码正确后柜门向左滑开，3D sprite 也会同步成滑开状态。
- 隐藏解额外显示放大镜线索 `1,2,1`，保存 `hiddenSolved` 并发布 `pool.hidden`，供休息室后续查询 `event.pool.hidden`。首次开柜即锁定解法，旧档已开柜按普通解处理。测试两路时请用开柜前的存档。
- 内部是临时门禁卡；点击面板只会发出通用 `click`，由
  `PoolKeypadPuzzle` 判断已解锁后再发 `itemGranted("idcard")`。奖励道具
  属于 puzzle 逻辑，不写进 `building.json`。
- 中途关闭界面不会重置已解锁状态；再次打开直接显示滑开后的柜子。
- 电视开机后可用 `PIG4_OPEN_PUZZLE=puzzle_pool` + `PIG4_PUZZLE_KEY=591274638` 测试普通解。
  `PIG4_POOL_CARD=1` 会每帧向面板中心发送鼠标点击，动画结束后自动取卡。

## Events

```text
out:
  digit    { value: int }
  click    { }

in:
  pressed  { value: QString }
  setState { unlocked: bool, hidden: bool, cardTaken: bool, animate: bool }
  feedback { text: QString, durationMs: int }
```
