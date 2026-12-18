# HOIRC 离线版本画像管理器

`hoirc_manager` 是一个不访问网络的本地控制台程序。它根据当前
`hoi4.exe` 的 PE 结构和机器码特征生成版本画像，并让运行期探针从
`.hoirc\active_profile.ini` 读取当前画像，因此热修复不再需要每次都修改
C++ 常量。

## 快速使用

双击项目根目录的 `play-hoi4-real-calendar.bat`。

典型流程：

1. 计算 `hoi4.exe` 的 SHA-256。
2. 查找仓库 `profiles\` 和本机
   `%LOCALAPPDATA%\HOIRC\profiles\` 中的已持久化画像。
3. 已知且通过机器码校验的 `verified` 画像直接安装并启动。
4. 未知版本在本地扫描 PE、`.pdata`、字符串引用和机器码签名，生成
   `candidate` 画像。
5. `candidate` 只以只读方式加载 `CHourlyTick` Hook，绝不开启闰日写入。
6. 管理器等待游戏退出后分析 probe 日志；至少 24 个样本、连续 raw
   小时、至少一次跨日且无违规时，自动提升为 `verified`。

同一个 bat 也接受管理器子命令：

```text
play-hoi4-real-calendar.bat status
play-hoi4-real-calendar.bat scan
play-hoi4-real-calendar.bat verify
play-hoi4-real-calendar.bat restore
```

## 命令行

```text
hoirc_manager manage  [--game PATH] [--no-launch] [--force]
hoirc_manager install [--game PATH] [--force]
hoirc_manager status  [--game PATH]
hoirc_manager scan    [--game PATH] [--exe PATH]
hoirc_manager verify  [--game PATH]
hoirc_manager restore [--game PATH]
```

开发与离线测试参数：

```text
--repo PATH       指定项目目录
--store PATH      指定本地画像目录
--quickstart      使用 `-quickstart -start_tag=GER -hands_off` 测试开局
--no-launch       只安装，不启动游戏
```

## 本地数据

- 仓库内置画像：`profiles\<sha256>.json`
- 本机自动发现画像：
  `%LOCALAPPDATA%\HOIRC\profiles\<sha256>.json`
- 运行时读取画像：`<HOI4>\.hoirc\active_profile.ini`
- 安装清单：`<HOI4>\.hoirc\install.json`

推理结果不联网上传。`candidate` 与 `verified` 状态都直接保存在本地。

## 安全边界

扫描器当前能自动处理：

- 版本、PE 校验和、文件哈希变化；
- 函数 RVA 平移，但入口特征仍匹配；
- 日/月 getter 的签名可以唯一定位且仍由 `CHourlyTick` 调用；
- 日期对象基址可以从 getter 调用序列推导。

如果编译器大幅改写函数序言、getter 被内联或唯一签名消失，管理器会报错
并拒绝生成可安装画像。它不会猜测未知机器码，也不会给候选画像开放写权限。
