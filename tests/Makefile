# Host tests for the hardware-independent parts of the firmware.
#
#     make -C tests          build and run everything
#     make -C tests clean
#
# proto.c and control.c deliberately avoid HAL and FreeRTOS so they can be
# compiled here. The drivers (mpu6050, dht11) cannot — they are verified on
# hardware during bring-up.

CC     ?= cc
CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -Werror -g -O1 -I../stm32/Core/Inc
SRCDIR := ../stm32/Core/Src

BINS := test_proto test_control

.PHONY: all run clean
all: run

test_proto: test_proto.c $(SRCDIR)/proto.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

test_control: test_control.c $(SRCDIR)/control.c $(SRCDIR)/proto.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

run: $(BINS)
	@for t in $(BINS); do echo "== $$t =="; ./$$t || exit 1; echo; done

clean:
	rm -f $(BINS)
