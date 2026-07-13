# Contributing

感谢你改进这个项目。提交修改前，请尽量保持固件、GUI 和文档描述一致。

## 本地开发

需要：

- Python 3.9 或更高版本
- Arduino CLI 或 Arduino IDE
- Arduino AVR Boards core

安装 Python 依赖：

```powershell
python -m pip install -r requirements.txt
```

运行基础检查：

```powershell
python -m py_compile fan_control_gui.py
arduino-cli compile --fqbn arduino:avr:uno arduino_fan_pwm5
```

## 修改约定

- 串口协议变化需要同步更新 `docs/SERIAL_PROTOCOL.md`。
- 引脚、定时器或反馈计算变化需要同步更新 `docs/HARDWARE.md`。
- 新增 GUI 控件时，应验证窗口在 Windows 默认缩放和较小窗口尺寸下仍可使用。
- 固件应避免在 Uno/Nano 路径中调用 `delay()`、`millis()` 或 `micros()`，因为 Timer0 被用于 25 kHz PWM。
- 不要提交虚拟环境、Arduino 编译产物、串口日志或 IDE 用户配置。

## 问题报告

硬件问题请附上开发板型号、负载型号、电源规格、接线说明、串口 `STATUS` 输出和可复现步骤。不要公开设备序列号、账号凭据或其他敏感信息。
