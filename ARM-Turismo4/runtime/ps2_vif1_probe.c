#define _POSIX_C_SOURCE 200809L
#include "ps2_vif1_probe.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __ANDROID__
#include <android/log.h>
#define VIF_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GT4Recomp", __VA_ARGS__)
#define VIF_LOGW(...) __android_log_print(ANDROID_LOG_WARN, "GT4Recomp", __VA_ARGS__)
#else
#define VIF_LOGI(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)
#define VIF_LOGW(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)
#endif

static u32 read_le32(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static int has_bytes(u32 at, u32 count, u32 total) {
    return at <= total && count <= total - at;
}

Ps2Vif1ProbeStatus ps2_vif1_probe_packet(const u8 *data, u32 bytes,
                                         Ps2Vif1ProbeResult *result) {
    u32 at = 0;
    if (!result) return PS2_VIF1_PROBE_UNSUPPORTED;
    memset(result, 0, sizeof(*result));
    result->status = PS2_VIF1_PROBE_OK;
    if ((!data && bytes) || (bytes & 15u)) {
        result->status = PS2_VIF1_PROBE_TRUNCATED;
        return result->status;
    }

    while (at < bytes) {
        u32 word, imm, num, opcode, payload = 0;
        if (!has_bytes(at, 4u, bytes)) {
            result->status = PS2_VIF1_PROBE_TRUNCATED;
            break;
        }
        word = read_le32(data + at);
        imm = word & 0xFFFFu;
        num = (word >> 16) & 0xFFu;
        opcode = (word >> 24) & 0x7Fu;
        at += 4u;
        result->commands++;
        result->opcode_count[opcode]++;

        if (opcode >= 0x60u) {
            /* VIF UNPACK payload sizing depends on format and CL/WL state. */
            result->status = PS2_VIF1_PROBE_UNSUPPORTED;
            break;
        }

        switch (opcode) {
        case 0x00: /* NOP */
        case 0x01: /* STCYCL */
        case 0x02: /* OFFSET */
        case 0x03: /* BASE */
        case 0x04: /* ITOP */
        case 0x05: /* STMOD */
        case 0x06: /* MSKPATH3 */
        case 0x07: /* MARK */
        case 0x10: /* FLUSHE */
        case 0x11: /* FLUSH */
        case 0x13: /* FLUSHA */
        case 0x17: /* MSCNT */
            break;
        case 0x14: /* MSCAL */
        case 0x15: /* MSCALF */
            if (result->mscal_count < PS2_VIF1_MAX_MSCAL)
                result->mscal_targets[result->mscal_count] = imm & 0xFFFFu;
            result->mscal_count++;
            break;
        case 0x20: /* STMASK */
            payload = 4u;
            break;
        case 0x30: /* STROW */
        case 0x31: /* STCOL */
            payload = 16u;
            break;
        case 0x4A: /* MPG: NUM micro-instructions, two 32-bit words each. */
            payload = (num ? num : 256u) * 8u;
            break;
        case 0x50: /* DIRECT */
        case 0x51: /* DIRECTHL: immediate is a QWC count. */
            payload = (imm ? imm : 65536u) * 16u;
            break;
        default:
            result->status = PS2_VIF1_PROBE_UNSUPPORTED;
            break;
        }
        if (result->status != PS2_VIF1_PROBE_OK) break;
        if (!has_bytes(at, payload, bytes)) {
            result->status = PS2_VIF1_PROBE_TRUNCATED;
            break;
        }
        at += payload;
        result->consumed_bytes = at;
    }
    if (result->status == PS2_VIF1_PROBE_OK) result->consumed_bytes = at;
    return result->status;
}

static int trace_enabled(void) {
    const char *value = getenv("PS2_VIF1_TRACE");
    return value && value[0] == '1' && value[1] == '\0';
}

/*
 * Initial observer supports direct DMA mode only. Chain modes are left untouched
 * for now: correct CALL/RET and scratchpad address handling needs its own tested
 * implementation. This function never acknowledges or mutates a DMAC register.
 */
void ps2_vif1_observe_dma(Ctx *ctx, u32 channel_base) {
    u32 chcr, madr, qwc, mode;
    Ps2Vif1ProbeResult result;
    Ps2Vif1ProbeStatus status;
    if (!ctx || !trace_enabled()) return;
    chcr = ps2_rd32(ctx, channel_base + 0x00u);
    madr = ps2_rd32(ctx, channel_base + 0x10u);
    qwc = ps2_rd32(ctx, channel_base + 0x20u) & 0xFFFFu;
    mode = (chcr >> 2) & 3u;
    if (mode != 0u) {
        VIF_LOGI("VIF1 probe: chain mode=%u madr=%08x qwc=%u (not decoded yet)", mode, madr, qwc);
        return;
    }
    if (!qwc || qwc > 0x10000u) return;
    status = ps2_vif1_probe_packet(ps2_ptr(ctx, madr), qwc * 16u, &result);
    VIF_LOGI("VIF1 probe: direct qwc=%u bytes=%u status=%u commands=%u mscal=%u",
             qwc, qwc * 16u, (unsigned)status, result.commands, result.mscal_count);
    if (result.mscal_count) {
        u32 i, n = result.mscal_count < PS2_VIF1_MAX_MSCAL ? result.mscal_count : PS2_VIF1_MAX_MSCAL;
        for (i = 0; i < n; ++i)
            VIF_LOGI("VIF1 probe: MSCAL[%u] entry_qword=0x%03x", i, result.mscal_targets[i]);
    }
    if (status != PS2_VIF1_PROBE_OK)
        VIF_LOGW("VIF1 probe stopped at byte %u (UNPACK/unknown command or malformed payload)",
                 result.consumed_bytes);
}
