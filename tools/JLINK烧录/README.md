# J-Link 刷机工具（斐讯 A1 / EMW3080B）

> 完整步骤见 [`wiki/刷机教程.md`](../../wiki/刷机教程.md) 第 6 章。这里只放工具和速查。

## 一次性准备

1. 双击 `check_env.bat` 自检：应看到 `OpenOCD 0.9.0` 的版本号，且 `libusb-1.0.dll` / `libhidapi-0.dll` 都在。
2. 插上 J-Link，双击 `install_driver.bat`（会自提权），在 SEGGER 界面里一路下一步装 **V4.96**。
   - 作用是把 J-Link 注册成 **WinUSB 设备**，`libusb` 才能打开它。
   - **不需要 `JLinkARM.dll`**：这个 OpenOCD 0.9 走 libusb 直连（已核对导入表，无此依赖）。
   - 不要装 SEGGER 最新版（会检测克隆 J-Link 并停用）。
3. 设备管理器出现 `J-Link driver`（通用串行总线设备，无感叹号）即可。
   - 若仍是 `Unknown`／黄色感叹号：`Jlink driver\zadig.exe` → Options → List All Devices → 选 J-Link → 目标 `WinUSB` → Replace Driver。**这会覆盖 SEGGER 驱动，J-Flash/Keil 会认不到探针，恢复方法是重装 V4.96。**

## 接线（20 针，与 ST-Link 相同）

| J-Link | 信号 | A1 主板 |
|---|---|---|
| 1 | VTref | 3V3 |
| 4 / 6 / 8 / 10 | GND | GND |
| 7 | SWDIO | SWDIO |
| 9 | SWCLK | SWCLK |

断电接线，接好再上电。

## 两条命令

```bat
probe.bat                              :: 只读探测，看到 Cortex-M4 才继续
flash_bin.bat ..\..\releases\V2.1\FX_A1_v2.1.bin  :: 刷内核分区，等 39 个 Result: OK
```

也可以把 `.bin` 直接拖到 `flash_bin.bat` 上。

## 成功判据

- `Result: OK` 约 **39** 个；
- 没有 `Error` / `fail` / `timeout`；
- 断电、拔 SWD 线、重新上电。

## ⚠️ 不要做的事

- **不要**运行原厂包里的 `再运行烧录.bat`：它一次写 bootloader + 内核 + ATE，会覆盖 RF 校准。
- **不要**把 `zA1@MK3080B@moc.all.bin`（1.06MB）当内核包刷。这里只接受约 600KB 的 `.bin`。
- 刷完必须拔掉 SWD 线再上电，否则停在调试态。

## 目录

```
JLINK烧录\
├── check_env.bat        环境自检（只读）
├── install_driver.bat   装驱动 / 重扫 / 查状态（自提权）
├── probe.bat            只读探测
├── flash_bin.bat        刷分区 2（主脚本）
├── sflash_write.tcl     Flash 写入脚本
├── firmware\            ota.bin 临时目录（自动创建）
├── openocd\win32\       OpenOCD 0.9 + libusb-1.0 / libhidapi-0
├── openocd\scripts\     jlink_swd.cfg / MX1290.cfg
└── Jlink driver\        V4.96 安装包 + zadig 兜底
```

## 新电脑要装什么

| 项目 | 要装吗 |
|---|---|
| OpenOCD | ❌ 已打包，绿色便携（实测空目录 + 干净 PATH 可直接运行） |
| libusb / libhidapi | ❌ 已随包，**必须整个文件夹一起拷** |
| UCRT | ❌ Win10 1607+/Win11 自带；Win7/8.1 需 KB2999226 |
| Python / Java / VC++ 运行库 / Keil | ❌ 都不需要 |
| J-Link 驱动 | ✅ 唯一需要装的，双击 `install_driver.bat` |

⚠️ 别放在网络共享路径（`\\NAS\...`）里运行，`cmd` 无法把 UNC 路径当工作目录，`cd /d "%~dp0"` 会失败。
