CC_HOST = gcc
CC_ARM  = arm-none-eabi-gcc

CFLAGS_COMMON = -Wall -Wextra -Werror -std=c11 -IInc
CFLAGS_HOST   = $(CFLAGS_COMMON) -DHOST_TEST -O2 -g
CFLAGS_ARM    = $(CFLAGS_COMMON) -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -O2 -DSTM32F407xx

SRCS = Src/ring_buffer.c \
       Src/systick.c \
       Src/gpio.c \
       Src/uart.c \
       Src/sim808.c \
       Src/gps.c \
       Src/telemetry.c \
       Src/app.c

TEST_BIN = build/test_firmware
SIM_BIN  = build/firmware_sim

.PHONY: all test sim clean

all: test

build:
	mkdir -p build

$(TEST_BIN): $(SRCS) Tests/test_firmware.c | build
	$(CC_HOST) $(CFLAGS_HOST) $(SRCS) Tests/test_firmware.c -lm -o $(TEST_BIN)

test: $(TEST_BIN)
	./$(TEST_BIN)

$(SIM_BIN): $(SRCS) Tests/firmware_sim_bridge.c | build
	$(CC_HOST) $(CFLAGS_HOST) $(SRCS) Tests/firmware_sim_bridge.c -lm -o $(SIM_BIN)

sim: $(SIM_BIN)

# Target cross-compilation (requires arm-none-eabi-gcc + CMSIS device headers)
arm-check:
	$(CC_ARM) $(CFLAGS_ARM) -fsyntax-only $(SRCS) Src/main.c

clean:
	rm -rf build
