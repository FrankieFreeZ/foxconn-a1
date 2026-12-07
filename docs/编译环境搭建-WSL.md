# A1 固件编译环境搭建（Windows + WSL / Linux）

本项目在 Linux 或 WSL 中构建。首次准备依次完成系统工具、Python 2.7、ARM 工具链、MiCO SDK 和 WPA2 内核。后续日常编译从仓库根目录运行 `build.sh` 即可。

## 安装 WSL

已有 Linux 环境可从下一节开始。在 Windows 的管理员 PowerShell 中安装 Ubuntu WSL：

```powershell
wsl --install -d Ubuntu-22.04
wsl -l -v
```

如安装程序要求重启，重启后再打开 Ubuntu，并在首次启动时创建 Linux 用户。将仓库放在 WSL 家目录下的无空格路径，例如 `~/za1-fw`。直接在 `/mnt/c/` 等 Windows 挂载盘上编译可能较慢。

## 安装构建工具

在 Ubuntu 中安装常用工具：

```bash
sudo apt update
sudo apt install git curl build-essential gcc-multilib g++-multilib python3 perl patch
```

MiCO 构建工具还需要 Python 2.7。如果发行版没有相应软件包，使用已有的 Python 2.7 或单独的兼容环境。不要替换系统 Python 3。在仓库根目录把 Python 2.7 接到 SDK 使用的路径：

```bash
mkdir -p tools/py27/bin
ln -s /absolute/path/to/python2.7 tools/py27/bin/python
tools/py27/bin/python --version
```

最后一条应显示 `Python 2.7.x`。当前工作区验证使用 Python 2.7.15。如果这是已准备好的仓库，可直接运行版本检查并复用现有环境。

安装 ARM GNU 工具链并将其 `bin` 目录添加到 `PATH`。已使用过的版本是 xPack ARM GNU GCC 9.3.1-1.1。工具链安装在其他目录时，把下列路径换成实际路径：

```bash
export GCC_BIN="$HOME/tools/xpack-arm-none-eabi-gcc-9.3.1-1.1/bin"
export PATH="$GCC_BIN:$PATH"
arm-none-eabi-gcc --version
GCC_BIN="$GCC_BIN" ./setup.sh
```

`setup.sh` 会准备固定提交 `9b09de78164940ff3876d2053f8e7dd42ca2b8ba` 的 MiCO SDK、应用 `patches/` 里的兼容补丁并配置 MiCoder 工具链接。已有非 Git 形式的 `mico-os/` 时，脚本复用该目录并跳过 SDK 检出。首次克隆 SDK 需要网络。

配置后可从仓库根目录核对：

```bash
tools/py27/bin/python --version
"$GCC_BIN/arm-none-eabi-gcc" --version
test -f mico-os/makefiles/Makefile
```

## 生成内核与编译

从仓库根目录执行：

```bash
./tools/extract_kernel.sh /path/to/compatible-base-firmware.bin
./build.sh a1 release_log standard dht11
```

第一条命令只需在缺少 `kernel/A1_kernel_wpa2.bin` 时执行。基础镜像校验和补丁说明见 [发布内核](../kernel/README.md)。第二条命令生成带串口日志的标准网页、带 DHT11 的固件。可选择 `firefly` 和 `no-dht11`，也可用 `release` 构建默认无调试日志的版本。

成功时日志应出现 `Build complete`，随后打印 `dist/FX_A1_v<版本>.bin`。这个文件包含 WPA2 内核和应用。版本号取自 `a1/main.c`，选择 Firefly 或关闭 DHT11 时，文件名分别追加 `-firefly`、`-no-dht11`。

网页 OTA 使用经过 P‑256 打包的 `.ota.bin`。以标准版 V1.21 为例：

```bash
python3 tools/patch_a1_bemfa_p256.py dist/FX_A1_v1.21.bin dist/FX_A1_v1.21.ota.bin
```

输出路径须尚未被占用。ST-Link 与网页 OTA 操作见 [发布 README](../README.md)。

## 常见问题

| 现象 | 检查 |
| --- | --- |
| SDK 找不到 Python | 运行 `tools/py27/bin/python --version`，核对链接是否指向可运行的 Python 2.7。 |
| 找不到 ARM 编译器 | 检查 `GCC_BIN` 是否指向含 `arm-none-eabi-gcc` 的目录，并用该路径重跑 `setup.sh`。 |
| 只有中间产物，`dist/` 没有新文件 | 检查 `kernel/A1_kernel_wpa2.bin` 是否已生成。 |
| 串口没有应用日志 | 确认刷入的是 `release_log` 构建产物。 |
