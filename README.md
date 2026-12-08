# 悟净 A1 空气净化器固件

## 项目介绍

悟净 A1 是为斐讯 A1 空气净化器（MK3080B）开发的第三方固件，基于 fx-a1-fw 继续开发。控制页直接运行在净化器上。设备连入家庭 Wi-Fi 后，用同一局域网里的手机或电脑打开设备 IP，就能控制净化器，无需安装专用 App。

网页可以调节风速、设置定时开关和夜灯时段，也能按运行时间估算滤芯剩余寿命。需要智能联动时，可以接入 Home Assistant 做自动化，或通过巴法云用小爱同学语音控制。

**[下载 V2.1 默认固件](releases/V2.1/FX_A1_v2.1-no-dht11.bin)** · [首次刷机教程](wiki/刷机教程.md) · [Wiki 首页](wiki/Home.md)

首次刷写和后续网页 OTA 均使用上方同一个文件。下载后可对照 [SHA256SUMS](releases/V2.1/SHA256SUMS) 校验。

![悟净 A1 桌面控制页](wiki/assets/home-desktop.png)

## 刷机与使用

- **首次刷机或控制页无法打开**　Windows 用户按[刷机教程](wiki/刷机教程.md)使用 ST-Link 或 J-Link 安装驱动、探测主板并写入固件。Linux / WSL 用户参见[烧录与升级](wiki/Flash.md)。
- **已有可用的 OTA 控制页**　在「设置 → 固件升级」上传上方下载的默认固件。保持供电，等设备自动重启后刷新页面，核对版本。详见[网页 OTA](wiki/Flash.md#网页-ota)。
- **首次配网**　连接设备的 `A1_` 开头的热点，在浏览器打开 `http://192.168.4.1/`，选择家中的 2.4 GHz Wi-Fi。支持**WPA2-PSK (AES)** 或 **WPA2/WPA3 混合模式**。连上后，在路由器中查看设备 IP，用该地址打开控制页。面板按键和智能联动设置见[使用与配网](wiki/Usage.md)。

## 开发与维护

固件可在 Linux 或 WSL 下从源码构建。本地构建先生成 `.bin`，再用补丁脚本生成带巴法 P‑256 补丁的 `.ota.bin`。完整命令见[编译与打包](wiki/Build.md)。

| 入口 | 内容 |
| --- | --- |
| [固件源码](a1/) | 设备控制、硬件驱动、网络通信和网页服务 |
| [网页维护说明](tools/web-preview/README.md) | 本地预览、修改与导出控制页 |
| [功能与界面](wiki/Features.md) | 手机与桌面截图、定时、氛围灯及设置页 |
| [故障排查](wiki/Troubleshooting.md) | 编译、烧录、配网与设备连接问题 |

## 致谢

感谢以下项目的作者和维护者为斐讯 A1 固件开发提供的代码、固件和技术资料。

| 项目 | 仓库地址 | 在本项目中的作用 | 上游许可说明 |
| --- | --- | --- | --- |
| fx-a1-fw | [doubleloves/fx-a1-fw](https://github.com/doubleloves/fx-a1-fw) | 本项目的上游固件工程 | 仓库未附 `LICENSE` 文件。其 README 写明“应用层源码可视为 MIT”。 |
| zA1 | [a2633063/zA1](https://github.com/a2633063/zA1) | 斐讯 A1 早期第三方固件。本项目从其 v0.3.1 公开发布的固件镜像中提取前 `0x75000` 字节作为基础内核。 | 仓库未附 `LICENSE` 文件。仓库描述注明“源码不开源，只提供 release 和讨论”。 |
| MiCO SDK | [MXCHIP/mico-os](https://github.com/MXCHIP/mico-os) | 提供固件运行环境 | 仓库无统一许可文件，各组件适用各自条款。FreeRTOS（MIT）、lwIP（BSD-3-Clause）、mbedTLS（Apache-2.0）、hostap 的 base64 实现（GPL-2.0 或 BSD 双许可）、Microchip ASF（Apache-2.0）。 |
| esphome-phicomm-m1 | [gitercn/esphome-phicomm-m1](https://github.com/gitercn/esphome-phicomm-m1) | RTL8710B 内存优化和通信协议的技术参考 | GPL-3.0 |
