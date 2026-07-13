# UGSRP Circulation System PWM Control

[![Validate](https://github.com/Sapphire-Rapids/ugsrp_circulation_system_pwm_control/actions/workflows/validate.yml/badge.svg)](https://github.com/Sapphire-Rapids/ugsrp_circulation_system_pwm_control/actions/workflows/validate.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

一个面向 Arduino Uno/Nano 的水泵与 4 线 PWM 风扇控制器。Arduino 固件从 D5 输出约 25 kHz PWM，Python/Tkinter GUI 可进行恒速控制、选择三种生理启发脉冲模式、调整 PWM 上限和脉冲频率，并从 A0 读取 tach 反馈转速。

> [!WARNING]
> 本项目用于教学、原型和流体循环实验，不是医学设备或经过验证的生理仿真系统。水泵必须使用匹配的外部电源，不能由 Arduino 5 V 引脚供电。

## 功能

- 手动设置 `0-100%` PWM。
- `Blood`、`Digestive`、`Kidney` 三种脉冲波形。
- 手动设置 PWM 输出上限与 `0.01-5.00 Hz` 脉冲频率。
- A0 tach 反馈、RPM 计算和每秒状态刷新。
- `115200` 波特率的可读文本串口协议。
- GUI 关闭前自动发送 `SET 0` 停止输出。
- GitHub Actions 自动检查 Python 语法并编译 Arduino Uno 固件。

## 硬件兼容性

| 硬件 | PWM 输出 | Tach/RPM | 说明 |
| --- | --- | --- | --- |
| Arduino Uno R3 / ATmega328P Nano | D5，约 25 kHz | A0，2 脉冲/转 | 完整支持 |
| 其他 Arduino 开发板 | D5，开发板默认 PWM | 当前返回 0 RPM | 需要针对定时器与中断适配 |
| 4 线 PWM 风扇/水泵 | 控制线接 D5 | 反馈线接 A0 | 推荐按设备规格增加开漏驱动 |

项目按常见的每转 2 个 tach 脉冲计算 RPM。不同水泵可能采用其他脉冲数、模拟电压反馈或完全不同的接口，接线前应检查设备数据手册。

## 快速开始

### 1. 接线

| 设备信号 | Arduino | 备注 |
| --- | --- | --- |
| PWM control | D5 / PWM5 | 只连接控制信号，不连接负载电源 |
| Tach feedback | A0 | 固件把 A0 当作数字输入并启用内部上拉 |
| Signal ground | GND | Arduino 与外部电源必须共地 |
| Pump/fan power | 外部电源 | 电压、电流按设备铭牌选择 |

更详细的电气说明、开漏驱动建议和排错方法见 [硬件与接线文档](docs/HARDWARE.md)。线色不是可靠标准，请按设备接口定义确认每根线。

### 2. 烧录固件

用 Arduino IDE 打开：

```text
arduino_fan_pwm5/arduino_fan_pwm5.ino
```

选择 `Arduino Uno` 与对应串口，然后点击上传。也可以使用 Arduino CLI：

```powershell
arduino-cli core install arduino:avr
arduino-cli compile --fqbn arduino:avr:uno arduino_fan_pwm5
arduino-cli upload -p COM5 --fqbn arduino:avr:uno arduino_fan_pwm5
```

将示例中的 `COM5` 替换为实际串口。

### 3. 运行 GUI

Windows PowerShell：

```powershell
python -m pip install -r requirements.txt
python fan_control_gui.py
```

如果系统使用 Python Launcher，也可以运行：

```powershell
py -m pip install -r requirements.txt
py fan_control_gui.py
```

在 GUI 中选择 Arduino 串口并点击 `Connect`。`Manual PWM` 用于恒速输出；`Pulse mode` 用于选择波形、设置 PWM 上限与频率；`Tach feedback` 显示 RPM。

## 脉冲模式

这些波形是便于实验调参的工程近似，不代表真实器官压力、流量、顺应性或控制机制。

| 模式 | 默认频率 | 波形特征 | 参考对象 |
| --- | ---: | --- | --- |
| `Blood` | `1.20 Hz` / 72 次每分钟 | 快速上升、较慢回落、末段小幅回弹 | 静息心率与收缩/舒张节律 |
| `Digestive` | `0.05 Hz` / 3 次每分钟 | 宽脉冲、缓慢推进、较长低流量阶段 | 胃慢波与蠕动节律 |
| `Kidney` | `0.10 Hz` / 6 次每分钟 | 低基础流、间歇平滑推进 | 肾盂至输尿管的蠕动输运 |
| `Manual` | 不适用 | 恒定 PWM | 手动实验 |

`PWM limit` 会限制最终输出，包括手动模式。某些水泵在低占空比下可能无法启动，可先短暂提高 PWM 完成启动，再逐步降低并观察流量与温升。

## 串口协议

固件接收以换行结尾的 ASCII 命令：

```text
SET 50
MODE BLOOD
LIMIT 80
FREQ 1.20
STATUS
PING
```

状态响应示例：

```text
STATUS speed=50% mode=BLOOD limit=80% freq_mHz=1200 rpm=1320 tach_pin=A0 tach_level=1 pulses=44 ppr=2
```

完整命令、响应字段与错误格式见 [串口协议文档](docs/SERIAL_PROTOCOL.md)。

## 实现说明

在 Uno/Nano 上，固件将 Timer0 配置为 D5 的 25 kHz PWM，并使用 Timer1 建立独立的 1 ms 时间基准。因此该固件不依赖 `delay()`、`millis()` 或 `micros()`。如果希望使用 Arduino 默认 PWM，将固件中的 `USE_25KHZ_PWM_ON_PIN5` 改为 `false`，但需要同时评估 tach 计时逻辑。

项目结构：

```text
.
|-- arduino_fan_pwm5/
|   `-- arduino_fan_pwm5.ino
|-- docs/
|   |-- HARDWARE.md
|   `-- SERIAL_PROTOCOL.md
|-- fan_control_gui.py
|-- requirements.txt
`-- README.md
```

## 资料来源

- [Arduino UNO R3 官方硬件资料](https://docs.arduino.cc/hardware/uno-rev3)
- [American Heart Association: All About Heart Rate](https://www.heart.org/en/health-topics/high-blood-pressure/the-facts-about-high-blood-pressure/all-about-heart-rate-pulse)
- [NCBI Bookshelf: Physiology, Peristalsis](https://www.ncbi.nlm.nih.gov/books/NBK556137/)
- [PubMed: Human stomach mechanical activity at about three cycles/minute](https://pubmed.ncbi.nlm.nih.gov/11316403/)
- [PMC: Control of Urinary Drainage and Voiding](https://pmc.ncbi.nlm.nih.gov/articles/PMC4348679/)
- [4-Wire PWM Controlled Fans Specification, Revision 1.3](https://glkinst.com/cables/cable_pics/4_Wire_PWM_Spec.pdf)

## 参与贡献

问题报告和改进提交都欢迎。开始前请阅读 [CONTRIBUTING.md](CONTRIBUTING.md)。

## 许可证

本项目以 [MIT License](LICENSE) 发布。
