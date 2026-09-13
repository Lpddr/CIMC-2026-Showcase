# M02 最终内存布局与最小跳转

## 本步目标

- Bootloader 固定在 `0x08000000`，最大 64 KiB。
- APP1 固定在 `0x08011000`，最大 128 KiB。
- Bootloader 等待 5 秒，校验 APP1 向量表后跳转。
- 本步不加入 OLED、通信协议或升级功能。

## LED 现象

- 上电后 LED1 每 250 ms 翻转一次，持续约 5 秒：正在运行 Bootloader。
- APP1 有效：随后变为每 1 秒翻转一次，说明已经跳到 APP。
- APP1 无效：随后变为每 100 ms 翻转一次，说明 Bootloader 拒绝跳转。

## 烧录顺序

1. 编译并烧录 `Bootloader/project/CIMC_GD32_Template.uvprojx`。
2. 编译并烧录 `APP/project/CIMC_GD32_Template.uvprojx`。
3. APP 工程下载设置必须选择 `Erase Sectors`，不要选择 `Erase Full Chip`。
4. 复位开发板并观察 LED1。

## 验证记录

- [x] Bootloader 编译 0 Error、0 Warning。
- [x] APP 编译 0 Error、0 Warning，并生成 `Objects/App.bin`。
- [ ] 上电先快闪约 5 秒。
- [ ] 随后 LED1 每 1 秒翻转一次。
