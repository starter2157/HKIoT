# Host tests for the hardware-independent parts of the firmware.
#
#     make -C tests          build and run everything
#     make -C tests clean
#
# These tests are an executable specification for the STM32 firmware, written
# before the firmware itself. They compile proto.c and control.c directly, so
# they need those two files to exist under ../EquipmentMonitor/Core/. Write them until the
# tests pass — that is the whole point of them being here first.
#
# Keep both files free of HAL and FreeRTOS includes, or they cannot be built on
# a host at all. The hardware drivers cannot be tested this way; they are
# verified on the bench during bring-up.

CC      ?= cc
CXX     ?= c++
WARN    := -Wall -Wextra -Wpedantic -Werror
CFLAGS  := -std=c11 $(WARN) -g -O1 -I../EquipmentMonitor/Core/Inc
CXXFLAGS := -std=c++17 $(WARN) -g -O1 -I../EquipmentMonitor/Core/Inc -I../esp32 -Iarduino_stub
SRCDIR  := ../EquipmentMonitor/Core/Src

BINS := test_proto test_control test_interop

.PHONY: all run check clean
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

run:
	@if [ ! -f $(SRCDIR)/proto.c ] || [ ! -f $(SRCDIR)/control.c ]; then \
	  echo "No firmware to test yet."; \
	  echo; \
	  echo "These tests expect:"; \
	  echo "  ../EquipmentMonitor/Core/Inc/proto.h    .../Core/Src/proto.c"; \
	  echo "  ../EquipmentMonitor/Core/Inc/control.h  .../Core/Src/control.c"; \
	  echo; \
	  echo "Both must avoid HAL and FreeRTOS includes so they build on a host."; \
	  echo "See docs/PROTOCOL.md for the frame format the tests assert."; \
	  exit 0; \
	fi; \
	$(MAKE) check

check: $(BINS)
	@for t in $(BINS); do echo "== $$t =="; ./$$t || exit 1; echo; done

clean:
	rm -f $(BINS) *.o
	rm -rf *.dSYM
