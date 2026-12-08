# 烧录与升级

[项目首页](../README.md) · [Wiki 首页](Home.md)

常规更新优先用网页 OTA；首次刷写、设备无法进入网页或 OTA 失败时，可用 ST-Link 或 J-Link。Windows 驱动安装、接线和探测步骤见[刷机教程](刷机教程.md)。

## 网页 OTA

适用于设备能正常启动并打开控制页的情况。[V2.1 发布目录](../releases/V2.1/README.md) 中的 `.bin` 已包含巴法 P‑256 补丁，可直接用于网页 OTA；本地构建产生的 `.ota.bin` 也可使用。选择与传感器和网页配色一致的文件。

1. 确保电脑或手机与 A1 在同一局域网，用当前 IP 打开控制页。
2. 进入「设置 → 固件升级」，选择对应的 `.bin` 或 `.ota.bin`，点击「上传固件」并确认。
3. 保持供电，等待设备确认接收并自动重启。上传进度只是传输进度。
4. 看到「设备已重启」后刷新页面，在设置页核对目标版本。若原 IP 打不开，到路由器查看新地址。

中断或未完整接收时刷新后重新上传；设备无法打开网页则改用 ST-Link。

## ST-Link 准备

- Windows 工具在仓库的 `tools/STLINK烧录/`，J-Link 工具在 `tools/JLINK烧录/`，两者都自带 OpenOCD，无需另行安装。
- Linux / WSL 的 `flash_stlink.sh` 使用仓库根目录的 `STLINK烧录/` 资产，还需系统 OpenOCD。
- 拔掉市电后再接线，使用设备要求的安全低压供电，连接 **GND、SWDIO、SWCLK、VTref**。VTref 仅用于电平检测，不能当供电输出。核对引脚定义后再上电。

## Linux / WSL

WSL 2 先在 Windows 终端：

```bash
usbipd list
usbipd attach --wsl --busid <BUSID>
```

在 WSL 中 `lsusb` 确认识别后，从仓库根目录执行：

```bash
./flash_stlink.sh --probe
./flash_stlink.sh releases/V2.1/FX_A1_v2.1-no-dht11.bin
```

探测应识别到 SWD 目标；烧录检查脚本退出状态与日志写入结果。

## Windows

PowerShell 中：

```powershell
Set-Location .\tools\STLINK烧录
.\flash_bin.bat ..\..\releases\V2.1\FX_A1_v2.1-no-dht11.bin
```

检查 `log_kernel.txt` 中的 `Result: OK`。烧完关闭低压电源、拔掉 SWD 线，再正常上电并核对网页版本与配网状态。

## 完整恢复

`--full` 会写入 boot、内核和 ATE 三个分区，仅在确认需要且已有匹配的 `all.bin` 时使用：

```bash
./flash_stlink.sh --full /path/to/all.bin
```
