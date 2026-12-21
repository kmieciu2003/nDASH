#pragma once
#include <stddef.h>
#include <stdint.h>

// memcpy() that ORs every 32-bit word (two RGB565 pixels) with a mask. n is a multiple of 32, the pointers are
// aligned to 4. In IRAM: it runs in the interrupt of the RGB panel.
void lnd_tint_copy(void *dst, const void *src, size_t n, uint32_t mask);
