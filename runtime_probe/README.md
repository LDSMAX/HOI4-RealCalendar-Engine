# HOI4 运行期探针

这个目录只保留原生 `version.dll` 代理与日期 probe 的 C++ 源码和 CMake
构建文件。安装、版本扫描、画像持久化、候选验证和恢复原版已经统一迁移到
`manager\`，不再维护重复的 PowerShell 安装与卸载脚本。

## 运行方式

在项目根目录双击：

```text
play-hoi4-real-calendar.bat
```

常用命令：

```text
play-hoi4-real-calendar.bat status
play-hoi4-real-calendar.bat scan
play-hoi4-real-calendar.bat verify
play-hoi4-real-calendar.bat restore
```

`restore` 也可以直接通过根目录的 `switch-to-vanilla.bat` 调用。

## 运行时画像

探针启动时读取：

```text
<HOI4>\.hoirc\active_profile.ini
```

画像包含 PE 指纹、`CHourlyTick` RVA、补丁长度与入口机器码、日/月 getter
RVA 与签名，以及日期结构偏移。没有外部画像时使用 C++ 编译的默认画像。

- `verified`：允许启用 getter Hook 与实验性闰日写入。
- `candidate`：只安装只读 `CHourlyTick` Hook，强制禁止日期写入。

## 手动开发构建

通常不需要手动执行；根目录启动器会在源码更新或 DLL 缺失时自动调用
CMake。需要单独构建时：

```powershell
cd "<项目目录>\runtime_probe"
cmake --fresh -S . -B build -G Ninja
cmake --build build
```

产物为：

```text
build\version.dll
build\hoi4_real_calendar_probe.dll
```

管理器会把它们安装为游戏根目录的 `version.dll` 和
`plugins\hoi4_real_calendar_probe.dll`。日志位于：

```text
<HOI4>\hoi4_real_calendar_probe.log
```

## 安全限制

探针不会修改 `hoi4.exe`。它只在游戏进程内存中验证并替换已经由画像确认的
函数入口。函数签名、PE 指纹或日期偏移无法确认时，运行路径会失败关闭。
闰日模式仍是实验功能，存档恢复、所有内联日期路径、联机、铁人和成就兼容
不在当前保证范围内。
