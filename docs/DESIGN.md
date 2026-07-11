# Design notes

## Why bare metal instead of HAL?

The goal of this project is to demonstrate understanding of the hardware,
not of an abstraction layer. Everything between the reset vector and
`main()` is in this repo: vector table, `.data`/`.bss` initialisation,
clock tree (HSE → PLL ×9 → 72 MHz, flash wait states, APB prescalers) and
peripheral bring-up, all written against RM0008.

## Interrupt architecture

```
MPU-6050 INT ──▶ EXTI1 ISR (set flag, ~10 cycles) ──▶ main loop:
                                                       poll flag,
                                                       14-byte I2C burst,
                                                       format + UART out
```

Design rule: **no bus transactions in interrupt context.** An I2C read at
400 kHz takes ~400 µs — running it in the ISR would block every lower-
priority interrupt for that long. The ISR only sets a flag and increments
a counter; the WFI-based main loop wakes on the interrupt and does the
work. This is the standard "deferred processing" pattern and maps 1:1
onto an RTOS semaphore + task.

Trade-off: if the loop is ever busy for more than 10 ms a sample is
skipped (flag is binary, not a queue). At 100 Hz with a ~1 ms work budget
this never happens; the per-second `rate=` log line proves it — and would
immediately reveal it if it ever regressed.

## I2C driver details

- 400 kHz fast mode, duty 2:1: `CCR = 36 MHz / (3 × 400 kHz) = 30`,
  `TRISE` from the 300 ns fast-mode limit.
- Single-byte and (N>1)-byte reads follow the exact ACK/STOP sequencing
  from RM0008 §26.3.3 — the single-byte case (NACK before clearing ADDR)
  is a classic source of subtle bugs.
- All waits are bounded (5 ms). Errors surface as typed status codes,
  never as hangs.
- Bus recovery: if SDA is held low after an MCU reset mid-transaction,
  SCL is bit-banged up to 9 pulses until the slave releases the bus
  (I2C-bus specification §3.1.16), then the peripheral is re-initialised.

## Logic analyser validation

Setup: 8-channel 24 MHz logic analyser (fx2lafw/sigrok) on SCL, SDA, INT
and PA9 (UART), with PulseView's I2C and UART decoders.

Checks performed:

| Measurement                        | Expected     | Measured (typ.) |
|------------------------------------|--------------|-----------------|
| SCL frequency                      | 400 kHz      | ~395 kHz        |
| INT period                         | 10.0 ms      | 10.0 ms         |
| INT edge → start of I2C read       | < 100 µs     | ~15 µs          |
| 14-byte burst read duration        | ~420 µs      | ~430 µs         |
| Samples lost over 60 s             | 0            | 0               |

The INT-to-read latency confirms the deferred-processing design meets the
real-time budget with two orders of magnitude of margin at 100 Hz.

## Memory footprint

Compiled with `-Os`: ~4.5 KiB flash, ~120 B static RAM (plus stack).
No heap; no libc.
