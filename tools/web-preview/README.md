# A1 网页重构与 Windows 预览

## 在 Windows 打开预览

1. 解压预览包。使用 Python 3.8 或更高版本，项目无需安装第三方包。
2. 双击 `start-preview.cmd`，在 Edge 或 Chrome 打开 [控制页](http://127.0.0.1:8765/) 或 [Wi-Fi 配网页](http://127.0.0.1:8765/setup.html)。
3. 用 Codex 打开解压后的目录，编辑 `ui/control.html` 和 `ui/setup.html`。保存后刷新浏览器即可看到修改，模拟数据会保留到预览程序退出。
4. 通过浏览器开发者工具切换手机宽度，测试按钮、滑块、预设档位、MQTT 保存、Wi-Fi 扫描及温湿度曲线。

在 PowerShell 中也可运行 `py -3 preview.py`。如需模拟传感器持续故障，使用 `py -3 preview.py --sensor stale`。另外支持 `--sensor pending` 和 `--sensor failed`。端口冲突时加 `--port 8766`。

预览服务只监听本机。它模拟设备接口和状态，真实的 Wi-Fi 登录、MQTT Broker、OTA 写入、硬件动作及重启均由回板测试。使用假的 Wi-Fi 和 MQTT 信息即可。

## 给 Windows 上的 Codex

> 重构 `ui/control.html` 和 `ui/setup.html` 的界面。保留现有功能和固件 API。用 `preview.py` 本地模拟，通过相对路径调用 API。交付两个 UTF-8 HTML 和本地主图 `purifier.webp`，CSS 和 JS 内联。验证手机和桌面宽度，以及固件返回缺测、离线或空数据时的表现。

- 两个页面都要能在无外网时工作。设备可能处于配网热点中，无法访问 CDN、外部字体或第三方服务。使用内联 CSS 和 JS，主图继续用同源 `/purifier.webp`，控制资源体积。
- 现有 HTML 里的元素 ID 被脚本引用。修改 ID 时同时修改脚本。控制台里应无 JS 错误，重复查询状态时应保留正在编辑的输入。
- 保留状态同步。按设备返回的状态改 UI，定期查询状态以显示 HA 和面板的操作。保留滑块防抖及写请求顺序，避免旧轮询覆盖刚修改的值。
- 网页的 `speed` 是当前档位的目标百分比，`mode=0` 表示手动。风机开关使用 `power`，灯环开关使用 `led`，灯效使用 `led_mode`。
- 所有设备返回的 SSID、用户名等文本应通过 `textContent` 或表单 `value` 显示。不要将真实密码或真实地址写进页面或模拟数据。

## 固件接口

| 接口 | 要点 |
| --- | --- |
| `GET /api/status` | 整机 JSON，含风机、灯环、滤芯、定时与 `dht11` |
| `GET /api/power?value=1`、`/api/speed?value=35`、`/api/mode?value=4` | 更改后返回整机状态 |
| `GET /api/led` | 参数 `value`、`mode`、`hue`、`bright`、`night`、`n_on`、`n_off`，夜灯时间单位为分钟 |
| `GET /api/task`、`/api/countdown` | 沿用页面中的 `i`、`hour`、`minute`、`repeat`、`action`、`on` 或 `sec` |
| `GET /api/dht11/history` | 由旧到新的小时均值；每点 `[温度×10, 湿度×10]`，缺测为 `null`，数组长度由固件决定 |
| `GET /api/mqtt` | `host`、`port`、`user`、`configured`、`connected`、`has_password` |
| `POST /api/mqtt` | URL 编码表单；密码留空时省略 `pass`，清除密码时发送 `clear=1` |
| `GET /api/wifi/scan`、`/api/wifi/set` | 首次扫描用 `start=1`，随后用 `start=0` 轮询；提交使用 `ssid`、`pass` |
| `POST /api/ota_upload` | 请求体为固件文件的原始字节，上传后轮询设备恢复 |

`dht11.status` 可能是 `pending`、`ok`、`stale` 或 `failed`。持续采样失败要明确提示。若是 `stale`，可显示上一次读数并标明是旧值；无有效数据时温湿度为 `null`。小时曲线遇到 `null` 应断线。

## 把网页带回固件仓库

1. Windows 上双击 `export-pages.cmd`，生成 `a1-web-pages.zip`。也可以用 `py -3 preview.py --export a1-web-pages.zip`。
2. 在固件仓库解压这个 ZIP，把其中的 `control.html`、`setup.html`、`purifier.webp` 和 `favicon.ico` 覆盖到 `a1/web/ui/`。
3. 在 Linux 或 WSL 从仓库根目录运行 `./build.sh a1 release_log`。构建会自动压缩 HTML，并将 gzip 网页和 WebP 主图嵌入固件，标准打包产物为 `dist/FX_A1_v<当前版本>.bin`。
4. 上板检查控制页、HA 同步及配网热点页。Windows 的 ZIP 只包含网页和主图，由固件构建流程生成可烧录镜像。

在原固件仓库也可运行 `python3 tools/web-preview/preview.py`，它会直接读取 `a1/web/ui/`。

## 编译时选择网页版本

- 标准版使用 `./build.sh a1 release_log standard`，省略第三个参数也会编译标准版。
- Firefly 版使用 `./build.sh a1 release_log firefly`，两版共用 HTML，Firefly 配色在 `a1/web/ui/firefly/*.css`。
- 构建生成 `A1_WEB_FIREFLY` 宏，汇编只嵌入所选版本的两个 HTML，两版共用主图和图标。Firefly 的打包文件名带 `-firefly` 后缀。

### 两套配色同步维护

每次修改控制页或配网页的界面样式，都要同时检查标准版和 Firefly 的浅色、深色表现（适用于支持深色模式的页面）。新增或修改控件颜色时，优先在共用 HTML 中使用 CSS 颜色变量，并同步核对 `a1/web/ui/firefly/control.css` 或 `setup.css`，让 Firefly 保持荧光黄、墨黑和淡紫的风格。控件形状、布局和交互逻辑统一在共用 HTML 中维护。改完分别构建 `standard` 和 `firefly`，检查新控件及其选中、禁用和焦点状态。

### 无温湿度传感器的固件

第四个参数默认是 `dht11`。使用 `./build.sh a1 release_log standard no-dht11` 或 `./build.sh a1 release_log firefly no-dht11` 可生成无传感器版本。构建生成的 `A1_ENABLE_DHT11` 宏同时控制固件采样和网页温湿度资源，产物名带 `-no-dht11` 后缀。
