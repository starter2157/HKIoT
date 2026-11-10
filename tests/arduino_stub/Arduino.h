/*
 * Minimal stand-in for Arduino.h, so esp32/frame.cpp can be compiled on a host
 * and checked against the STM32's proto.c. It provides only what frame.cpp
 * actually uses: fixed-width types, snprintf and the string functions.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
