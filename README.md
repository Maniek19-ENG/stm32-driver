# STM32 Firmware – Real-Time Sensor Driver (MPU-6050, bare metal)

Interrupt-driven driver for the **MPU-6050** 6-axis IMU on an
**STM32F103** ("Blue Pill"), written in **bare-metal embedded C** – no
HAL, no CubeMX, no vendor startup files. Every register access is written
against the STM32F103 reference manual (RM0008), including the clock tree,
I2C peripheral, EXTI and the vector table.

```
 MPU-6050 ──I2C1 (400 kHz)──▶ STM32F103 ──USART1──▶ PC (115200 baud)
     │                            ▲
     └────── INT (data ready) ────┘  EXTI1, 100 Hz
```

## Highlights

- **Interrupt-driven acquisition** – the MPU-6050 asserts its INT pin at
  100 Hz; EXTI1 sets a flag and the burst read happens in the main loop.
  I2C never runs in interrupt context, keeping the handler down to
  setting a flag and a counter.
- **Robust I2C master** – every bus primitive has a hard timeout; NACK,
  bus error and arbitration loss are handled; `i2c_bus_recover()` clocks
  a stuck slave free after an unexpected MCU reset.
- **Coherent samples** – all 14 data registers are read in one burst so
  accel/gyro/temperature always belong to the same sample instant.
- **No dynamic memory, no libc** – integer-only scaling (milli-g,
  milli-dps), tiny UART formatter, fits easily in 64 KiB flash / 20 KiB RAM.
- **From-scratch bring-up** – custom register header, C startup code,
  vector table and linker script are all part of the repo.

## Hardware

| Signal        | Blue Pill pin | Notes                          |
|---------------|---------------|--------------------------------|
| I2C1 SCL      | PB6           | 4.7 kΩ pull-up (usually on breakout) |
| I2C1 SDA      | PB7           | 4.7 kΩ pull-up                 |
| MPU-6050 INT  | PA1           | data-ready, rising edge        |
| USART1 TX     | PA9           | 115200 8N1 → USB-UART adapter  |

## Building

Requires the [GNU Arm Embedded Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads)
(`arm-none-eabi-gcc`) and, for flashing, [stlink tools](https://github.com/stlink-org/stlink).

```bash
make          # -> build/firmware.bin
make flash    # flash via ST-Link
```

Open a serial terminal at 115200 baud:

```
=== STM32F103 + MPU-6050 real-time driver ===
MPU-6050 online, streaming at 100 Hz...
t=1052ms ax=0.012g ay=-0.004g az=1.002g gx=0dps gy=0dps gz=0dps T=31.270C
# rate=100 Hz irq_total=100
```

## Building without the ARM toolchain (optional)

The firmware is toolchain-portable: it also compiles and links with
Zig's bundled Clang, which is a single `pip install` away:

```bash
pip install ziglang
python3 -m ziglang cc -target thumb-freestanding-eabi -mcpu=cortex_m3 \
    -Os -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib \
    -Iinclude -T STM32F103C8_FLASH.ld -Wl,-e,Reset_Handler \
    src/*.c -o firmware.elf
```

## Testing on an emulated Cortex-M3

`tests/emulate.py` runs the compiled ELF on an emulated CPU, with a simulated
MPU-6050 and STM32 peripherals around it:

```bash
pip install ziglang unicorn pyelftools
python3 tests/emulate.py
```

| Scenario | Result |
|---|---|
| Normal run, 2 s | every sample printed once, all values match the raw data the sensor sent |
| I2C reads | one 14-byte burst per sample, only the last byte not acknowledged |
| Sensor missing | reports a bus error and stops |
| Wrong chip ID | reports it and stops |
| Sensor freezes mid-transfer holding SDA low | bus is freed, sampling resumes after 2 to 3 lost samples |
| Sensor never lets go | firmware does not hang, it reports a rate of 0 |

This checks the logic and the error handling. It says nothing about signal
quality or real timing: the project has not been measured on a physical board.

## Project layout

```
├── Makefile                    arm-none-eabi-gcc build
├── STM32F103C8_FLASH.ld        linker script (64K flash / 20K RAM)
├── include/
│   ├── stm32f103_regs.h        hand-written register definitions
│   ├── system.h  i2c.h  mpu6050.h  uart.h
├── src/
│   ├── startup_stm32f103.c     vector table + C runtime init
│   ├── system.c                72 MHz clock tree, SysTick, delay
│   ├── i2c.c                   I2C1 master driver (timeouts, recovery)
│   ├── mpu6050.c               sensor driver + EXTI1 ISR
│   ├── uart.c                  USART1 logging, no libc
│   └── main.c                  demo application
├── tests/emulate.py            firmware test on an emulated CPU
└── docs/DESIGN.md              design notes
```

## Porting notes / RTOS

The driver is RTOS-friendly by construction: replace the `s_data_ready`
flag with a semaphore given from `EXTI1_IRQHandler()` and call
`mpu6050_poll()` from a task. No other changes are required because the
I2C transactions already run in thread context.

## License

MIT – see [LICENSE](LICENSE).
