# A1 空气净化器固件

适用于斐讯 A1 的 MK3080B 硬件。支持网页控制、Wi-Fi 热点配网、定时、滤芯估算、氛围灯，以及 Home Assistant 和小爱同学双 MQTT 连接。DHT11 温湿度采样可在编译时关闭。

## 编译固件

初次搭建环境可参考 [Windows + WSL 编译环境搭建](docs/编译环境搭建-WSL.md)。

在 Linux 或 WSL 中准备 Git、Make、Python 3、ARM GNU 工具链和 Python 2.7。将 ARM 工具链的 `bin` 加入 `PATH`，并用 `GCC_BIN` 指定其绝对路径。MiCO SDK 使用的 Python 2.7 需能通过 `tools/py27/bin/python` 启动。

```bash
./setup.sh
./tools/extract_kernel.sh /path/to/compatible-base-firmware.bin
./build.sh a1 release_log standard dht11
python3 tools/patch_a1_bemfa_p256.py dist/FX_A1_v1.21.bin dist/FX_A1_v1.21.ota.bin
```

`setup.sh` 获取固定版本 SDK 并设置工具链。内核生成只需一次，来源和校验见 [内核说明](kernel/README.md)。输出版本号来自 `a1/main.c`。P‑256 打包脚本要求输出文件名尚未存在。

- 第三个参数可选 `standard` 或 `firefly`，默认标准版。Firefly 只改变配色，固件只嵌入一套页面。
- 第四个参数可选 `dht11` 或 `no-dht11`，默认启用。关闭后会移除采样和网页温湿度显示。
- Firefly 和无传感器构建分别在文件名增加 `-firefly` 和 `-no-dht11`。生成对应 OTA 时沿用同样的后缀。

## 网页 OTA 升级

适用于 A1 能正常启动并打开当前控制页的情况。选择与硬件和网页配色对应的 **`FX_A1_v1.21*.ota.bin`**。带 `-no-dht11` 的版本适用于未接温湿度传感器的设备。

1. 让电脑或手机和 A1 在同一局域网，用当前设备 IP 打开控制页。
2. 打开「设置 → 固件升级」，选择对应的 `.ota.bin`，点击「上传固件」并确认。
3. 等设备确认接收并自动重启，期间保持供电。上传进度只是传输进度，看到「设备已重启」后再刷新页面。
4. 在设置页确认显示目标版本。如果原 IP 打不开，先在路由器查看新分配的地址。升级中断或设备未确认完整接收时，刷新后重新上传；设备无法打开网页时，使用下方的 ST-Link 流程。

## ST-Link 烧录

适用于首次刷写兼容固件、设备无法进入网页或 OTA 失败后的恢复。常规烧录只写**分区 2（内核和应用）**。推荐显式指定上面生成的 `.ota.bin`，这样 ST-Link 和网页 OTA 使用同一个含巴法 P‑256 补丁的镜像。普通 `.bin` 也可写入分区 2，但未经 P‑256 打包。

### 准备与接线

- 准备 ST-Link 和已验证的 A1 烧录资产。将 OpenOCD 配置、`flash_prog.elf` 与 `sflash_write.tcl` 放在项目根目录的 `STLINK烧录/` 下。Linux 或 WSL 还需要系统可执行的 OpenOCD。
- 拔掉 A1 市电后再接线。使用板卡对应的安全低压供电，连接 **GND、SWDIO、SWCLK、VTref**。VTref 是目标电平检测，不能当成板子供电输出。核对具体 ST-Link 和板卡标注再上电。

### Linux / WSL

在 WSL 2 下先在 Windows 终端运行 `usbipd list` 找到 ST-Link 的 BUSID，再执行 `usbipd attach --wsl --busid <BUSID>`，然后在 WSL 中用 `lsusb` 确认识别。

从固件仓库根目录执行：

```bash
./flash_stlink.sh --probe
./flash_stlink.sh dist/FX_A1_v1.21.ota.bin
```

探测时应识别到 SWD 目标，烧录时检查脚本是否成功退出以及日志中的写入结果。Firefly 或无传感器版请把命令里的文件名换成实际包名。

### Windows

使用已有的 Windows ST-Link 烧录资产，在 PowerShell 中执行：

```powershell
Set-Location .\STLINK烧录
.\flash_bin.bat ..\dist\FX_A1_v1.21.ota.bin
```

检查 `log_kernel.txt` 中是否有 `Result: OK`。烧完后关闭低压电源、拔掉 SWD 线，再让 A1 正常上电。打开网页核对版本和配网状态。

`--full` 会写入 boot、内核和 ATE 三个分区，仅在确认需要完整恢复、且已有匹配的 `all.bin` 时使用：

```bash
./flash_stlink.sh --full /path/to/all.bin
```

## 目录说明

| 目录 | 用途 |
| --- | --- |
| `a1/` | 固件应用，包含启动入口、MiCO 配置和编译清单。 |
| `a1/core/` | 设备配置、滤芯寿命和定时任务。 |
| `a1/hardware/` | 风机、触摸面板、灯环和可选 DHT11 的硬件驱动。 |
| `a1/network/` | Wi-Fi 配网、通用 MQTT 会话，以及独立的 HA 和巴法实现。 |
| `a1/web/` | 板端 HTTP 接口、OTA 写入和网页资源嵌入。 |
| `a1/web/ui/` | 控制页、配网页、主图和图标。`firefly/` 只存配色，两版共用网页结构与交互。 |
| `docs/` | 发布版的编译环境等维护文档。 |
| `kernel/` | 发布内核的生成说明和本地生成的 WPA2 内核。`kernel/patches/` 保存内核补丁源码。 |
| `patches/` | `setup.sh` 应用到 MiCO SDK 的兼容补丁。 |
| `tools/` | 内核生成、P‑256 OTA 打包和网页预览工具。`tools/web-preview/` 提供本地模拟、导入前预览和资源压缩。 |
| `mico-os/` | `setup.sh` 准备的本地第三方 SDK。 |
| `tools/py27/` | MiCO 构建所需的本地 Python 2.7 环境或链接。 |
| `build/`、`dist/` | 前者放编译中间文件，后者放打包固件和本地发布产物。 |
| `STLINK烧录/` | 自行准备的 ST-Link 烧录资产，可供 Windows 烧录和 Linux／WSL 脚本使用。 |
| `.cache/` | 本地下载缓存，例如基础固件或工具链安装包。 |

SDK、Python 环境、生成的内核和固件、烧录资产及缓存均由 Git 忽略。根目录的 `setup.sh`、`build.sh`、`pack.sh` 和 `flash_stlink.sh` 分别负责环境准备、编译、打包和 ST-Link 烧录。

## 使用

- 未配置 Wi-Fi 时，连接设备的 `A1_` 配网热点，在浏览器打开 `http://192.168.4.1/`。
- 短按面板 Wi-Fi 键循环切换灯效。长按约 5 秒清除 Wi-Fi 配置并进入配网。
- 网页设置中可分别启用 HA 和小爱。HA 填写局域网 Broker，小爱填写巴法私钥。巴法默认使用固件内置 CA。

网页源码在 `a1/web/ui/`，本地预览见 [网页维护说明](tools/web-preview/README.md)。
