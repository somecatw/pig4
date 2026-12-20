# 4wmoon — 四楼西走廊的月形凹槽

三块板叠在一起：

1. **盖板**：夜空 + 黑色的月形凹槽（`4wmoon.png`）。把「月亮积木」拖进凹槽后整块盖板下滑。
2. **六位数字板**：六个绿色七段数码管，点一下对应位 +1，9 之后回到 0（`4wmoon2.png`）。
   密码是「`0` + 二楼西走廊 RLUD 的四位密码 + `0`」：RLUD 解出 `2727` 就输 `027270`。
3. **暗格**在二西 RLUD 解开且六位密码正确后露出五位密码和 5 号钥匙（`4wmoon3.png`）。电脑启动安全程式后，在同一块数字板上输入 `000048`，再滑开一层可取第二节电池。

## 实现约定

- 破解过程不显示任何文字（项目 puzzle 约定），只用板子滑动作为反馈。
- 月亮积木插入即消耗，和原版 `_30_Moon` / `_31_Moon` 的 `Wpl.subItem(now_item)` 一致。
- 六位密码不在 building.json 里写死：运行时通过 `bindDynamicCodes()` 监听
  `2w_rlud_code` 计算，读档和新开局都会自动对上。
- 月亮机关生成 `pc_code`，控制室电脑从同一局的动态密码表读取五位密码。
- 解开后仍保留交互：可以回来看五位密码、取走钥匙。

## 事件表

```text
out:
  place     { itemId }     // 月亮积木拖进凹槽
  increment { index }      // 点第 index 位数字
  takeKey   { }            // 取暗格里的 5 号钥匙
  takeBattery { }          // 取第二节电池

in:
  setState  { moonInserted, solved, keyTaken, secondOpen, batteryTaken, digits: [int x6],
              code5: QString, moonItem: QString }
```

`viewEvent` 只描述玩家做了什么；密码、插入状态、钥匙是否取走都在 `MoonPuzzle` 里，
并由 `saveState()` / `restoreState()` 持久化（`digits`、`moonInserted`、`solved`、
`keyTaken`、`secondOpen`、`batteryTaken`、`solution`、`code5`）。

## 调试

```text
PIG4_OPEN_PUZZLE=puzzle_4wmoon          # 直接打开面板
PIG4_GIVE=moon_block                    # 背包里放一块月亮积木
PIG4_PUZZLE_DROP_AT=moon_block,476,178  # 直接塞进凹槽（面板坐标）
PIG4_PUZZLE_KEY=111                     # 数字键 1~6 让对应一位 +1
PIG4_PUZZLE_CLICK=303,131               # 点暗格里的 5 号钥匙
```

`PIG4_PUZZLE_CLICK` 是新加的通用钩子：按面板坐标发一次鼠标按下 + 抬起，
任何需要命中测试的机关都能用。
