# 编译与打包

[项目首页](../README.md) · [Wiki 首页](Home.md)

构建在 Linux 或 WSL 中完成。详细环境步骤见 [编译环境搭建-WSL](../docs/编译环境搭建-WSL.md)。

## 准备环境

所需组件：Git、Make、Python 3、ARM GNU 工具链，以及 Python 2.7（MiCO SDK 使用）。将工具链 `bin` 加入 `PATH`，并用 `GCC_BIN` 指定绝对路径；把 Python 2.7 链接到 `tools/py27/bin/python`。

```bash
./setup.sh
```

`setup.sh` 准备固定版本的 MiCO SDK、应用兼容补丁和工具链接。首次检出 SDK 需要网络。

## 生成内核

内核只需生成一次：

```bash
./tools/extract_kernel.sh /path/to/compatible-base-firmware.bin
```

脚本校验基础内核并生成 `kernel/A1_kernel_wpa2.bin`。来源与校验说明见 [内核说明](../kernel/README.md)。

## 编译

```bash
./build.sh a1 release_log standard dht11
```

参数含义：

| 位置 | 可选值 | 说明 |
| --- | --- | --- |
| 1 | `a1` | 应用名 |
| 2 | `release` / `release_log` / `debug` | 构建类型；`release_log` 保留串口日志 |
| 3 | `standard` / `firefly` | 网页配色；默认 `standard` |
| 4 | `dht11` / `no-dht11` | 温湿度采样；默认 `dht11` |

成功时日志出现 `Build complete`，`dist/` 生成 `FX_A1_v<版本>[-firefly][-no-dht11].bin`。`build.sh` 在内核存在时会自动调用 `pack.sh` 完成打包，此时生成的 `.bin` 尚未应用 P‑256 补丁。

## 生成 P‑256 补丁镜像

发布目录中的 `.bin` 已包含巴法 P‑256 补丁。本地构建时，从 `.bin` 另存带补丁的 `.ota.bin`，输出文件不能已存在：

```bash
python3 tools/patch_a1_bemfa_p256.py dist/FX_A1_v2.1.bin dist/FX_A1_v2.1.ota.bin
```

对应 `firefly` / `no-dht11` 构建请在文件名中保留相同后缀。

## 网页源文件

网页源码位于 `a1/web/ui/`，Windows 本地预览与导出见 [网页维护说明](../tools/web-preview/README.md)。修改界面后需同时检查两套配色与浅色 / 深色表现。
