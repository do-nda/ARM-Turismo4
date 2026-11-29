#define _POSIX_C_SOURCE 200809L
#include "ps2rt.h"
#include <stdio.h>

#if defined(__GNUC__)
__attribute__((weak))
#endif
void ps2_hw_on_access(Ctx *ctx, u32 addr, u8 *ptr) {
    (void)ctx;
    (void)addr;
    (void)ptr;
}
