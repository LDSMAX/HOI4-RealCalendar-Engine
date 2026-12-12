# HOI4 引擎只读运行期探针

## 当前状态

- 默认只读，不写引擎日期
- 不修改 `hoi4.exe`
- 动态定位当前版本中的 CHourlyTick 候选函数
- 日志记录候选日期编码和派生偏移
- 已完成连续小时和跨日进位运行期验证
- 提供默认关闭的实验性闰日模式
- 当前已验证 `v1.20.2.0.25c1`（Steam build `27269202`）

2026-12-13 的当前版本运行验证从 `2000-03-01` 连续推进到
`2000-03-24`，未出现缓存形状错误、getter 安装失败或入口检测到的小时
序列违规。存档恢复和所有内联日期路径仍未完成全面验证。

## 构建

```powershell
cd C:\Users\Administrator\Desktop\HOI4-RealCalendar-Engine\runtime_probe
cmake -S . -B build -G Ninja
cmake --build build
```

## 安装到 HOI4 根目录

构建后会产生：

```text
build\libversion.dll
build\libhoi4_real_calendar_probe.dll
```

复制为：

```text
D:\Steam\steamapps\common\Hearts of Iron IV\version.dll
D:\Steam\steamapps\common\Hearts of Iron IV\plugins\hoi4_real_calendar_probe.dll
```

如果已经存在第三方 `version.dll`，不要覆盖；改用现有 DLL 加载器加载 probe DLL，或先备份原版本。

## 日志位置

```text
D:\Steam\steamapps\common\Hearts of Iron IV\hoi4_real_calendar_probe.log
```

## 日志判断标准

需要确认：

- `encoded_global == encoded_object`
- `month_index` 在 0 至 11
- `month_length` 在 28 至 31
- 编码值每小时稳定递增
- 1936 年 2 月长度是否为 28
- 2 月 28 后是否直接进入 3 月 1

只有所有字段连续且地址稳定，才允许进入闰年写入阶段。

## 自动验证

```powershell
.\analyze_log.ps1
```

结构完整且跨过日界时输出：

```text
Raw-hour discontinuities: 0
Day rollovers observed: 1
Result: calendar structure and continuous hourly progression VERIFIED.
```

## 实验性闰日模式

```powershell
.\set_leap_mode.ps1 -Enable
.\set_leap_mode.ps1 -Disable
```

该模式在当前 `v1.20.2.0.25c1` 中 Hook `0x0017F710` 和
`0x0017FAA0`，在旧 `v1.20.1.0.0fd1` 中对应 `0x0017F4F0` 和
`0x0017F880`，并同步游戏状态中的日期缓存，但不修改绝对日期 raw 值。已验证：

```text
1936-02-29 00..23 -> 1936-03-01 00
```

当前版本会把进入游戏或读档时的首个有效日期设为本次日历锚点。日期换算
不再固定从 1936 年开始，因此早年份剧本不会因负偏移停止更新，晚年份剧本
也不会被累计闰日拉回上一年。日志中的 `leap_anchor_set` 记录实际锚点。

在锚点尚未建立时，日期读取会保留引擎自身的绝对年份，避免 2000、2020 等
晚年份剧本在首个 tick 前回落到 1999、2019。暂停内存扫描仅用于显式诊断。

TNO 等大型 Mod 的兼容模式默认不进行暂停状态内存扫描。月份和日期 getter
Hook 会在第一次模拟小时 tick 后才安装，避免干扰 Mod 主菜单和数据库初始化。

该模式仍是实验阶段，不代表存档、所有脚本路径和联机兼容已经完成。
