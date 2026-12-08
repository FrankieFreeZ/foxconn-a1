# 故障排查

[项目首页](../README.md) · [Wiki 首页](Home.md)

| 现象 | 检查方向 |
| --- | --- |
| SDK 找不到 Python | `tools/py27/bin/python --version` 指向可运行的 Python 2.7 |
| 找不到 ARM 编译器 | `GCC_BIN` 指向含 `arm-none-eabi-gcc` 的目录，并用该路径重跑 `setup.sh` |
| `dist/` 没有新文件 | 确认 `kernel/A1_kernel_wpa2.bin` 已生成 |
| 串口没有应用日志 | 确认刷入的是 `release_log` 构建产物 |
| 网页 OTA 后原 IP 打不开 | 在路由器查看新分配的地址，再访问控制页 |
| OTA 中断或设备未确认接收 | 刷新后重新上传；设备无法开网页则改用 ST-Link |
| ST-Link 在 WSL 不可见 | Windows 执行 `usbipd list` 和 `usbipd attach --wsl --busid <BUSID>`，WSL 用 `lsusb` 确认 |
| 烧录日志没有 `Result: OK` | 检查接线（GND / SWDIO / SWCLK / VTref）、低压供电与 OpenOCD 配置 |
| 配网页扫描不到网络 | 仅支持 2.4 GHz；确认手机连着待配置网络并重新扫描 |
| 能扫描到 Wi-Fi 但连接失败 | 核对密码和路由器安全设置。支持**WPA2-PSK (AES)** 或 **WPA2/WPA3 混合模式** |
| HA 显示未连接 | 核对 Broker 地址与端口，确认设备与 Broker 网络可达 |
| 小爱同学显示未配置 | 核对巴法私钥；CA 默认使用固件内置证书 |
| 温湿度无读数或曲线断线 | 编译选项是否为 `dht11`；`stale` 表示旧值，`failed` 表示持续采样失败 |
| 滤芯寿命显示异常 | 更换滤芯后执行重置寿命，并核对额定寿命设置 |

如问题仍存在，附上构建命令、构建类型、固件文件名、设备版本和日志片段，便于复现。
