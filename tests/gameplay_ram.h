// Test the real hooks with synthetic 32-bit guest addresses. No game or SDK needed.
#include "hle.h"
extern uint8_t *guest_bytes;
#undef G2H
#define G2H(a) ((void *)(guest_bytes + ((uint32_t)(a) & 0x03ffffffu)))
// Suppress the SDK import table so unused HID handlers can be stripped.
#undef HLE_FUNC
#define HLE_FUNC(sym, fn) static void fn(Cpu *c)
