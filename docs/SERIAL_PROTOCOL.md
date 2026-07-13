# 串口协议

## 传输格式

- 波特率：`115200`
- 数据格式：Arduino 默认 `8-N-1`
- 编码：ASCII
- 命令终止：LF (`\n`)；CR (`\r`) 会被忽略
- 命令不区分大小写
- 单行有效长度：最多 31 个字符

每条命令都应等待设备响应。GUI 会每秒发送一次静默 `STATUS` 查询。

## 命令

| 命令 | 参数 | 效果 |
| --- | --- | --- |
| `SET n` | `0..100` | 切换到手动模式并设置恒定 PWM |
| `n` | `0..100` | `SET n` 的简写 |
| `MODE MANUAL` | 无 | 切换到手动模式 |
| `MODE BLOOD` | 无 | 选择血液启发波形，并把频率重置为 1.20 Hz |
| `MODE GI` | 无 | 选择消化道启发波形，并把频率重置为 0.05 Hz |
| `MODE KIDNEY` | 无 | 选择肾脏/输尿管启发波形，并把频率重置为 0.10 Hz |
| `LIMIT n` | `0..100` | 设置最终 PWM 输出上限 |
| `FREQ hz` | `0.01..5.00` | 设置当前脉冲频率 |
| `STATUS` | 无 | 返回当前输出、模式、频率与 tach 状态 |
| `PING` | 无 | 返回 `PONG` |

别名：`MODE DIGESTIVE` 等同于 `MODE GI`；`MODE RENAL` 等同于 `MODE KIDNEY`。百分比参数允许末尾带 `%`，例如 `SET 50%`。

`MODE` 会先加载该模式的默认频率，因此自定义模式与频率时应按以下顺序发送：

```text
MODE BLOOD
LIMIT 80
FREQ 1.35
```

## 响应

成功修改状态后，设备返回一行以 `OK` 开头的完整状态。主动查询以 `STATUS` 开头：

```text
OK speed=50% mode=MANUAL limit=80% freq_mHz=1200 rpm=1320 tach_pin=A0 tach_level=1 pulses=44 ppr=2
STATUS speed=50% mode=MANUAL limit=80% freq_mHz=1200 rpm=1320 tach_pin=A0 tach_level=1 pulses=44 ppr=2
```

| 字段 | 含义 |
| --- | --- |
| `speed` | 此刻实际写入的 PWM 百分比，已经应用上限 |
| `mode` | `MANUAL`、`BLOOD`、`GI` 或 `KIDNEY` |
| `limit` | 最终 PWM 上限 |
| `freq_mHz` | 脉冲频率，单位为毫赫兹；1200 表示 1.20 Hz |
| `rpm` | 最近计算窗口内的转速 |
| `tach_pin` | 反馈输入标签 |
| `tach_level` | 查询时反馈引脚的逻辑电平 |
| `pulses` | 上电以来通过滤波的累计反馈脉冲数 |
| `ppr` | 每转脉冲数 |

设备启动时会输出：

```text
OK speed=0% mode=MANUAL limit=80% freq_mHz=1200 rpm=0 tach_pin=A0 tach_level=1 pulses=0 ppr=2
READY fan_pwm_pin=5 tach_pin=A0 baud=115200
```

## 错误

无效命令返回以 `ERR` 开头的可读文本，例如：

```text
ERR expected: SET 0..100
ERR expected: FREQ 0.01..5.00
ERR unknown command
ERR command too long
```

错误不会改变已有设置。
