#ifndef PS2_VIF1_PROBE_H
#define PS2_VIF1_PROBE_H

#include "ps2rt.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PS2_VIF1_MAX_MSCAL 16u

typedef enum {
    PS2_VIF1_PROBE_OK = 0,
    PS2_VIF1_PROBE_TRUNCATED,
    PS2_VIF1_PROBE_UNSUPPORTED
} Ps2Vif1ProbeStatus;

typedef struct {
    Ps2Vif1ProbeStatus status;
    u32 commands;
    u32 consumed_bytes;
    u32 opcode_count[128];
    u32 mscal_targets[PS2_VIF1_MAX_MSCAL];
    u32 mscal_count;
} Ps2Vif1ProbeResult;

/*
 * Inspect one VIF1 payload without changing emulated state. This first prototype
 * frames fixed-size commands and MSCALs; UNPACK/VU execution is intentionally
 * reported as unsupported rather than guessed. `bytes` must be a multiple of 16.
 */
Ps2Vif1ProbeStatus ps2_vif1_probe_packet(const u8 *data, u32 bytes,
                                         Ps2Vif1ProbeResult *result);

/* Optional read-only observer for DMAC channel 1, enabled with PS2_VIF1_TRACE=1. */
void ps2_vif1_observe_dma(Ctx *ctx, u32 channel_base);

#ifdef __cplusplus
}
#endif
#endif
