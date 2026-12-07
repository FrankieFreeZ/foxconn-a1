# 发布内核

发布打包默认使用本地生成的 `A1_kernel_wpa2.bin`。内核二进制由 Git 忽略，第三方基础镜像需自行取得。

在仓库根目录使用已配置的 ARM GNU 工具链运行：

```bash
./tools/extract_kernel.sh /path/to/compatible-base-firmware.bin
```

也可省略参数，脚本会使用项目配置的公开基础镜像来源。脚本临时读取镜像前 `0x75000` 字节，校验基础内核 SHA-256，再生成 WPA2 兼容内核。输出名须未被占用。补丁源码和验证规则见 [汇编补丁](patches/a1_wpa2_transition_patch.S) 和 [生成脚本](../tools/patch_a1_wpa2_transition.py)。

打包用该内核拼接应用并补写 16 字节 MD5。带巴法 P‑256 支持的 OTA 包生成步骤见 [发布构建说明](../README.md)。
