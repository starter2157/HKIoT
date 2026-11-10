# Host tests for the hardware-independent parts of the firmware.
#
#     make -C tests          build and run everything
#     make -C tests clean
#
# proto.c and control.c deliberately avoid HAL and FreeRTOS so they can be
# compiled here. The drivers (mpu6050, dht11) cannot — they are verified on
# hardware during bring-up.

CC      ?= cc
CXX     ?= c++
WARN    := -Wall -Wextra -Wpedantic -Werror
CFLAGS  := -std=c11 $(WARN) -g -O1 -I../stm32/Core/Inc
CXXFLAGS := -std=c++17 $(WARN) -g -O1 -I../stm32/Core/Inc -I../esp32 -Iarduino_stub
SRCDIR  := ../stm32/Core/Src

BINS := test_proto test_control test_interop

.PHONY: all run clean
all: run

test_proto: test_proto.c $(SRCDIR)/proto.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

test_control: test_control.c $(SRCDIR)/control.c $(SRCDIR)/proto.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

# Compiles the STM32's proto.c and the ESP32's frame.cpp into one binary and
# feeds each one's output to the other, so the two implementations of
# docs/PROTOCOL.md cannot drift apart unnoticed.
test_interop: test_interop.cpp $(SRCDIR)/proto.c ../esp32/frame.cpp
	$(CXX) $(CXXFLAGS) -c test_interop.cpp -o test_interop_main.o
	$(CXX) $(CXXFLAGS) -c ../esp32/frame.cpp -o frame.o
	$(CC) $(CFLAGS) -c $(SRCDIR)/proto.c -o proto.o
	$(CXX) -o $@ test_interop_main.o frame.o proto.o

run: $(BINS)
	@for t in $(BINS); do echo "== $$t =="; ./$$t || exit 1; echo; done

clean:
	rm -f $(BINS) *.o
	rm -rf *.dSYM
