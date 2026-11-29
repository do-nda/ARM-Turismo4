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
    /* Conditional framing summaries; no VU data memory is written. */
    u32 unpack_count;
    u32 unpack_source_vectors;
    u32 unpack_source_bytes;
    u32 unpack_destination_vectors;
    u32 last_unpack_address;
    u32 last_unpack_source_vectors;
    u32 last_unpack_source_bytes;
    u32 last_unpack_destination_vectors;
    u32 mpg_commands;
    u32 mpg_micro_instructions;
    u32 cycle_cl;
    u32 cycle_wl;
} Ps2Vif1ProbeResult;

/*
 * Frame a VIF1 payload without changing emulated state. Standard UNPACK forms,
 * fixed-size commands, MPG and MSCAL are measured. This does not execute VIF or
 * VU instructions. The caller must supply the incoming CL/WL state; unsupported
 * packed forms and invalid cycle state are reported rather than guessed.
 */
Ps2Vif1ProbeStatus ps2_vif1_probe_packet_cycle(const u8 *data, u32 bytes,
                                                u32 initial_cl, u32 initial_wl,
                                                Ps2Vif1ProbeResult *result);

/* Convenience wrapper for synthetic packets only; assumes CL=WL=1. */
Ps2Vif1ProbeStatus ps2_vif1_probe_packet(const u8 *data, u32 bytes,
                                         Ps2Vif1ProbeResult *result);

/* Optional read-only observer for DMAC channel 1, enabled with PS2_VIF1_TRACE=1. */
void ps2_vif1_observe_dma(Ctx *ctx, u32 channel_base);

#ifdef __cplusplus
}
#endif
#endif
