# 方案 A：用 ST-Link 给斐讯 A1 (EMW3080B / RTL8710B) 刷固件

**✅ 无需更换驱动、无需 Zadig。你 Keil 用的 ST 原厂驱动原样保留即可。**

> **前提澄清**：这条说的是「**不用换**驱动」，不是「不用装」驱动。ST-Link 是 USB 设备，机器上必须先有 ST 的 WinUSB 驱动（`stlink_dbg_winusb.inf`，来自 `STSW-LINK009` 或 Keil / CubeProgrammer 自带）。本机当初之所以能直接用，是因为你之前装 Keil 时已经把驱动装好了。**全新电脑请先装驱动**，见 [`wiki/刷机教程.md`](../../wiki/刷机教程.md) 第 5.1 节；离线可用本目录 `driver_backup/`。

2026-12-01 在本机实测：
```
Info : STLINK V2J46S7 (API v2) VID:PID 0483:3748
Info : Target voltage: 3.14V
Info : SWD DPIDR 0x1ba01477
Info : processor detected
Info : Examination succeed
```
**ST-Link 本体在原厂驱动（`oem109.inf` / stlink_dbg_winusb.inf）下被 OpenOCD 0.12 直接识别成功——不需要 Zadig、不需要换驱动。**

⚠️ **当前状态（2026-12-01）：ST-Link 上接的还是你平时调试的 STM32F1 板，尚未换到 A1。**
所以之前探测读到 `DPIDR 0x1ba01477 / Cortex-M3`，这是 STM32F1 的特征，属于正常现象。
**下一步：把 ST-Link 从 STM32 板上拔下来，接到 A1 主板，然后重新跑 `probe.bat`。**
判断标准：DPIDR/内核信息应与 STM32 不同（不再是 `0x1ba01477`）即为 A1；把 `probe.bat` 的完整输出发出来确认后再烧录。
（STM32 的 RAM 在 `0x20000000`，而 A1 烧录器 `flash_prog.elf` 要加载在 `0x10005000`——拿 STM32 板跑烧录会报 `Failed to write memory at 0x100067c4`，属正常现象，不是工具坏了。）

---

## 为什么不用换驱动

A1 的主控是 EMW3080B（RTL8710B，Cortex-M4/M3 内核），不是 STM32，所以 Keil / ST-Link Utility 不会认识它。
但新版 OpenOCD 的 **st-link dapdirect** 驱动走标准 ARM SWD，不挑芯片厂商，而且能穿透 ST 原厂 WinUSB 驱动。
旧版 OpenOCD 0.9（项目原 `3080_JLINK烧录` 包里那个）用的是 HLA 模式且没编进 stlink 支持，才需要 Zadig 换驱动——**这套新工具不用**。

> `driver_backup/` 里放了一份原厂驱动的完整备份（`stlink_dbg_winusb.inf` + 签名 `.cat` + amd64 coinstaller）。两个用途：① 保险/恢复；② **在新电脑上没网时，可以直接用它给 ST-Link 装驱动**（设备管理器 → 更新驱动 → 浏览到该目录）。

---

## 第 1 步：接线（断电操作）

A1 主板上的 6 针调试座，丝印如下（同 zA1 wiki 的 J-Link 接法）：

| ST-Link 20pin | 信号 | 接 A1 主板 |
|---|---|---|
| 1 | VTref（电平检测，**不供电**） | 3.3V |
| 4 / 6 / 8 / 10… | GND | GND |
| 7 | SWDIO | SWDIO |
| 9 | SWCLK | SWCLK |
| 15 | NRST（可选） | 不接也行（配置用软件复位） |

EMW3080B 芯片侧对应：SWCLK=1/3 脚，SWDIO=2/4 脚，VDD=16 脚，GND=17 脚。

⚠️ 安全：
- **不要接 220V 市电**；
- **必须装好滤芯或压住滤芯微动开关**，否则主板不上电；
- VTref 只作检测，**绝不能靠 ST-Link 给 A1 供电**；
- 临时接线容易接触不良，稳定起见建议焊接。

---

## 第 2 步：确认链路（可选但建议）

ST-Link 插电脑、A1 按上面接好并上电后，在本目录执行：

```
probe.bat
```

看到 `SWD DPIDR`、`processor detected`、`Examination succeed` 就说明链路 OK。
如果报 `Target voltage: 0V` 或找不到 ST-Link，先查接线/供电。

---

## 第 3 步：放固件并烧录

双击 `check_bins.bat` 判别你的 bin：

- **约 600KB（内核+应用打包 bin，如 `FX_A1_v1.2.bin`）** → 复制成 `firmware\ota.bin`，运行 `flash_kernel_ota.bat`
  （只写内核分区 ID3，等同于串口 `3 -id 3`，bootloader/ATE 不动，最安全）
- **约 1.06MB（1114112 字节，完整 `*.all.bin`）** → 复制成 `firmware\all.bin`，运行 `flash_full_all.bat`
  （分割后写 boot / ota / ate 三个分区）

脚本会自动打开日志 `log_kernel.txt` / `log_full.txt`，每段末尾出现：

```
****************** Result: OK
```

即为成功。

**2026-12-01 实测成功**：用 `zA1@MK3080B@moc.all.bin`（1077968 字节）走完整 three-partition 流程，boot(72KB) / ota(724KB) / ate(221KB) 全部 `Result: OK`，无错误，耗时约 30 秒。修正了 `sflash_write.tcl` 三处新版 Tcl 兼容问题（常量去括号、`expr` 表达式加大括号、`memread32` 返回值 `+ 0` 转整数），脚本现已可直接用。

---

## 第 4 步：收尾

1. 断电，拔掉 SWD 线；
2. 断开 19 脚 GND（如果之前接过）；
3. 正常上电，手机应能搜到 `A1_xxxx` 热点。

---

## 常见问题

| 现象 | 处理 |
|---|---|
| `No ST-Link found` / `open failed` | 换个 USB 口/数据线；确认 Keil 里 ST-Link 正常 |
| `Target voltage: 0V` | VTref 没接好，或 A1 没上电（滤芯开关） |
| 读不到 `SWD DPIDR` | 检查 SWDIO/SWCLK 是否接反/虚焊 |
| 连接超时 | 把 `openocd/scripts/target/MX1290/core_stlink.cfg` 里 `adapter speed 1000` 改成 `100` |
| `Result: Erase Failed` / `Verify after write failed` | 接线不稳或时钟太快；降低速度、焊接引线 |
| 写完不启动 | 确认写的是分区 2（ota/kernel）；接应用串口 24/25 脚 @115200 看日志 |

---

## 附：原厂驱动备份（本流程用不到，仅保险）

`driver_backup/` 是当前 Keil 正常使用的 ST 原厂驱动 `oem109.inf` 的完整导出：
```
stlink_dbg_winusb.inf
STLinkDbgWinUSB_x64.cat
amd64\WdfCoInstaller01009.dll
amd64\WinUSBCoInstaller2.dll
```

万一以后被别的工具（如旧版 OpenOCD + Zadig）改成了 libusbK，恢复方法：

1. 管理员身份打开 CMD：
   ```
   pnputil /add-driver "E:\DIY\feixun_A1\STLINK烧录\driver_backup\stlink_dbg_winusb.inf" /install
   ```
2. 设备管理器 → 该 ST-Link → 更新驱动 → 浏览计算机 → 从列表选
   `STMicroelectronics STLink dongle`（指向 `driver_backup` 目录）；
   或在 Zadig 里把驱动换回 WinUSB。
3. 更简单：重新运行 ST 官方驱动安装包（STSW-LINK009）覆盖安装。

---

## 目录说明

```
STLINK烧录/
├── openocd/                 xPack OpenOCD 0.12（含 st-link 驱动）
├── flash_prog.elf           原 J-Link 包里的 RAM 烧录器
├── sflash_write.tcl         SPI Flash 写脚本（expr 写法已适配新版 Tcl）
├── dd.exe                   分割 all.bin
├── check_env.bat            环境自检（只读：UCRT / 内置命令 / OpenOCD 能否启动 / 驱动状态）
├── install_driver.bat       一键安装/修复 ST-Link 驱动（自提权，纯 ASCII 提示）
├── probe.bat                链路探测（不改任何东西；失败时提示装驱动）
├── flash_bin.bat            一键刷分区 2（接受任意路径/拖拽）
├── flash_kernel_ota.bat     只刷内核分区（同上，老脚本）
├── flash_full_all.bat       刷完整 all.bin
├── flash_reset_config.bat   写坏 PARAMETER1 配置区 + 重刷免费固件（配网异常时用）
├── check_bins.bat           判别 bin 类型
├── driver_backup/           原厂驱动包（可用 install_driver.bat 安装）
└── firmware/                放 ota.bin / all.bin / param_zero.bin
```

> 所有 `.bat` 已统一为 **CRLF 行尾**。之前是 LF，`^` 续行会被 cmd 拆断，表现为 `'scripts' 不是内部或外部命令`；如自己新增脚本，务必用 CRLF。

### 新电脑的依赖情况（2026-12-08 实测）

| 依赖 | 谁提供 | 要装吗 |
|---|---|---|
| `openocd.exe` | 本目录 `openocd/bin` | ❌ 绿色便携。实测：只拷 `openocd.exe + libusb-1.0.dll + libftdi1.dll` 到空目录、`PATH` 仅剩 `System32` 运行 `--version` 正常输出 |
| `libusb-1.0.dll` / `libftdi1.dll` | 本目录 `openocd/bin` | ❌ 已附带；**必须整个文件夹一起拷** |
| `KERNEL32/USER32/WS2_32` | Windows | ❌ |
| UCRT `api-ms-win-crt-*` | Win10 1607+ / Win11 自带 | ❌ 仅 Win7/8.1 需 KB2999226 |
| VC++ 运行库 / Python / Java / Keil | — | ❌ 完全不需要 |
| ST-Link 驱动 | `install_driver.bat` 或 `STSW-LINK009` | ✅ 唯一需要装的 |

两条限制：**别只拷 `.bat`**（缺 `openocd\` 与 DLL 就跑不起来）；**别放网络共享路径**（`cmd` 无法把 UNC 当工作目录，`cd /d "%~dp0"` 会失败）。`openocd.exe` 是 32 位，在 64 位 Windows 上走 WoW64 正常。

---

## 附录：Flash 分区表与配置区擦除

分区表从 `flash_prog.elf` 的 `mico_partitions[]` 实测解析得出，**脚本分区号 = 表索引 + 1**：

| 脚本分区号 | 分区名 | 物理起始 | 长度 | 用途 |
|---|---|---|---|---|
| 1 | Bootloader | `0x000000` | 76K | 引导 |
| 2 | MiCO Kernel | `0x013000` | 724K | **内核+应用，`FX_A1_v1.2.bin` 写这里** |
| 3 | ATE | `0x0D0000` | 256K | RF 校准参数 |
| 4 | OTA Storage | `0x110000` | 724K | OTA 暂存 |
| 5 | User Application | `0x088000` | 256K | 备用应用区 |
| **6** | **PARAMETER1** | **`0x0C8000`** | **16K** | **WiFi 配置主分区** |
| **7** | **PARAMETER2** | **`0x0CC000`** | **16K** | **WiFi 配置备份分区** |

验证方式（只读）：`sflash_init` 后用 `program_sflash ... <分区号> 0x0 0x40`（`COMMAND_READ`）读回前 16 字节。实测分区 2 读回 `38313935...`（固件魔数 `81958711`）、分区 3 读回 zA1 的 ATE 头，与 `all.bin` 偏移一致。

### 为什么要擦配置区（结论已修正 2026-12-02）

刷 `FX_A1_v1.2.bin`（只写分区 2）**不会碰配置区**。此前刷过的 zA1 付费固件在配置区留下了 WiFi 配置与 `configured` 标记。

> ⚠️ **更正**：此前推测「SDK 会额外再起一次 STA、造成双 WiFi 抢射频」是**错的**。`mico_system_init.c:112` 那整段自动连 WiFi 逻辑被 `#if MICO_WLAN_CONNECTION_ENABLE` 包裹，而 `a1/mico_config.h:7` 明确 `#define MICO_WLAN_CONNECTION_ENABLE 0`，因此 `system_connect_wifi_fast()`（`system_misc.c:195`，`wifi_retry_interval=100`）**根本没有被编译进固件**。固件里 WiFi 只启动一次，即 `main.c:1824` 按 `cfg_ssid()` 选择 `wifi_start_sta()` / `wifi_start_softap()`。

真正的原因是「**原生 SoftAP** vs **STA 失败后回退出来的 SoftAP**」两条路径不同：

- 配置区残留旧 SSID → `cfg_ssid()` 非空 → 开机直接 `wifi_start_sta()`；STA 连不上旧路由，`a1_wifi_thread` 在约 47s（12s 首等 + 7×5s）后调用 `wifi_start_softap()`，**原地**把 Station 切成 Soft_AP；
- 这条回退路径的 **STA 重试定时器 / 射频 / DHCP Server** 状态没有复位：`micoWlanStart(Soft_AP)` 不会取消之前 `micoWlanStart(Station)` 的后台连接重试（`wifi_retry_interval=6000`，单位 ms），`WIFI_CONNECT_FAILED` 仍可能继续累计并周期性抢占射频；客户端连上后拿不到 `192.168.4.x` 的 IP（落到 `169.254.x.x`）→ 手机 / Windows 判定「无网络」自动断开，表现为「热点反复断链」；
- 擦掉配置区后 `cfg_ssid()` 为空 → 开机**原生** `wifi_start_softap()`（干净路径）→ 热点稳定常驻；`a1_wifi_thread` 中 `if (softap_mode) { miss = 0; continue; }` 也不会再干预，故「不连接时热点也一直存在」；
- 因此**只要再次保存 WiFi 配置且连接失败，就会回到那条不稳定的回退路径**，热点又开始「连上很快被断开」。热点本身其实一直存在，是**客户端侧被踢**，不是设备把 AP 关了。

`mico_system_para_storage.c` 用 **双备份 + CRC16**：主分区 CRC 失效时会 `para_copy(PARAMETER_1, PARAMETER_2)` 从备份恢复，只有两个分区都失效才 `try_old_para()` → 恢复默认配置（`configured=unConfigured`）。注意 `para_write()`（:168-218）会**同时写 P1 和 P2**，所以设备侧保存配置或调用 `/api/factory` 能覆盖 P2 残留，比 ST-Link 只擦 P1 更彻底。实测「保存配置后 40s 回退热点」已证明配置写入/读回成功，P2 残留不再是当前阻塞点。

### 2026-12-02 代码修复（需重新编译刷入分区 2）

实测 `/api/wifi/status` 的 `fails` 在**回退到 SoftAP 之后仍持续上涨**（20 → 73，约每 6~8 秒 +1），且目标 AP 能被扫描到。根因确认：`micoWlanStart(Soft_AP)` **不会停止** `StartNetwork()` 启动的后台重连机制。SDK 文档 `include/mico_wlan.h:571-572, 581-582` 明确写了只有 `micoWlanSuspend()` / `micoWlanSuspendStation()` 会 "stop the background retry mechanism"，而原 `a1_wifi_thread` 回退时只切模式、没有挂断 STA。

`fx-a1-fw/a1/main.c` 已改 4 处，2026-12-02 15:21 **已编译并刷入分区 2**（见下方「带日志固件刷入记录」）：

1. `a1_wifi_thread` 回退分支：先 `micoWlanSuspendStation()` + `mico_thread_msleep(300)`，再 `wifi_start_softap()`；
2. 新增全局 `wifi_last_err`，`wifi_fail_cb` 记录 `WIFI_CONNECT_FAILED` 的 `err`；
3. `/api/wifi/status` 增加 `lasterr`、`keylen` 两个诊断字段（原来 err 只打串口日志，看不到）；
4. 全局变量声明。

#### 带日志固件刷入记录（2026-12-02 15:21）

用户在自己的 WSL 终端完成编译 `./build.sh a1 release_log`，产物 `bin/FX_A1_v1.2log.bin`：

| 项 | 值 |
|---|---|
| 大小 / MD5 | 615920 字节 / `f93b62634a7aa2b02e83377761f4dd93` |
| 对比发行版 | `FX_A1_v1.2.bin` 597568 字节 / `6ff81a21589796bfa2fa7a97882797b5`，新版多 18KB 日志代码 |
| 链路探测 | STLINK V2J46S7、VTref 3.17V、`DPIDR 0x2ba01477` / Cortex-M4 → 确认为 A1 |
| 刷写 | `sflash_write_file firmware/ota.bin 2 0x0 MK3080B 0`（只写分区 2，不动配置区） |
| 结果 | 退出码 0、39 × `Result: OK`、零 `Error/Fail`，日志 `log_kernel_log.txt` |

**固件内容验证**（`grep -a` 二进制字符串）：新固件含 `lasterr`、`keylen`、`wifi connect FAILED`、`soft ap up`、`sta connect ssid`；发行版一个都没有 → 确认日志与 `/api/wifi/status` 修复确实编进去了，同一份源码的 `micoWlanSuspendStation()` 修复也在。

刷后操作：**拔掉 SWD 四线 → A1 断电再上电**，串口接 **24/25 脚 @ 115200** 捕获开机日志；保存 WiFi 后看 `wifi connect FAILED err=xxx`。`/api/wifi/status` 现在会多返回 `lasterr`、`keylen`。

#### 串口日志实测（2026-12-02 15:27）—— 修复确认生效

抓到的关键片段（`APP built time 15:12:10` = 新固件）：

```
sta connect ssid=1236 / init done, ssid='1236'     配置读回正常，P2 残留彻底排除
Wlan Connection Err 4 → wifi connect FAILED err=4 (cnt=1..8)
STA 连接失败, 先挂断 STA 再回退到热点配网
WIFI deinitialized → uAP established → soft ap up: A1_0000 @ 192.168.4.1
scan done, 20 ap / scan done, 18 ap                回退后扫描正常
（回退之后**再无一条 FAILED**）
第二次保存后重启：Wlan Connection Err -1 → cnt=1,2
```

**① `micoWlanSuspendStation()` 修复实测有效**：对比旧固件 `fails` 一路涨到 73，新固件回退打印 `WIFI deinitialized` 后 `fails` 停在 8（或 10）不再增长，且 `uAP established` 正常起来 → 后台 STA 重试已被挂断，射频不再被抢占，回退热点应当稳定。全程无 `Station up` / 无 DHCP = 一次都没连上过。

**② `err` 的来源**：`system_misc.c:48` 打印的是 `micoNotify_ConnectFailedHandler(OSStatus err)`，由 `mico_system_notification.c:234 join_fail()` 转发，最终挂在闭源 moc 内核回调 `platform/MCU/MX1290/moc/moc_api.h:492 void (*join_fail)(OSStatus err)`。**SDK 源码里没有这个错误码的枚举**（闭源内核自定义的小整数；`ChangeLog_43362.txt` 提到「join_fail 的错误值更准确」「减少返回错误代码 6 的概率」）。

| err | 含义 |
|---|---|
| `-1` | `kGeneralErr`（`mico_common.h:135`），通用失败，最常见是找不到 / 连不上目标 AP |
| `4` | 非标准 OSStatus（正数标准码只有 `kInProgressErr=1`），是内核自定义码；同类 Realtek/MXCHIP 平台该阶段码落在**认证 / 关联 / 四次握手失败**（密码错、加密方式不匹配、AP 拒绝），不是「扫不到」 |

同一 SSID `1236` 两次重启分别给 `4` 和 `-1` → **目标 AP 的状态在变**，高度指向手机热点侧（开关 / 加密协商），不是板子配置。

**③ 头号嫌疑：手机热点的 WPA3 / WPA2-WPA3 混合**。RTL8195A / RTL8710B 是 2.4G 单频老芯片，SDK 的 `SECURITY_TYPE_E`（`MicoWlan.h`）只到 `WPA2_MIXED`/`AUTO`，**不支持 WPA3**；`micoWlanStart()` 靠 `SECURITY_TYPE_AUTO` 从扫描结果推断加密，遇到混合模式容易选错 → 四次握手失败（典型 `err=4`）。

**④ 立刻可拿的判据**：`http://192.168.4.1/api/wifi/status` 现在有 `lasterr`、`keylen`。
- `keylen=0` 但热点有密码 → 配网页的 `pass` 没提交 / 没存上（`h_wifi_set:835` 按 `strlen(pass)` 写 `user_keyLength`);
- `keylen` 与实际密码位数一致仍连不上 → 加密方式 / AP 侧问题；
- `lasterr` 应与串口的 `4` / `-1` 一致。

**⑤ 一锤定音的对照实验（此前一直未做）**：手机热点设 **2.4GHz + 开放无密码 + 字母开头 SSID（如 `a1test`）**，用**另一台设备**连 A1 热点配网，开热点那台手机保持热点开启并待在 A1 旁边（同一台手机既开热点又连 A1 的 SoftAP 会被系统自动关掉个人热点，A1 重启时 AP 已消失 —— 这正是 `4`→`-1` 变化的最可能原因）。能连上 = 密码/加密问题，热点改回 **WPA2-PSK (AES)** 即可，**不用再改代码、不用再编译**；开放热点也连不上才需要改代码（用 `micoWlanStartAdv` 显式指定加密 / 检查 country code）。

> 串口里 `STA 杩炴帴澶辫触…` 是 UTF-8 中文被 GBK 解码的显示乱码，把串口工具编码改成 UTF-8 即可，不影响连接。

### 擦除方法与已知限制

- ✅ **分区 6 可写**：`sflash_write_file` 用 `COMMAND_WRITE_ERASE_IF_NEEDED|POST_WRITE_VERIFY` 写 16KB 全 `0xFF`（`param_blank.bin`），或用 `COMMAND_WRITE`(0x04) 写全 `0x00`（`param_zero.bin`）均可成功，写后读回确认为无效值。
- ❌ **分区 7 不可访问**：该 RAM 烧录器对分区号 7 一律返回 `Error during Read`；用分区 6 + 偏移 `0x4000` 越界写入会返回 `Error during Write`（`MicoFlashWrite` 的边界检查）。三份 `flash_prog.elf`（本目录 / SDK `board/MK3080B/` / 原 J-Link 包）md5 相同，无替代版本。
- ⚠️ 因此 `flash_reset_config.bat` **只能破坏主分区**。若 zA1 与免费固件的 `system_config_t` / `user_config_data_size` 不同，备份区 CRC 也会失配，从而触发恢复默认。
- ⚠️ **设备侧「长按 /api/factory」不可靠（2026-12-02 核对源码更正）**：`main.c:1546-1548` 长按 6 秒与 `h_factory`（:781）都只调 `mico_system_context_restore()`；该函数（`mico_system_para_storage.c:226-250`）只 `memset` 清 RAM 里的 `flashContentInRam`、置 `configured=unConfigured`，**既不写 flash（`internal_update_config`）也不重启**（对比 `MICORestoreMFG:266` 才写回），且注释明说 WLAN 配置不主动改。重启后 flash 中 CRC 仍有效的旧配置会被读回。想回干净配网态请用「关掉/改名当前 AP → 断电重启 → 47s 回退 SoftAP」，或 ST-Link 擦分区 6。

### 本次排障日志

| 文件 | 内容 |
|---|---|
| `log_reset_cfg.txt` | 首次擦配置区（分区 6 成功 / 分区 7 失败，脚本中断） |
| `log_param2.txt` | 分区 6 + 偏移 0x4000 越界尝试 |
| `log_param_zero.txt` | 纯写 `0x04` 破坏配置区（分区 6 成功） |
| `log_probe.txt` / `log_map.txt` | 只读回探，确认分区号映射与配置区状态 |
| `log_kernel_log.txt` | 2026-12-02 刷入 `FX_A1_v1.2log.bin`（release_log 带日志固件）到分区 2，39 × Result: OK |

### 根因确认：WPA3 / WPA2-WPA3 混合加密不兼容（15:32）

用户把手机热点安全性从默认（WPA3 / WPA2-WPA3 混合）改成 **「无」** 后，A1 **一次就连上**。结合此前日志（`err=4` × 8、`err=-1` × 2、能扫到 20/18 个 AP、`ssid` 读回正确），结论：

- **板子硬件、固件、配置链路、2.4GHz 射频全部正常**，唯一变量是 AP 的加密方式。
- RTL8195A / RTL8710B 是 2.4G 单频老芯片，SDK `SECURITY_TYPE_E` 只到 `WPA2_MIXED` / `AUTO`，`micoWlanStart()` 靠扫描结果推断加密，遇 WPA3 或混合模式协商失败 → 四次握手失败（`err=4`）。
- `err` 在 `4` 与 `-1` 之间变化，还叠加了「同一台手机既开热点又连 A1 SoftAP 配网时，系统自动关掉个人热点」，A1 重启后目标 AP 已消失。

> 待验证：手机热点改 **WPA2-PSK (AES)** 是否也能连上。若能，说明路由器只要设 WPA2-PSK (AES) 即可，不必开放网络。

### 从手机热点改连家里路由器

**前提**：路由器 2.4GHz 已启用、加密为 **WPA2-PSK (AES)**；避开 WPA3 / WPA2-WPA3 混合、避开双频合一（Smart Connect）。主 SSID 不方便改就开一个独立的 2.4GHz WPA2 访客 / IoT SSID 给 A1 用。

⚠️ **最容易踩的坑**：手机热点是「无」，`h_wifi_set:835` 记下 `user_keyLength=0`。改连路由器时**必须在密码框重新填入路由器密码**，否则 `keylen=0`，驱动仍按开放网络去连 WPA2 路由器 → 又会 `err=4`。

两条路径，都只是打开配网页，把 SSID 换成路由器名、填上密码、保存：

- **路径 A（不用找 IP，推荐）**：关掉手机热点或把热点改名 → A1 断电重启 → 开机试连旧 SSID 失败，约 47s 回退 `A1_xxxx` @ **192.168.4.1**（新版固件回退已修复，热点稳定）→ 浏览器进配网页填路由器 SSID + 密码 → 保存。
- **路径 B（保持当前连接直接改）**：A1 现在是 STA 模式、SoftAP 已关，但 `httpd` 开机就启动（`main.c:1481`），路由表与 WiFi 模式无关 → 找到 A1 在手机热点下拿到的 IP（串口日志的 DHCP 信息 / 手机热点已连接设备列表 / 局域网扫描）→ 浏览器访问 `http://<A1的IP>/` → 同样填路由器 SSID + 密码 → 保存。

成功判据：`/api/wifi/status` 返回 `connected=1`、`ip` 为路由器网段、`keylen` = 密码长度、`softap=0`；串口出现 `Station up`。

### 连上路由器后接 Home Assistant

`a1_mqtt_thread:450` 只在 `wifi_is_up()` 且 `mqtt_host` 非空时才连 broker —— **必须连上与飞牛 NAS 同网段的路由器**，MQTT 线程才会启动。配好后请求：

```
http://<A1的IP>/api/mqtt?host=<飞牛NAS的IP>&port=1883&user=root&pass=root
```

参数名见 `h_mqtt`（`main.c:1339-1345`）：`host` / `port` / `user` / `pass`。连上后 `mqtt_ha_discovery()` 会向 `homeassistant/#` 发 retain 自动发现报文，HA 的 MQTT 集成里就会出现设备（详见 `HA接入指南.md`）。
| `log_reflash.txt` | 免费固件重刷成功（597568 字节，全部 `Result: OK`） |

### 不改路由器：代码侧兼容 WPA3/WPA2 混合（15:36，待编译验证）

用户希望**不改路由器设置**（截图：安全模式 `WPA3/WPA2`，页面自带提示「遇到设备连接问题建议切回 WPA2/WPA」），改固件解决。

**可行性判断**：
- WPA3/WPA2 **过渡模式**按 802.11 标准允许 WPA2-PSK 客户端接入（同一 RSN IE 同时含 PSK 与 SAE AKM，`MFPC=1` / `MFPR=0`）。所以「显式钉死 WPA2」是修兼容性，不是给芯片加 WPA3。
- **纯 WPA3 (SAE) 做不到**：SAE / Dragonfly 握手在闭源 ROM 内核（`lib_api_p->micoWlanStartAdv`）里实现，`platform/MCU/MX1290/moc/moc_api.c:11` 只是转发；`SECURITY_TYPE_E` 最高只到 `WPA2_MIXED` / `AUTO`，无 SAE 项。这是硬件/固件代际限制，应用代码无法添加。
- SDK 已提供 `micoWlanStartAdv(network_InitTypeDef_adv_st*)`（`mico_wlan.h:489`），其 `ap_info.security`（`:343`）可显式指定加密；官方 `system_misc.c:180` 用的是 `SECURITY_TYPE_AUTO`。
- 链接无风险：`StartAdvNetwork` 与当前固件在用的 `StartNetwork` 同在 `moc_api.c:7-14` 定义。

**本轮改动（`fx-a1-fw/a1/main.c`，尚未编译）**：
1. `wifi_start_sta()` 由 `micoWlanStart()` 改为 `micoWlanStartAdv()`，`security` 显式钉死 `WPA2_MIXED`(6)，跳过 AUTO 对 RSN IE 的推断；开放网络（`keylen=0`）强制 `NONE`(0)。
2. 新增 `wifi_pick_security()`：读 SDK 自带字段 `micoSystemConfig.security`（`MiCO/system/system.h:108`），非法值 / `0` / `7` 时回退 WPA2_MIXED。**不改 `a1_config_t`、不触发配置版本迁移**。
3. `h_wifi_set` 新增可选 URL 参数 `sec=0..7`；配网页新增「安全模式」下拉（默认 `-1` = 自动）。
4. `/api/wifi/status` 新增 `sec`（存储值）与 `sec_used`（本次实际使用值）；开机串口打印 `sta connect ssid=... sec=N keylen=M`。
5. 新增全局 `wifi_sec_used`。SoftAP 仍用 `micoWlanStart()`（Adv 不支持建热点）。

**A/B 测试（一次编译可测多种加密）**：配网页选安全模式，或直接请求

```
http://192.168.4.1/api/wifi/set?ssid=<路由器名>&pass=<密码>&sec=<N>
```

`0`=开放 `2`=WPA/TKIP `3`=WPA/AES `4`=WPA2/TKIP `5`=WPA2/AES `6`=WPA2混合(默认) `7`=AUTO(旧行为) `-1`=自动。

**已知限制**：
- `mico_wlan.h:475-476`：Adv 快速连接失败会**回退到普通 scan+connect（AUTO）**，显式 security 可能被绕过；若仍失败，需在 `a1_wifi_thread` 检测到失败后重新 Adv 连接。
- `micoWlanStartAdv`「returns after the fast connection try」，比 `micoWlanStart` 的立即返回更阻塞；在 `main():1835` 调用可能让开机线程创建延后几秒。若出现开机变慢 / 反复重启，改成在一次性线程里调用。

**编译 / 刷写**：

```bash
cp /mnt/e/DIY/feixun_A1/fx-a1-fw/a1/main.c ~/za1-fw/a1/main.c   # 关键: WSL 里是改前的旧拷贝!
cd ~/za1-fw && ./build.sh a1 release_log
```

产物 `dist/FX_A1_v1.2.bin` 改名（如 `FX_A1_v1.2_wpa2.bin`）放到 `E:\DIY\feixun_A1\bin\`，覆盖 `STLINK烧录/firmware/ota.bin` 后刷**分区 2**。刷完**必须重新在配网页保存一次 WiFi**（让 `h_wifi_set` 写入 `security`），不要只重启。判据：串口 `sec=6`、`/api/wifi/status` 的 `sec_used=6`、`connected=1`。

---

## 2026-12-02 15:47 刷入 WPA2 兼容固件 `FX_A1_v1.2wan2.bin`

| 项 | 结果 |
|---|---|
| 链路探测 | STLINK V2J46S7、VTref 3.14~3.16V、`DPIDR 0x2ba01477` / Cortex-M4 → A1 |
| 固件 | `bin/FX_A1_v1.2wan2.bin`，**616656 字节**，md5 `ce9a8829b716347e7f5b900ed09e9543` |
| 写入 | `sflash_write_file firmware/ota.bin 2 0x0 MK3080B 0`（只写分区 2 / 设备 ID3） |
| 校验 | 退出码 0、**39 × Result: OK**、零 Error/Fail |
| 收尾 | `reset run` + `shutdown`，A1 已重启 |
| 产物验证 | bin 内含 `sec_used`×1、`sec=`×5；上一版 log 固件无 → WPA2 改动确实编进去了 |

日志：`log_wan2.txt`。⚠️ 刷后**必须在配网页重新保存一次 WiFi**（写入 `security`），不要只重启。

---

## 手动刷写（以后自己刷，可复用）

### 方式 A（推荐）：一键脚本 `flash_bin.bat`

接受任意 bin 路径，自动复制 + 刷分区 2 + 校验，不用每次手动覆盖 `firmware/ota.bin`：

```
cd /d E:\DIY\feixun_A1\STLINK烧录
flash_bin.bat E:\DIY\feixun_A1\bin\FX_A1_v1.2wan2.bin
```
（上面是 **CMD** 写法。）

⚠️ **在 PowerShell 里必须写 `.\`**，否则报 `无法将"flash_bin.bat"项识别为 cmdlet、函数、脚本文件或可运行程序的名称`
—— PowerShell 出于安全默认**不从当前位置加载命令**，即使文件就在当前目录：

```powershell
.\flash_bin.bat E:\DIY\feixun_A1\bin\FX_A1_v1.2wan2.bin
```
或 `cmd /c "flash_bin.bat E:\DIY\feixun_A1\bin\..."`。脚本末尾有 `pause`，跑完按任意键关窗口即可。

也可以**把 .bin 直接拖到 `flash_bin.bat` 图标上**（Explorer 拖放等价于传参）。脚本做四件事：检查文件 → `copy /Y` 成 `firmware\ota.bin` → OpenOCD 写分区 2 → 打印 `Result: OK` 计数（约 39）、错误行、日志末尾。日志落在 `log_kernel.txt`。

### 方式 B：旧脚本 `flash_kernel_ota.bat`

先把新 bin **复制并改名**成 `STLINK烧录\firmware\ota.bin`，再双击 `flash_kernel_ota.bat`。

### 方式 C：直接命令行（最透明）

```bat
cd /d E:\DIY\feixun_A1\STLINK烧录
copy /Y E:\DIY\feixun_A1\bin\XXX.bin firmware\ota.bin
openocd\bin\openocd.exe -s openocd/scripts ^
  -f openocd/scripts/interface/stlink.cfg ^
  -f openocd/scripts/target/MX1290/MX1290_stlink.cfg ^
  -f sflash_write.tcl ^
  -c "sflash_write_file firmware/ota.bin 2 0x0 MK3080B 0" ^
  -c "reset run" -c "shutdown"
```

**通用注意事项**
- 分区号固定 **2**（= 设备 ID3 内核+应用 @`0x13000` / `0xb5000`）。**别用 `flash_full_all.bat`**（那是三分区 `all.bin`）。
- 接线：VTref / GND / SWDIO / SWCLK（NRST 可不接）。刷完**拔掉 SWD 四线、断电再上电**，否则留在调试态。
- 判成功：约 39 个 `Result: OK`、无 `Error during Write/Read`、退出码 0。
- 配置区 PARAMETER1/2 不受影响，WiFi / MQTT / 定时设置全部保留。

---

## OTA 直接升级 —— 可以，而且用同一个 bin

**结论：能 OTA，不需要 ST-Link。** 网页「OTA 固件升级」上传的就是与 ST-Link 刷分区 2 **完全相同的格式**（内核 + 补到 `0x75000` + 应用 + 16 字节 MD5，即 `pack.sh` 产出的 `dist/FX_A1_v1.2.bin`，也就是 `bin/` 里这些 `FX_A1_v1.2*.bin`）。项目记录 §5 已核对过整条链路。

**操作**
1. 让 A1 可访问：已连路由器/手机热点（STA 拿到 IP），或连 `A1_xxxx` 热点 @ `192.168.4.1`。
2. 浏览器打开 `http://<A1的IP>/`，「OTA 固件升级」卡片 → 选择文件 → 选新版 `.bin` → 「上传并升级」。
3. 三段进度 `1/3 上传中` → `2/3 写入flash+校验+重启` → `3/3 显示新版本`。**期间别断电**。

**备用 API**
```
POST http://<A1的IP>/api/ota_upload      # body = 固件原始字节, Content-Type: application/octet-stream
GET  http://<A1的IP>/api/ota?url=http://<电脑IP>:8000/FX_A1_v1.2wan2.bin
```
URL 方式需先在电脑上起静态服务：`python3 -m http.server 8000 -d E:\DIY\feixun_A1\bin`（设备要能访问这台电脑）。

**原理（源码级）**
`h_ota_upload`（`main.c:1421`）写 `MICO_PARTITION_OTA_TEMP`（设备 ID5 @`0x110000`/`0xb5000`）并累计 CRC16 → `mico_ota_switch_to_new_fw(len, crc)`（`mico_system_para_storage.c:472`）在 PARAMETER1 写 bootTable `{type='A', start=OTA分区, length, crc}` → 软件重启 → bootloader `Update_for_OTA.c:122-125` 把 `'A'` 映射到 `MICO_PARTITION_APPLICATION`（设备 ID3）→ 校验 CRC 后整段拷回 → 完成。**ID3 正是脚本分区号 2，格式一致**（项目记录 §5 第 275 行）。

**限制与风险**
- 固件必须 **< 0xb5000 ≈ 741KB**。当前 616656 字节（602KB）✓；超限会被 `h_ota_upload` 拒绝（`err:"size"`）。
- 只接受 **Content-Length** 请求体（网页 XHR 满足），**不要 chunked**。
- 只更新 ID3，**bootloader / ATE / 配置区不动** → WiFi、MQTT、定时配置保留，**不用重新配网**（但想启用新版「安全模式」下拉，仍建议重新保存一次 WiFi 写入 `security`）。
- 失败 / 中途断电**不会变砖**：bootTable 只在完整接收后才写，重启仍跑旧固件；保底退回 ST-Link 刷分区 2。
- ⚠️ 项目记录 §5 标注 OTA **尚未在该板实机验证**，第一次建议串口（24/25 脚 @115200）盯 `OTA state=...`、`OTA up: OK ... crc=xxxx` 和 bootloader 搬运日志。
- ⚠️ **别用 OTA 刷 bootloader**（需 `type='B'`，出错变砖）。

---

## 2026-12-02 16:00 回归：`FX_A1_v1.2wan2.bin` 连上 WiFi 但网页进不去

**现象**：刷入 WPA2 兼容版（wan2）后 STA 能连上 WiFi，但浏览器访问设备 IP 打不开网页；上一版 `FX_A1_v1.2log.bin` 同样连上 WiFi 时网页正常。

**定位**：本轮 wan2 相对 log 版共改 5 处，其中**唯一碰到网络栈的只有 `wifi_start_sta()` 从 `micoWlanStart()` 换成 `micoWlanStartAdv()`**；配网页 HTML、`/api/wifi/status` 加字段、`h_wifi_set` 写 `security`、全局 `wifi_sec_used` 都碰不到 httpd 或 IP。

`include/mico_wlan.h:471-488` 明确写：

> "This function returns after the fast connection try" / **kWlanTimeoutErr: DHCP client timeout**

而 `micoWlanStart()`（`:444`）是 "returns immediately in station mode, and the connection will be executed in background"。Adv 在 `main()` 线程里**同步等待快速关联与 DHCP**，且闭源 ROM 内核对 `network_InitTypeDef_adv_st` 的处理与 `StartNetwork` 不同：SDK 官方 `system_connect_wifi_normal()`（`system_misc.c:173-193`）填了 `localIp / netMask / gateWay / dnsServer` 四个字段，wan2 版全部留空。加上 `a1_web_start()` 在 WLAN 之前启动，httpd 可能绑定到被 Adv 重建前的 netif → 连上后失联。

**修复（源码已改，需重新编译）**
1. `wifi_start_sta()` **默认恢复 `micoWlanStart()`**（已验证「连上 WiFi + 网页可用」的路径）。
2. `micoWlanStartAdv()` 降级为**显式实验路径**：仅当 `micoSystemConfig.security` 带 `A1_SEC_ADV_FLAG (0x10)` 且有密码时启用；Adv 分支照抄 SDK 补齐 4 个 IP 字段。
3. `h_wifi_set`：默认 `-1` 存 `A1_SEC_AUTO(7)`（旧行为）；只有显式选 `2..6` 才存 `0x10|sec`。⚠️ **此条已在 16:07 修正**：`wifi_use_adv()` 改为只看低 4 位，裸值 `2..6` 同样走 Adv，否则会丢掉刚验证的路由器连接能力，详见下一节。
4. `main():1929-1939`：**WLAN 先启动、再 `a1_web_start()`**，让 httpd 绑定到最终 netif。
5. `/api/wifi/status` 新增 `adv` 字段、缓冲区 320→384；串口打印 `sta connect ...(AUTO)` 或 `ADV ...(experimental)`；配网页下拉标注「实验」并加提示。

**立即可恢复（不用编译）**：`bin/FX_A1_v1.2log.bin` 就是上一版能进网页的固件，
```
flash_bin.bat E:\DIY\feixun_A1\bin\FX_A1_v1.2log.bin
```
⚠️ 代价：会失去 wan2 版刚连上的 WPA3/WPA2 混合路由器（log 版在混合模式下 `err=4`）。

**重新编译**（只同步 `a1/main.c`）：
```bash
cp /mnt/e/DIY/feixun_A1/fx-a1-fw/a1/main.c ~/za1-fw/a1/main.c
grep -n "wifi_use_adv\|A1_SEC_ADV_FLAG" ~/za1-fw/a1/main.c   # 应有输出
cd ~/za1-fw && ./build.sh a1 release_log
```
产物改名放进 `bin/`，用 `flash_bin.bat` 刷分区 2。⚠️ 本节第 2/3 条的「Adv 仅限 0x10 标记」结论已被 16:07 修正，编译前务必看下一节。

**判据（以 16:07 修正版为准）**
- `http://<A1的IP>/api/wifi/status` → `connected=1`、`ip` 非空、`adv=1`、`sec_used=6`；
- 串口 `got IP x.x.x.x` / `wifi connected ip=...`、`step: web start done`；
- 若 `ip` 为空或 `connected=0`，则是 DHCP 层问题，与本次改动无关，另查路由器 DHCP。

## 2026-12-02 16:07 方向修正：设备已在路由器上线，Adv 路径不能丢

**新证据**：路由器后台显示设备 **MiCO** 已上线 —— 2.4GHz、连「巡天 BE3600 Pro」、MAC `b0:f8:93:1e:f3:2`、**IP `192.168.5.57`**、已绑定、在线 2 分钟。即 `FX_A1_v1.2wan2.bin` 的 `micoWlanStartAdv() + WPA2_MIXED` **确实连上了 WPA3/WPA2 混合路由器并拿到 DHCP 地址**，兼容方案本身成功。

**16:00 修复的错误**：把默认改回 `micoWlanStart()`/AUTO、且只认 `0x10` 标记，会让刷修复版后设备掉回 `err=4` 连不上路由器 —— 等于把刚解决的问题又退回去。而且 wan2 版 `h_wifi_set` 写入的是**裸值 `security=6`（不带 0x10）**，新固件若只认标记，用户当前配置就会走兜底路径。

**源码已改（`fx-a1-fw/a1/main.c`，尚未编译）**
1. `wifi_use_adv()` / `wifi_pick_security()`：判据改为只看低 4 位，裸值 `2..6` 与 `0x10|sec` 都视为「显式 WPA/WPA2」→ 保留 Adv 连接能力；`7`/`0`/无密码仍走 `micoWlanStart()` 兜底。
2. **保留** `main():1929` 的「WLAN 先启动、`a1_web_start()` 后启动」——这是修网页的关键：wan2 版顺序相反（web 先、Adv 同步关联/DHCP 后），httpd 可能绑在重建前的 netif 上。Adv 返回后再起 web，两条路径都安全。
3. 注释/日志措辞同步更新（`(experimental)` → `(WPA2 fixed)` 等）。

**先做零成本验证（很可能不用重新编译）**：网页进不去也许只是**IP 换了**。之前 log 版连的是手机热点，现在路由器重新分配了 `192.168.5.57`。在你自己的终端（WorkBuddy 侧网络被沙箱拦截，探测结果不可信）执行：

```powershell
ipconfig | findstr /C:"IPv4"        # 本机应为 192.168.5.x（实测 192.168.5.31 / GW 192.168.5.1）
ping 192.168.5.57
curl.exe -s -m 6 http://192.168.5.57/api/wifi/status
```
浏览器直接开 **`http://192.168.5.57/`**，不要用旧 IP / `192.168.4.1`。
- 能开 → 只是 IP 变了，wan2 固件不用动，收工（HA/MQTT 也用这个 IP）。
- `ping` 通但 80 端口拒连 → httpd 没在最终 netif 上监听 → 用下面的修正版重编译。
- `ping` 也不通 → 查路由器 **AP/客户端隔离、访客网络、电脑是否连在另一个 mesh 节点/5GHz**；与固件无关。
- 串口（24/25 脚 @115200）看有无 `step: web start done`、`sta connect ADV ... (WPA2 fixed)`、`wifi connected ip=`。

**重新编译**（只同步 `a1/main.c`）：
```bash
cp /mnt/e/DIY/feixun_A1/fx-a1-fw/a1/main.c ~/za1-fw/a1/main.c
grep -n "WPA2 fixed\|wifi_use_adv" ~/za1-fw/a1/main.c
cd ~/za1-fw && ./build.sh a1 release_log
```
产物放进 `bin/`，`flash_bin.bat <新bin路径>` 刷分区 2。刷完判据：`connected=1`、`ip=192.168.5.57`、`adv=1`、`sec_used=6`，且网页可开。
**兜底**：若修正版仍打不开网页，先 `flash_bin.bat E:\DIY\feixun_A1\bin\FX_A1_v1.2log.bin` 回到能进网页的版本（代价：混合路由器又要改设置），或改用开放/WPA2 手机热点。

## 2026-12-02 16:27 刷入修正版 `FX_A1_v1.2wan22.bin`

| 项 | 值 |
|---|---|
| 固件 | `bin/FX_A1_v1.2wan22.bin`，**617312 字节**，md5 `a9ee3883b798dc1aaf32f4f27f66983e` |
| 二进制验证 | 含 `WPA2 fixed`、`step: web start done`、`httpd started`、`sta connect ADV`；**不含** `experimental` → 确为 16:07 修正版（Adv 保留 + web 后置） |
| 刷写 | `cp` 成 `firmware/ota.bin` → `sflash_write_file firmware/ota.bin 2 0x0 MK3080B 0` → `reset run` → `shutdown` |
| 结果 | **退出码 0、39 × `Result: OK`、零 Error/Fail**，日志 `log_wan22.txt` |

只写**分区 2**，配置区（SSID / 密码 / `security=6`）未动 → **不需要重新配网**。新判据看低 4 位，裸值 `6` 仍会走 Adv 连 WPA3/WPA2 混合路由器。

**上电后验证**：拔掉 SWD 四线 → A1 断电上电 → 等路由器后台设备重新上线（IP 可能仍是 `192.168.5.57`，以路由器实际分配为准）→ 浏览器开 `http://<新IP>/` 与 `/api/wifi/status`。
- 期望 `connected=1`、`ip` 非空、`adv=1`、`sec_used=6`，且网页可开；
- 串口（24/25 脚 @115200）应有 `sta connect ADV ... (WPA2 fixed)` → `step: web start done` → `wifi connected ip=...`；
- 若网页仍打不开但 `connected=1`，说明闭源驱动层限制，用 `flash_bin.bat E:\DIY\feixun_A1\bin\FX_A1_v1.2log.bin` 回滚。

## 2026-12-02 16:33 严重回归：wan22 反复重启（⚠️ 本版勿用）

**现象**：上电后设备**一直反复重启**，风机跟着「开一下→关一下」循环。

**判断**：这是**软件复位循环**，不是供电 brown-out。风机每次上电被 GPIO 默认驱动、`main()` 末尾 `cfg->power=0; a1_apply()` 才关，所以每轮重启就"开关"一次。wan22 相对 wan2 唯一的行为改动是 `main():1929` 把 `a1_web_start()` 挪到 WLAN **之后**；`micoWlanStartAdv()` 同步等待关联 + DHCP，main 线程卡住时 httpd、4 个业务线程、`cfg->power=0` 都没执行 → 疑似 watchdog 复位 → 开机又卡在 Adv → 死循环。wan2 版 web 先起、线程已存在，所以只丢网页、不重启。
**结论：「web 后置」与「Adv 同步阻塞」不能共存，此路不通，不要再编译这个组合。**

**回滚过程（已完成）**
- 第 1 次 `log_rollback_log.txt`：`Error: open failed`（OpenOCD 连 USB 都打不开）。
- 用户重连 ST-Link 后第 2 次 `log_rollback2.txt`：USB 通了（`STLINK V2J46S7`/3.16V/`DPIDR 0x2ba01477`），但 `Failed to write memory at 0xe000edf4` @ `sflash_init` 的 `load_image flash_prog.elf` → CPU 在复位循环里，`reset_config none` + 软件复位 `vectreset` 抓不住 halt。**两次都失败在写 flash 之前，flash 未被改动。**
- 复位循环有间隙、每次连接相位不同 → 连续重试，第 1 次即成功（`log_rb_try1.txt`）：`Cortex-M4 r0p1` 识别、**EXIT=0、39 × `Result: OK`、零 Error**，写入 615920 字节。稳定版 `FX_A1_v1.2log.bin`（md5 `f93b62634a7aa2b02e83377761f4dd93`）已刷入分区 2。

**处置顺序（1-4 已完成）**
1. 立刻给 A1 断电，停止重启循环；2. 关闭占用 ST-Link 的程序；3. 重插 ST-Link USB、接牢 SWD 四线；4. 刷回 `flash_bin.bat E:\DIY\feixun_A1\bin\FX_A1_v1.2log.bin` ✅
5. **待用户验证**：拔 SWD → 断电上电 → 应不再反复重启、风机不再开关循环。若回滚后**仍**重启 → 与固件无关，查硬件供电、滤芯/微动开关、220V 接触。

备选：`FX_A1_v1.2wan2.bin` 不重启、能连混合路由器，但网页打不开。

## 2026-12-02 17:35 刷入 `FX_A1_v1.2_wpa2_test.bin`

- 用户固件：`bin/FX_A1_v1.2_wpa2_test.bin`，**616256 字节**，md5 `1bbec4ef77550371df63bd223a5c0fb4`（17:28 生成）。
- 刷写：`cp` 成 `firmware/ota.bin`（md5 一致）→ `sflash_write_file firmware/ota.bin 2 0x0 MK3080B 0` + `reset run` + `shutdown`，**第 1 次即成功**：`STLINK V2J46S7` / 3.159V / `DPIDR 0x2ba01477` / `Cortex-M4 r0p1`、**EXIT=0、39 × `Result: OK`、零 Error/Fail**，日志 `log_wpa2_test.txt`。只写分区 2，配置区未动，不需重新配网。
- **版本特征**：二进制含 `step: web start begin` / `step: web start done` / `httpd started` / `sta connect ssid` / `lasterr` / `keylen` / `wifi connect FAILED` / `先挂断`，**不含** wan2/wan22 的 `WPA2 fixed` / `sta connect ADV` / `experimental` / `sec_used`。比 `FX_A1_v1.2log.bin` 大 336 字节 → 确有改动，但不是 wan22 那套 Adv 方案。
- **纠正旧误解**：`step: web start begin/done` 是**上游仓库 v1.2 原本就有的日志**（`git show HEAD:a1/main.c:1820/1822`，指 fx-a1-fw 项目自身的 release，不是斐讯原厂固件），不能用来判断 web 是否后置；判顺序要看串口里它与 `sta connect ssid` 的先后。
- **源码不同步**：本地 `fx-a1-fw/a1/main.c` 仍是 17:00 恢复的 A 组干净版（15+/4-，无 `micoWlanStartAdv` / `security` / `sec_used`），与这版固件不对应 → 改动应在 WSL `~/za1-fw/a1/main.c`，记得同步回本地备份，否则下次重编译会丢。
- **上电判据**：① 先看是否反复重启 / 风机开关循环（wan22 的「web 后置 + Adv 同步阻塞」组合），有则立刻断电回滚；② 串口看 `step: web start done` 与 `sta connect ssid` 的先后；③ 路由器查 IP → `http://<IP>/` 与 `/api/wifi/status`（期望 `connected=1` / `ip` 非空 / `lasterr=0`）。
- **兜底**：`.\flash_bin.bat E:\DIY\feixun_A1\bin\FX_A1_v1.2log.bin`（PowerShell 必须带 `.\`）。

## 2026-12-03 13:50 70 秒诊断脚本（本机抓不了 802.11 空口时的替代）

### 背景：本机为什么抓不了 GPT 要求的那种包
13:46 实测：无 Wireshark / tshark / dumpcap、无 Npcap 驱动；当前会话非管理员（`pktmon status` → 「无法与 PktMon 驱动程序通信。拒绝访问。」）；唯一无线网卡 `MERCURY Wireless N Adapter`（USB、Native WLAN 驱动、Disconnected）**不支持 monitor mode**，无法锁 2.4GHz 信道 4。本机网卡只能看到发给自己的 Ethernet II / IP 包，A1↔BE5100 的 802.11 管理帧 / EAPOL 四次握手在空口，收不到；`wlan.addr == ... && (wlan.fc.type == 0 || eapol)` 只对 radiotap 帧有效。GPT 指令里的「GDB 断点 / detach」也不成立——本项目一直用 ST-Link + OpenOCD 烧分区 2，没有 GDB 会话。

### 两个脚本（日志落在 `STLINK烧录/` 同目录）
| 脚本 | 作用 | 命令 |
|---|---|---|
| `capture_uart_70s.ps1` | **主**：串口 24/25 脚 @115200 抓 70 秒，**按字节保存**（UTF-8 中文不乱码），每行加时间戳 | `powershell -ExecutionPolicy Bypass -File capture_uart_70s.ps1 -Port COM3 -Seconds 70` |
| `poll_wifi_status_70s.ps1` | **辅**：每 ~1s 轮询 `/api/wifi/status`，记录可达性与 `lasterr/keylen/fails/evt` | `powershell -ExecutionPolicy Bypass -File poll_wifi_status_70s.ps1 -Seconds 70 -StaIp 192.168.5.57` |

产物：`uart_<时间戳>.log` / `wifi_status_<时间戳>.log`。
⚠️ **串口脚本必须显式给 `-Port`**：不传会列出端口后退出，不会误抓主板 COM1。当前 PnP 可见 `USB-SERIAL CH340 (COM3)`、`(COM5)`（Status=Unknown，说明没插好）；插上 USB-TTL 后在设备管理器确认哪个是 OK。`SerialPort.GetPortNames()` 只列已枚举的口，未插时可能只有 COM1。

### 关键事实：STA 阶段没有热点
A1 开机 `cfg_ssid()` 非空 → 直接 `wifi_start_sta()`，**0~65 秒不建 SoftAP**，失败后才回退 `A1_xxxx @192.168.4.1`。所以 HTTP 轮询在这段时间**必然全部超时**，空白就是 STA 尝试窗口，第一次恢复 200 = 回退时刻。**真正的连续时间线只能靠串口**；`wpa2_test` 固件带 `wifi connect FAILED err=`、`sta connect ssid=`、`WIFI deinitialized`、`uAP established` 等日志。

### 使用顺序
1. 接 USB-TTL：模块 **24/25 脚 @115200 8N1**（应用日志口，不是 9/10 脚 @921600 的 bootloader 口）。
2. 先跑 `capture_uart_70s.ps1`（先就绪、再让你重启 A1）。
3. 另开一个 PowerShell 跑 `poll_wifi_status_70s.ps1`；电脑 WLAN 连 `A1_xxxx` 热点才能访问 `192.168.4.1`，以太网保持不动以便同时探 `-StaIp`。
4. 看到 **NOW power-cycle A1** 提示后，A1 断电 2 秒再上电，让它自由跑，别暂停 CPU。
5. 70 秒后自动停，两份日志留在 `STLINK烧录/`。

### 判读
- `APP built time ...` 确认固件版本；`sta connect ssid=...` 确认配置读回正常。
- ~48 s「定向 WPA2-AES 重试」前后看 `wifi connect FAILED err=4` 的次数与时刻。
- ~65 s：`WIFI deinitialized` → `uAP established` → `soft ap up: A1_xxxx @ 192.168.4.1` = 回退完成；回退后**不应再出现** `wifi connect FAILED`（`micoWlanSuspendStation()` 修复生效）。
- 成功路径：`wifi connected ip=...` / `got IP`，`/api/wifi/status` 为 `connected=1`、`ip` 非空、`lasterr=0`。
- 应用日志看不到 EAPOL 内容（闭源驱动），只能看 `join_fail err`；要判断「混合模式在哪条报文后断开」仍需 monitor 模式空口抓包。

### 纯 WPA2 对照实验（零成本、最关键）
- **A（推荐）**：路由器后台临时把 2.4GHz 安全模式从 `WPA3/WPA2` 改成 **纯 WPA2-PSK/AES**，SSID、密码、信道都不变，测完改回。因为 SSID/密码没变，A1 **不用重新配网**、`keylen` 不变，直接断电重启即可。
- **B（完全不动路由器）**：手机开 2.4GHz 热点，SSID/密码设成和路由器**完全相同**、安全模式选 WPA2-Personal；临时关路由器 2.4GHz 或让手机更近。A1 同样不用改配置。
- **C**：路由器另开 IoT/访客 SSID 设纯 WPA2，A1 重新配网到它（最干净但要重新配网）。

判据：纯 WPA2 能连上 → 坐实 WPA3/WPA2 过渡模式兼容问题，与代码路径无关；纯 WPA2 仍 `err=4` → 不是加密问题，查密码、PMF/802.11w、MAC 过滤、路由器黑名单。

### 真要抓空口需要什么
支持 monitor mode 的 USB 网卡（RTL8812AU / MT7612U / AR9271）+ Linux（树莓派或虚拟机 USB 直通）：
```bash
sudo ip link set wlan0 down
sudo iw dev wlan0 set type monitor
sudo ip link set wlan0 up
sudo iw dev wlan0 set channel 4
sudo tcpdump -i wlan0 -s 0 -w a1_ch4.pcapng
tshark -r a1_ch4.pcapng -Y "wlan.addr == b0:f8:93:1e:f3:27 && (wlan.fc.type == 0 || eapol)"
```
WSL2 直通 USB 无线网卡需自编译内核驱动，不推荐；装 Wireshark + Npcap 需 UAC 管理员确认，且仍抓不到 802.11 握手。

## 2026-12-03 14:07 刷入 `FX_A1_v1.2_wifi_trace.bin`（成功）

- 固件：`bin/FX_A1_v1.2_wifi_trace.bin`，**617544 字节**，md5 `079aeaf311c150316d4b2fa21f3b7c41`（13:57 生成）。二进制含 `WIFI_TRACE`×2、`handshake`×11、`lasterr` / `keylen` / `sta connect ssid` / `step: web start begin·done` / `wifi connect FAILED` / `先挂断`；**无** `WPA2 fixed` / `sta connect ADV` / `sec_used` → 不是 wan2/wan22 的 Adv 方案，是带握手追踪日志的新版。
- **第一次失败（`log_wifi_trace.txt`，flash 未改动）**：连试 4 次均为 `Error: libusb_open() failed with LIBUSB_ERROR_NOT_SUPPORTED` → `Error: open failed` @ `sflash_init` 的 `init`（`sflash_write.tcl:123`），**EXIT=1、0 × `Result: OK`**，连 `Info : STLINK V2J46S7` 都没有。诊断：无占用进程（openocd/gdb/Keil/CubeProgrammer 全无）；PnP 三个 `STM32 STLink` 接口 **Status=Unknown**；但驱动绑定 `WinUSB` + `STMicroelectronics STLink dongle 2.0.0.0` 是对的 → 设备未就绪，非驱动损坏。`pnputil /scan-devices` 因非管理员拒绝访问。
- **处置与结果**：用户**重新插拔 ST-Link USB** 后立刻重刷，`log_wifi_trace2.txt` 第 1 次即成功：`STLINK V2J46S7` / 3.150V / `DPIDR 0x2ba01477` / `Cortex-M4 r0p1`、**EXIT=0、39 × `Result: OK`、零 Error/Fail**，写入 617544 字节。只写分区 2，配置区未动，**不用重新配网**。
- **经验**：`libusb` 打开失败属于 USB 物理层/枚举问题，**连续重试完全无效**（与 12-02「复位循环需抢 halt 窗口」不同）；同错连试 2 次以上就应转物理排查：重插 USB、换口、不过集线器、接牢 SWD 四线、关掉调试器。
- **上电验证**：拔掉 SWD 四线 → A1 断电再上电 → 用上一节的 `capture_uart_70s.ps1`（串口 24/25 脚 @115200，显式 `-Port COMx`）抓完整 70 秒，重点看 `WIFI_TRACE` / `handshake` 追踪行、~48s 定向重试、~65s 回退 `uAP established`、以及 `wifi connect FAILED err=`。另一窗口可跑 `poll_wifi_status_70s.ps1` 记状态快照。
- **兜底**：`.\flash_bin.bat E:\DIY\feixun_A1\bin\FX_A1_v1.2log.bin`（PowerShell 必须带 `.\`）。
