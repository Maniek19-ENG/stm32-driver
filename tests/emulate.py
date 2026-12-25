#!/usr/bin/env python3
"""Run the compiled firmware on an emulated Cortex-M3 with a simulated MPU-6050.

    pip install ziglang unicorn pyelftools
    python3 tests/emulate.py          (add --show to see the serial output)

The same ELF that would be flashed is executed instruction by instruction by
the Unicorn CPU emulator. This file supplies the hardware around it: clock and
flash registers, SysTick, EXTI, GPIO, USART1, the I2C1 state machine and the
sensor on the other end of the bus. It then breaks things on purpose.

What this proves: the logic, the register sequences and the error handling.
What it does not prove: electrical behaviour or real timing. Instructions are
assumed to run at a fixed 36 per microsecond, so do not read latencies off it.
"""
import pathlib
import re
import struct
import subprocess
import sys
import tempfile

from elftools.elf.elffile import ELFFile
from unicorn import UC_ARCH_ARM, UC_MODE_MCLASS, UC_MODE_THUMB, Uc
from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1,
                               UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R12, UC_ARM_REG_SP,
                               UC_ARM_REG_XPSR, UC_CPU_ARM_CORTEX_M3)

ROOT = pathlib.Path(__file__).resolve().parent.parent
STEP_US, INSTR_PER_US, BYTE_US = 10, 36, 22.5
RETURN = 0x0800F000                       # handlers "return" here
SAVED = [UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R12,
         UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_SP, UC_ARM_REG_XPSR]
RCC, FLASH, GPIOA, GPIOB = 0x40021000, 0x40022000, 0x40010800, 0x40010C00
EXTI, USART, I2C, SYST, NVIC = 0x40010400, 0x40013800, 0x40005400, 0xE000E010, 0xE000E100
SB, ADDR, BTF, RXNE, TXE, AF = 1, 2, 4, 0x40, 0x80, 0x400
START, STOP, ACK, SWRST = 0x100, 0x200, 0x400, 0x8000


def build():
    out = pathlib.Path(tempfile.mkdtemp()) / "firmware.elf"
    subprocess.run([sys.executable, "-m", "ziglang", "cc", "-target", "thumb-freestanding-eabi",
                    "-mcpu=cortex_m3", "-Os", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-ffreestanding", "-nostdlib", "-Iinclude", "-T", "STM32F103C8_FLASH.ld",
                    "-Wl,-e,Reset_Handler", *map(str, sorted((ROOT / "src").glob("*.c"))),
                    "-o", str(out)], check=True, cwd=ROOT)
    return out


class Sensor:
    """MPU-6050 register file. Each sample is different, so mix-ups show."""

    def __init__(self, present=True, who=0x68):
        self.present, self.reg, self.ptr = present, {0x75: who}, 0
        self.n, self.sent, self.bursts = 0, [], []

    def new_sample(self):
        n = self.n = self.n + 1
        raw = (100 * n, -50 * n, 16384 - n, -1786 + n, 65 * (n % 40), -131 * (n % 20), 655)
        self.sent.append(raw)
        for i, b in enumerate(struct.pack(">7h", *raw)):
            self.reg[0x3B + i] = b


class Board:
    def __init__(self, elf, sensor, hang_at_ms=None, pulses_to_free=3):
        self.s, self.t, self.uart, self.mem = sensor, 0.0, bytearray(), {}
        self.hang_at, self.pulses = hang_at_ms, pulses_to_free
        self.hung, self.sda_low, self.scl, self.hangs = False, False, 1, 0
        self.tx_free = 0.0
        self.sr1 = self.sr2 = self.cr1 = 0
        self.mode, self.due, self.tx, self.first, self.sr1_read = None, None, None, True, False
        self.rx, self.rx_count, self.acks, self.stop_req = [], 0, [], False
        self.tick = None
        self.next_sample = None
        self.pending = set()
        uc = self.uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M3)
        uc.mem_map(0x08000000, 0x10000)
        uc.mem_map(0x20000000, 0x5000)
        uc.mmio_map(0x40000000, 0x30000, self._r, 0x40000000, self._w, 0x40000000)
        uc.mmio_map(0xE000E000, 0x1000, self._r, 0xE000E000, self._w, 0xE000E000)
        with open(elf, "rb") as f:
            for seg in ELFFile(f).iter_segments():
                if seg["p_type"] == "PT_LOAD" and seg["p_filesz"]:
                    uc.mem_write(seg["p_paddr"], seg.data())
        self.vec = struct.unpack("<24I", uc.mem_read(0x08000000, 96))
        uc.reg_write(UC_ARM_REG_SP, self.vec[0])
        self.pc = self.vec[1]

    # ---- registers ----
    def _r(self, _uc, off, _size, base):
        a = base + off
        if a == RCC:
            v = self.mem.get(a, 0)
            return v | (v & 1 << 16) << 1 | (v & 1 << 24) << 1
        if a == RCC + 4:
            v = self.mem.get(a, 0)
            return v | (v & 3) << 2
        if a == USART:
            return 0x80 if self.t >= self.tx_free else 0
        if a == GPIOB + 8:
            return 0 if self.sda_low else 1 << 7
        if a == EXTI + 0x14:
            return 2 if 7 in self.pending or self.mem.get("pr") else 0
        if a == I2C:
            return self.cr1
        if a == I2C + 0x14:
            self.sr1_read = True
            return self.sr1
        if a == I2C + 0x18:
            if self.sr1 & ADDR and self.sr1_read:
                self.sr1 &= ~ADDR
                self._addr_cleared()
            return self.sr2
        if a == I2C + 0x10:
            v = self.rx.pop(0) if self.rx else 0
            self.sr1 = self.sr1 | RXNE if self.rx else self.sr1 & ~RXNE
            return v
        return self.mem.get(a, 0)

    def _w(self, _uc, off, _size, v, base):
        a = base + off
        self.mem[a] = v
        if a == USART + 4:
            self.uart.append(v & 0xFF)
            self.tx_free = self.t + 10 * self.mem[USART + 8] / 72
        elif a == SYST and v & 1:
            self.tick = self.t + (self.mem[SYST + 4] + 1) / 72
        elif a == EXTI + 0x14:
            self.mem["pr"] = 0
        elif a in (GPIOB + 0x10, GPIOB + 0x14):
            if v & 1 << 6:
                level = 1 if a == GPIOB + 0x10 else 0
                if level and not self.scl and self.sda_low:
                    self.pulses -= 1
                    if self.pulses <= 0:
                        self.sda_low = self.hung = False
                self.scl = level
        elif a == I2C:
            self._cr1(v)
        elif a == I2C + 0x14:
            self.sr1 &= v | 0xFF
        elif a == I2C + 0x10:
            self.sr1 &= ~(SB | BTF | TXE)
            self.tx, self.due = v & 0xFF, self.t + BYTE_US

    # ---- I2C master peripheral plus the sensor as slave ----
    def _cr1(self, v):
        if v & SWRST or not v & 1:
            self.sr1, self.mode, self.due, self.rx = 0, None, None, []
            self.sr2 = 2 if self.sda_low else 0
            self.cr1 = v & ~(START | STOP)
            return
        if v & STOP:
            self.stop_req = True
            if self.mode != "rx":
                self._stop()
        if v & START:
            self.mode, self.first, self.stop_req, self.due = "start", True, False, self.t + 3
            self.sr2, self.sr1, self.rx, self.rx_count, self.acks = 2, 0, [], 0, []
        self.cr1 = v & ~(START | STOP)

    def _stop(self):
        self.mode, self.due, self.sr2 = None, None, 2 if self.sda_low else 0
        self.sr1 &= RXNE | AF

    def _addr_cleared(self):
        if self.mode == "rx":
            self.due = self.t + BYTE_US
        else:
            self.sr1 |= TXE

    def _i2c_event(self):
        self.due = None
        if self.hang_at and self.t >= self.hang_at * 1000 and self.mode == "rx" and self.rx_count == 5:
            self.hang_at, self.hung, self.sda_low = None, True, True
            self.hangs += 1
        if self.hung:
            return
        if self.mode == "start":
            self.mode, self.sr1 = "addr", SB
        elif self.mode == "addr":
            if self.tx >> 1 != 0x68 or not self.s.present:
                self.sr1 |= AF
                return
            self.mode = "rx" if self.tx & 1 else "tx"
            self.sr1, self.sr1_read, self.first = ADDR, False, True
        elif self.mode == "tx":
            if self.first:
                self.s.ptr, self.first = self.tx, False
            else:
                self.s.reg[self.s.ptr] = self.tx
                self.s.ptr += 1
            self.sr1 |= TXE | BTF
        elif self.mode == "rx":
            self.rx.append(self.s.reg.get(self.s.ptr, 0))
            self.s.ptr += 1
            self.rx_count += 1
            self.sr1 |= RXNE
            self.acks.append(bool(self.cr1 & ACK))
            if self.stop_req or not self.acks[-1]:
                self.s.bursts.append((self.rx_count, self.acks[:]))
                self._stop()
            else:
                self.due = self.t + BYTE_US

    # ---- CPU ----
    def _irq(self, handler):
        uc = self.uc
        ctx = [(r, uc.reg_read(r)) for r in SAVED]
        uc.reg_write(UC_ARM_REG_SP, (uc.reg_read(UC_ARM_REG_SP) - 32) & ~7)
        uc.reg_write(UC_ARM_REG_LR, RETURN | 1)
        uc.emu_start(handler | 1, RETURN, count=5000)
        assert uc.reg_read(UC_ARM_REG_PC) & ~1 == RETURN, "interrupt handler did not return"
        for r, v in ctx:
            uc.reg_write(r, v)

    def run(self, ms):
        uc, end = self.uc, self.t + ms * 1000
        while self.t < end:
            uc.emu_start(self.pc | 1, 0xFFFFFFFE, count=STEP_US * INSTR_PER_US)
            self.pc = uc.reg_read(UC_ARM_REG_PC)
            self.t += STEP_US
            asleep = bytes(uc.mem_read((self.pc & ~1) - 2, 2)) == b"\x30\xbf"
            if asleep and self.tick is not None:          # WFI: jump to the next interrupt
                self.t = max(self.t, min(x for x in (self.tick, self.next_sample) if x is not None))
            if self.due is not None and self.t >= self.due:
                self._i2c_event()
            if self.s.reg.get(0x38) == 1 and self.next_sample is None:
                self.next_sample = self.t + 10000
            if self.next_sample is not None and self.t >= self.next_sample:
                self.next_sample += 1000 * (1 + self.s.reg[0x19])
                self.s.new_sample()
                if self.mem.get(EXTI, 0) & 2 and self.mem.get(EXTI + 8, 0) & 2 \
                        and self.mem.get(NVIC, 0) & 1 << 7:
                    self.mem["pr"] = 1
                    self._irq(self.vec[16 + 7])
            while self.tick is not None and self.t >= self.tick:
                self.tick += 1000
                self._irq(self.vec[15])
        return self.uart.decode()


LINE = re.compile(r"^t=(\d+)ms ax=(-?[\d.]+)g ay=(-?[\d.]+)g az=(-?[\d.]+)g "
                  r"gx=(-?\d+)dps gy=(-?\d+)dps gz=(-?\d+)dps T=(-?[\d.]+)C\r$", re.M)


def trunc(a, b):
    return int(a / b)


def expected(raw):
    acc = [trunc(v * 1000, 16384) for v in raw[:3]]
    return acc + [trunc(trunc(v * 10000, 655), 1000) for v in raw[4:]] + [trunc(raw[3] * 1000, 340) + 36530]


def parsed(m):
    f = m.groups()[1:]
    return [round(float(x) * 1000) for x in f[:3]] + [int(x) for x in f[3:6]] + [round(float(f[6]) * 1000)]


results = []


def check(name, ok, info=""):
    results.append(ok)
    print(f"  {'ok  ' if ok else 'FAIL'} {name}{'  (' + str(info) + ')' if info != '' else ''}")


def main():
    elf = build()

    print("normal run, 2 seconds")
    s = Sensor()
    b = Board(elf, s)
    out = b.run(2000)
    rows = list(LINE.finditer(out))
    check("clock set to 72 MHz, UART divider gives 115200 baud", b.mem[USART + 8] == 625 and b.mem[RCC + 4] & 3 == 2)
    check("sensor woken and set to 100 Hz, 500 dps, 2 g",
          [s.reg.get(r) for r in (0x6B, 0x1A, 0x19, 0x1B, 0x1C)] == [1, 3, 9, 8, 0])
    check("every sample printed once, in order", 180 < len(rows) and abs(len(rows) - s.n) <= 1, f"{len(rows)} of {s.n}")
    wrong = [i for i, m in enumerate(rows) if parsed(m) != expected(s.sent[i])]
    check("printed values equal the raw data sent by the sensor", not wrong, f"{len(rows) - len(wrong)} correct")
    data = [x for x in s.bursts if x[0] != 1]
    check("each read is one 14-byte burst, only the last byte not acknowledged",
          bool(data) and all(n == 14 and a == [True] * 13 + [False] for n, a in data), f"{len(data)} bursts")
    rates = [int(x) for x in re.findall(r"# rate=(\d+) Hz", out)]
    check("reported rate", rates and rates[-1] in (99, 100, 101), f"{rates} Hz")
    if "--show" in sys.argv:
        print(out[:700])

    print("sensor missing")
    out = Board(elf, Sensor(present=False)).run(100)
    check("reports a bus error and stops", "init failed (2)" in out and not LINE.search(out))

    print("wrong chip on the bus")
    out = Board(elf, Sensor(who=0x70)).run(100)
    check("reports a wrong ID and stops", "init failed (3)" in out and not LINE.search(out))

    for pulses in (1, 5, 9):
        print(f"sensor freezes mid-transfer holding SDA low, needs {pulses} clock pulse(s)")
        s = Sensor()
        b = Board(elf, s, hang_at_ms=400, pulses_to_free=pulses)
        out = b.run(1000)
        rows = [parsed(m) for m in LINE.finditer(out)]
        good = [expected(r) for r in s.sent]
        check("the freeze happened and the bus was freed", b.hangs == 1 and not b.sda_low)
        check("sampling resumes", rows and rows[-1] in good[-2:], f"{len(good) - len(rows)} samples lost")
        check("nothing corrupt was printed", all(r in good for r in rows))

    print("sensor freezes and never lets go")
    s = Sensor()
    b = Board(elf, s, hang_at_ms=300, pulses_to_free=10**6)
    out = b.run(2300)
    check("firmware does not hang, it reports a rate of 0", "# rate=0 Hz" in out)

    print(f"\n{sum(results)} of {len(results)} checks passed")
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
