# STM32 Real-Time Sensor Driver - bare-metal build
#
#   make          -> build/firmware.elf + .bin
#   make flash    -> flash via st-flash (stlink tools)
#   make size     -> memory usage
#   make clean

TARGET  = firmware
BUILD   = build

CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
SIZE    = arm-none-eabi-size

SRCS = src/main.c src/system.c src/uart.c src/i2c.c src/mpu6050.c \
       src/startup_stm32f103.c
OBJS = $(SRCS:src/%.c=$(BUILD)/%.o)

CFLAGS  = -mcpu=cortex-m3 -mthumb -Os -g3 -std=c11 \
          -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
          -ffreestanding -Iinclude
LDFLAGS = -mcpu=cortex-m3 -mthumb -nostartfiles -T STM32F103C8_FLASH.ld \
          -Wl,--gc-sections -Wl,-Map=$(BUILD)/$(TARGET).map

all: $(BUILD)/$(TARGET).bin size

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJS)
	$(CC) $(LDFLAGS) $^ -o $@

$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@

$(BUILD):
	mkdir -p $(BUILD)

size: $(BUILD)/$(TARGET).elf
	$(SIZE) $<

flash: $(BUILD)/$(TARGET).bin
	st-flash write $< 0x08000000

clean:
	rm -rf $(BUILD)

.PHONY: all size flash clean
