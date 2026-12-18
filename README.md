# HOI4 Real Calendar Engine

中文 | [English](README_EN.md)

> **状态：实验性研究原型。** 本项目使用未公开的 Windows 与 HOI4 内部结构，
> 不是官方模组，也不适合直接视为稳定成品。请备份存档，并使用独立的测试剧本。

HOI4 Real Calendar Engine 是一个面向 Windows x64 的钢铁雄心4原生运行期研究项目。
它研究并实验性地把引擎固定 365 天日历重新解释为前推公历，通过本地
`version.dll` 代理加载原生 probe，Hook `CHourlyTick`，并同步引擎中的派生日期缓存。

它**不是** Paradox Launcher 播放集里可勾选的普通 Mod，也不会修改 `hoi4.exe`
或任何 Mod 文件。启用后会在游戏目录增加运行期文件，并在游戏进程内存中替换
选定函数。

## 当前完成度

| 项目 | 状态 |
|---|---|
| `version.dll` 代理加载 | 当前验证版本可用 |
| `CHourlyTick` Hook | 已通过运行期验证 |
| 365 天日期编码解析 | 已通过运行期验证 |
| 连续小时推进 | 已验证 |
| 闰日与跨年进位 | 实验性实现，已验证 1936 年 |
| 任意剧本起始年份 | 已加入按战役日期锚定 |
| 存档、界面、脚本、AI 全覆盖 | 尚不保证 |
| 联机兼容 | 不保证 |
| 铁人与成就兼容 | 不保证 |

详细证据见 [运行期验证记录](docs/RUNTIME_VERIFIED_CALENDAR.md)，
探针实现说明见 [runtime_probe/README.md](runtime_probe/README.md)。

## 已验证游戏版本

内置画像和传统固定版本启动器会主动失败关闭。新的离线管理器可以在不联网的
情况下扫描未知版本：匹配成功时先生成只读候选画像，只有运行期连续小时与
跨日验证通过后才会持久化为已验证版本。

| 项目 | 已验证值 |
|---|---|
| 平台 | Windows x64，Steam 版 |
| 游戏版本 | Operation Postern v1.20.2.1.0f3f |
| `hoi4.exe` 大小 | `56,600,184` 字节 |
| SHA-256 | `D4584FDAF6593CA08696715C8FB773A87BDE28727C92B6B7F796C9B01AAB16FE` |
| PE 校验和 | `0x036093BA` |
| PE 映像大小 | `0x038B5000` |

HOI4 更新后函数地址和机器码可能变化，必须重新定位和验证。

## 普通用户指南

### 使用条件

- Windows 10/11 x64
- Steam 版钢铁雄心4
- 安装或移除 probe 时必须关闭游戏
- 第一次测试建议使用新存档，不要直接使用铁人或重要存档

### 自动检测与版本画像（推荐）

双击仓库根目录的：

```text
manage-hoi4-real-calendar.bat
```

离线管理器会自动：

1. 计算当前 `hoi4.exe` 的 SHA-256 并读取 PE 指纹。
2. 在 `profiles\` 与 `%LOCALAPPDATA%\HOIRC\profiles\` 中查找版本画像。
3. 已验证画像直接复用，无需重新扫描。
4. 未知版本在本地解析 PE、字符串引用、`.pdata` 和机器码签名，生成
   `candidate` 画像。
5. 候选版本只加载只读探针，绝不启用日期写入。
6. 游戏退出后分析 probe 日志；至少 24 个连续样本和一次跨日全部通过时，
   自动提升为 `verified`，以后直接复用。

管理器不访问网络。详细命令、画像位置与安全边界见
[manager/README.md](manager/README.md)。

### 传统固定版本启动器

`play-hoi4-real-calendar.bat` 仍保留，用于直接启动已经写入内核默认值的
固定版本。它不会自动生成新画像，遇到未知哈希会继续拒绝运行。

如果 Steam 库检测失败，可显式传入游戏目录：

```powershell
.\play-hoi4-real-calendar.bat -GamePath "D:\Steam\steamapps\common\Hearts of Iron IV"
```

只检查环境与安装状态，不安装、不启动：

```powershell
.\runtime_probe\play.ps1 -CheckOnly
```

重新构建 probe 后启动：

```powershell
.\play-hoi4-real-calendar.bat -Rebuild
```

### 切回原版

双击：

```text
switch-to-vanilla.bat
```

它会移除本地 `version.dll` 代理和 probe DLL，清理实验开关。完成后直接从
Steam 正常启动即可。

注意：一旦通过 bat 安装了代理，之后即使从 Steam 启动，游戏仍会加载日历版。
“切回原版”必须执行卸载流程，不能只改变启动入口。

## 安装后的文件

游戏根目录中可能生成：

```text
version.dll
plugins\hoi4_real_calendar_probe.dll
.hoirc\install.json
.hoirc\version.dll.original        # 仅在备份过第三方 version.dll 时存在
hoirc_enable_leap.flag
hoi4_real_calendar_probe.log
```

脚本不会修改 `.mod` 文件、Mod 内容或存档文件。但运行中的 Hook 会影响游戏实际
产生的日期状态，因此仍应使用测试存档。

## 兼容性说明

探针位于数据和脚本 Mod 之下，普通 Mod 或全面重构 Mod 通常不会改变 probe 对
`hoi4.exe` 的定位。但所有日期使用路径并不因此自动兼容。

已知限制：

- 仍有内联的 365 天计算尚未逐项审计。
- 存档写入、读档恢复、全部界面控件、脚本比较和 AI 日期路径尚未完整覆盖。
- 其他原生 DLL Hook，或也会占用 `version.dll` 的插件可能发生冲突。
- 联机要求所有玩家使用完全相同的游戏版本、DLL 和日历状态。
- 不承诺铁人成就兼容。
  多个总转换 Mod 会独立造成崩溃。

在完成相应兼容性验证前，请仅将其用于个人单机实验。

## 日志与基础验证

默认日志位置：

```text
<HOI4 根目录>\hoi4_real_calendar_probe.log
```

当前 probe 版本可关注以下日志标记：

```text
probe_version=7
hourly_hook_installed
experimental_leap_deferred_until_first_tick
experimental_leap_installed_after_first_tick
leap_anchor_set
leap_cache_match=1
```

自动分析：

```powershell
.\runtime_probe\analyze_log.ps1 `
  -LogPath "D:\Steam\steamapps\common\Hearts of Iron IV\hoi4_real_calendar_probe.log"
```

正常情况下应观察不到原始小时值断点，并能在跨越日界时看到日期连续进位。

## 开发者指南

### 编译要求

- Windows x64
- CMake 3.16+
- Ninja
- 支持 C++20 的 MinGW-w64 或 MSVC

### 根项目与测试

```powershell
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

根目录 `build.bat` 会清理后重新构建并执行测试。

### 运行期 probe

```powershell
cmake -S runtime_probe -B runtime_probe/build -G Ninja
cmake --build runtime_probe/build
```

主要产物：

```text
runtime_probe\build\version.dll
runtime_probe\build\hoi4_real_calendar_probe.dll
```

### 目录结构

| 路径 | 用途 |
|---|---|
| `src/` | 公历运算、引擎日期编码解析、离线和只读探针支持 |
| `runtime_probe/` | `version.dll` 代理、原生 Hook DLL、安装与卸载脚本 |
| `tests/` | 日期运算与编码回归测试 |
| `tools/` | 离线 PE 扫描和进程日期诊断工具 |
| `docs/` | 逆向证据、运行验证和后续计划 |
| `build.bat` | 根项目清理构建与测试 |
| `play-hoi4-real-calendar.bat` | 安装日历版并启动 |
| `switch-to-vanilla.bat` | 移除 Hook 并恢复原版启动 |

构建目录、本地日志以及体积巨大的 `docs/full_disasm.txt` 不应提交到源码仓库。

## 实现要点

引擎日期由“绝对年份 + 固定 365 天年内日序 + 小时”编码，并包含 5000 年的
有符号除法偏置。实验模式不再假设所有剧本都从 1936 年开始，而是把当前战役或
读档后看到的首个有效日期作为锚点。

为了降低大型全面重构 Mod 的启动风险：

- 暂停状态全内存扫描默认关闭，仅用于显式诊断。
- 月份和日期 getter Hook 延迟到第一次模拟小时 tick 后安装。
- 锚点尚未建立时保留引擎绝对年份，避免 2000、2020 等剧本退回上一年。

## 常见问题

### 提示 “Unsupported hoi4.exe”

当前可执行文件与已验证 SHA-256 不一致。不要在未重新验证 RVA、签名和偏移的情况下
绕过检查。

### 游戏卡在主菜单或启动时崩溃

1. 运行 `switch-to-vanilla.bat`。
2. 在 Launcher 中新建干净播放集，只启用目标总转换 Mod 及其必要依赖。
3. 移除标记为已取消订阅、仅支持旧版本或互相冲突的工具包。
4. 重新启用日历 probe，并使用新剧本测试。
5. 提交问题时附上 probe 日志和最新的 `crashes\hoi4_*` 目录。

### 游戏目录已有第三方 `version.dll`

不要直接覆盖。应先备份，或把 probe DLL 接入现有 DLL 加载器。

## 参与贡献

欢迎提交 Issue 和 Pull Request。兼容性报告最好包含：

- HOI4 版本和 `hoi4.exe` SHA-256
- 启用的播放集、Mod 名称和版本
- 是否启用 probe
- `hoi4_real_calendar_probe.log`
- 最新的 `crashes\hoi4_*` 目录
- 可复现步骤和预期日期行为

请勿提交游戏可执行文件、提取的游戏资源、第三方 Mod 素材、个人存档、崩溃转储、
个人路径或超大的生成反汇编文件。

## 后续工作

- 审计全部日期转换和内联 365 天路径。
- 验证存档写入与读档恢复。
- 覆盖界面、脚本、AI 和全面重构 Mod 的日期使用路径。
- 改进多个 Hook 的共存和版本签名识别。
- 建立兼容性与回归测试矩阵。

## 免责声明

本项目为非官方项目，与 Paradox Interactive 及钢铁雄心4开发团队无隶属或背书关系。
项目依赖未公开内部结构，可能随游戏更新失效。本仓库不授予重新分发游戏文件或
第三方 Mod 素材的权利。

## 许可证

本仓库目前尚未声明开源许可证。公开发布前必须补充明确的 `LICENSE` 文件，
例如 MIT、GPL-3.0 或其他适合项目目标的许可证。没有许可证时，默认版权限制仍然适用。
