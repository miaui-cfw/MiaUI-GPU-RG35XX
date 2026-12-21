ifeq (,$(CROSS_COMPILE))
$(error missing CROSS_COMPILE for this toolchain)
endif

# ringlog: no libc, own _start (see ringlog.c); static, stripped, a few KB
TARGET = ringlog

CC = $(CROSS_COMPILE)gcc
CFLAGS = -Os -marm -mcpu=cortex-a9 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-asynchronous-unwind-tables -Wall -Wextra
LDFLAGS = -nostdlib -static -Wl,--gc-sections -Wl,--build-id=none -s

all:
	$(CC) $(TARGET).c -o $(TARGET).elf $(CFLAGS) $(LDFLAGS)
clean:
	rm -f $(TARGET).elf
