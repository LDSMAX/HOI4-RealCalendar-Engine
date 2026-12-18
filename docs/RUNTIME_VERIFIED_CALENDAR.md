# HOI4 日历结构运行期验证结果

适配日期：2026-12-18

## 目标版本

- 文件：`hoi4.exe`
- 版本：Operation Postern `v1.20.2.1.0f3f`
- 大小：`56,600,184` 字节
- SHA-256：`D4584FDAF6593CA08696715C8FB773A87BDE28727C92B6B7F796C9B01AAB16FE`
- CHourlyTick RVA：`0x001F3890`
- 入口补丁：21 字节

## `v1.20.2.1` 适配运行结果

2026-12-18 对 Steam build `27391996` 完成静态核对和运行验证：

- `CHourlyTick` 仍位于 RVA `0x001F3890`，入口补丁的 21 字节一致。
- 日 getter 仍位于 `0x0017F710`，月份 getter 仍位于 `0x0017FAA0`，
  两个入口的机器码均未变化。
- `CHourlyTick` 仍调用上述两个 getter，日期字段偏移仍为
  `+0x478/+0x47C/+0x480/+0x484/+0x488`。
- 可执行文件大小和 PE 映像大小未变；PE 校验和及文件 SHA-256 已更新。
- 使用无 Mod 快速开局，在 `1936-01-01 12:00` 至 `1936-01-03 00:00`
  之间记录到 37 个连续样本。
- 主 Hook 和两个 getter 均在首次模拟小时后成功安装。
- 日历缓存不匹配、无效缓存形状、入口小时序列违规和 raw 小时不连续
  数量均为 0；稳定观察到两次跨日进位。

本次只验证当前可执行文件的 Hook 与日期连续推进。既有大型 Mod 播放集
遇到的是其字体纹理断言，不属于探针签名或 Hook 失败。

## 离线版本画像管理器验证

2026-12-19 对新增的本地管理器与运行时画像机制完成端到端验证：

- 当前构建命中内置 `verified` 画像，并可由管理器写入
  `.hoirc\active_profile.ini`。
- 对临时复制并修改 PE 校验和的未知版本，扫描器无需源码常量即定位：
  `CHourlyTick=0x001F3890`、日 getter `0x0017F710`、月份 getter
  `0x0017FAA0`，并推导日期对象偏移 `0x460`。
- 未知版本生成 `candidate` 画像后，探针日志确认
  `profile_loaded status=candidate` 和 `candidate_profile_read_only=1`；
  此时 getter 与闰日写入均未启用。
- 候选模式实际记录 75 个连续样本、3 次跨日，无序列违规或缓存错误；
  游戏退出后管理器自动将其提升为 `verified`。
- 下一次启动读取外部 `verified` 画像，成功安装两个 getter Hook，证明
  运行路径不再依赖重新编译 C++ 常量。

## `v1.20.2` 适配运行结果

2026-12-13 使用当时的 Steam 构建 `27269202` 对只读探针进行了运行验证：

- `CHourlyTick` 在 RVA `0x001F3890` 成功安装 21 字节入口 Hook。
- 首次模拟小时后，日 getter `0x0017F710` 和月份 getter
  `0x0017FAA0` 均通过入口机器码校验并成功安装。
- 当前测试存档从 `2000-03-01 02:00` 开始，锚点和派生缓存一致。
- 解析到 85 个记录样本，跨越 `2000-03-01` 至 `2000-03-24`。
- 日历缓存不匹配数：0。
- 入口内检测到的小时序列违规数：0。
- 连续记录样本的 raw 小时不连续数：0。

这只确认了当前版本的主 Hook、getter、缓存结构和连续小时推进。存档恢复、
所有内联日期路径、UI、脚本、AI 与联机兼容性仍受本文末尾的已知限制约束。

## 已确认的编码规则

日期主值是全年 365 天模型下的绝对小时数：

```text
raw = 0x029C55C0
    + year * 365 * 24
    + day_of_year * 24
    + hour
```

`0x029C55C0` 等于：

```text
5000 * 365 * 24 = 43,800,000 小时
```

它不是 1936 年日期纪元，而是编译器执行有符号除法的 5000 年偏置。

例如：

```text
raw = 0x039F22C8 = 60,760,776
raw - 0x029C55C0 = 16,960,776
16,960,776 / 8760 = 1936
余数 1416 小时 = 59 天 + 0 小时
结果 = 1936-03-01 00:00
```

## 游戏状态字段

运行期确认的 `game_state` 字段如下：

| 偏移 | 字段 | 验证值示例 |
|---:|---|---|
| `+0x460` | CDate vtable | 指向 `hoi4.exe` 内 |
| `+0x468` | 绝对编码小时 | `0x039F22C8` |
| `+0x47C` | 当前月份长度 | `31` |
| `+0x478` | 绝对年份 | `1936` |
| `+0x480` | 月内日期，0 基 | `0` |
| `+0x484` | 年内日序，0 基 | `59` |
| `+0x488` | 月份索引，0 基 | `2` |

`game_state + 0x468` 与 `date_object + 0x8` 是同一地址，因此二者相等只能证明结构连续性，不能作为两个独立数据源。

## 连续运行期样本

获得 37 个连续小时样本，关键序列如下：

```text
raw=0x039F22DF hour=23 fixed=1936-03-01 doy0=59
raw=0x039F22E0 hour=00 fixed=1936-03-02 doy0=60
raw=0x039F22E1 hour=01 fixed=1936-03-02 doy0=60
```

自动分析结果：

```text
Hook installed: True
Parsed samples: 37
Cache parse mismatches: 0
Invalid cache shapes: 0
Raw-hour discontinuities: 0
Day rollovers observed: 1
Result: calendar structure and continuous hourly progression VERIFIED.
```

## 真闰年映射

已验证的连续编码可以直接重新解释为真实公历：

```text
leap_date =
  1936-01-01
  + (engine_raw_hours - 5000年偏置 - 1936年小时数)
```

在当前数据中：

```text
fixed-calendar 1936-03-01 00:00 = raw 0x039F22C8
leap-calendar  1936-02-29 00:00 = raw 0x039F22C8
leap-calendar  1936-03-01 00:00 = raw 0x039F22E0
```

这说明不需要伪造“第 366 天暂停”或额外写缓存；核心是让所有日期转换统一使用闰年映射。剩余风险在于引擎中大量内联的固定 365 天计算、存档恢复、脚本日期比较和联机一致性。

## 实验性闰日运行结果

实验开关启用后，探针额外 Hook：

- `0x0017F710`：返回月内日期
- `0x0017FAA0`：返回月份索引

并在 CHourlyTick 完成后同步 `game_state` 的派生缓存。日期 raw 值本身不被改写。

运行结果：

```text
game.log: Start-date: 1936.2.29.1
raw 0x039F22C9..0x039F22DF
cache year=1936 month=2 day=29
month_length=29
day_of_year0=59
leap_cache_match=1

raw 0x039F22E0
cache year=1936 month=3 day=1
month_length=31
day_of_year0=60
```

自动分析结果：

```text
Parsed samples: 30
Calendar-cache mismatches: 0
Invalid cache shapes: 0
Raw-hour discontinuities: 0
Day rollovers observed: 1
  1936-02-29 23 -> 1936-03-01 00
Observed 1936-02-29: True
Leap-calendar behavior confirmed
```

因此，连续日期语义中的完整 `1936-02-29` 已经实现并实际运行。

## 尚未完成的兼容工作

- 仍有若干引擎函数直接内联使用 365 天和固定月份表。
- 存档写入、读档恢复后的缓存重建尚未完整验证。
- 所有界面控件、脚本日期比较和 AI 日期路径尚未逐项审计。
- 联机要求所有客户端使用完全相同的 DLL 和启用状态。
- 当前实验模式默认关闭；只完成过一个测试存档的运行期验证。
