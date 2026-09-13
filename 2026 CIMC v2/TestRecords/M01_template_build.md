# M01 原始模板编译与 LED1 最小运行记录

## 本阶段目标

只验证以下最小链路：

```text
启动文件和系统时钟
→ SysTick 每 1 ms 中断
→ delay_1ms(1000)
→ PD10 输出翻转
```

本阶段没有协议、串口、OLED、ADC、Flash 参数或 Bootloader 功能。

## 修改文件

- `APP/Driver/LED/led.h`：冻结 LED1 为 PD10，并声明初始化、翻转接口；
- `APP/Driver/LED/led.c`：打开 GPIOD 时钟，把 PD10 配置为推挽输出；
- `APP/Function/Function.c`：初始化 LED1，主循环每 1000 ms 翻转一次；
- `APP/project/CIMC_GD32_Template.uvprojx`：增加 Driver 分组、`led.c/led.h` 和头文件搜索路径。

原模板的 `APP/HardWare/LED` 使用 PA4，文件仍保留作模板对照，但没有加入 Keil 编译。PA4 留给后续 DAC。

## 编译记录

- 日期：2026-08-31；
- Keil：MDK 5；
- 编译器：ARMCC 5.06 update 7 (build 960)；
- 目标：`CIMC_GD32_Template`；
- 结果：`0 Error(s), 0 Warning(s)`；
- 大小：Code=1116，RO-data=460，RW-data=8，ZI-data=1024；
- 下载映像：`APP/project/Objects/CIMC_GD32_Template.axf`。

## 人工烧录验收（已在开发板通过）

1. 在 Keil 打开 `APP/project/CIMC_GD32_Template.uvprojx`；
2. 点击 Build，确认仍为 0 Error / 0 Warning；
3. 连接 SWD 下载器并点击 Download；
4. 按复位键；
5. 观察 PD10 对应的 LED1 每隔 1 秒改变一次状态。

注意：M01 的 APP 仍链接到 `0x08000000`。下载它会占用 Bootloader 地址，因此本阶段只适合做模板点灯验证；M02 才会把 APP 移到 `0x08011000` 并建立正式启动链。

## 验收状态

- [x] 芯片型号为 GD32F470VE；
- [x] Keil 使用 `startup_gd32f450_470.s`；
- [x] 新 LED 驱动使用 PD10，不占用 PA4；
- [x] Keil 工程已加入 `led.c/led.h`；
- [x] 编译 0 Error / 0 Warning；
- [x] 已下载到开发板；
- [x] LED1 每隔 1 秒翻转。

人工确认 LED1 正常闪烁，M01 已完整验收通过。
