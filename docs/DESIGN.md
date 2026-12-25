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
400 kHz takes ~400 µs – running it in the ISR would block every lower-
priority interrupt for that long. The ISR only sets a flag and increments
a counter; the WFI-based main loop wakes on the interrupt and does the
work. This is the standard "deferred processing" pattern and maps 1:1
onto an RTOS semaphore + task.

Trade-off: if the loop is ever busy for more than 10 ms a sample is
skipped (flag is binary, not a queue). At 100 Hz the work takes about 7 ms,
most of it printing, so there is room. The per-second `rate=` log line shows
at once if samples start to go missing.

## I2C driver details

- 400 kHz fast mode, duty 2:1: `CCR = 36 MHz / (3 × 400 kHz) = 30`,
  `TRISE` from the 300 ns fast-mode limit.
- Single-byte and (N>1)-byte reads follow the exact ACK/STOP sequencing
  from RM0008 §26.3.3 – the single-byte case (NACK before clearing ADDR)
  is a classic source of subtle bugs.
- All waits are bounded (5 ms). Errors surface as typed status codes,
  never as hangs.
- Bus recovery: if SDA is held low after an MCU reset mid-transaction,
  SCL is bit-banged up to 9 pulses until the slave releases the bus
  (I2C-bus specification §3.1.16), then the peripheral is re-initialised.

## Expected timing

Calculated from the bus settings, not measured:

| Step | Time |
|---|---|
| Sample period | 10 ms |
| 14-byte burst at 400 kHz, with addressing | about 0.4 ms |
| Printing one line (about 75 characters) at 115200 baud | about 6.5 ms |

Printing is the slowest part of the cycle and leaves about 3 ms of margin per
sample. A higher sample rate needs a faster UART, shorter lines or DMA.

## Testing

`tests/emulate.py` executes the compiled firmware on an emulated Cortex-M3
against a simulated sensor. See the README for the scenarios. No logic analyser
or oscilloscope measurements have been made.

## Memory footprint

Built with `-Os` by Zig's Clang: 2.7 KB of flash and 12 bytes of static RAM,
plus the stack. No heap, no libc.
