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

static u32 align4(u32 n) { return (n + 3u) & ~3u; }

static Ps2Vif1ProbeStatus unpack_payload_size(u32 opcode, u32 num, u32 imm,
                                              u32 cl, u32 wl,
                                              u32 *source_vectors,
                                              u32 *destination_vectors,
                                              u32 *payload_bytes) {
    u32 count = num ? num : 256u;
    u32 vn = ((opcode >> 2) & 3u) + 1u;
    u32 vl = opcode & 3u;
    u32 consumed_vectors = count;
    u32 bits_per_component;
    u64 total_bits;

    if (!cl || !wl) return PS2_VIF1_PROBE_UNSUPPORTED;
    /* V4-5 is a packed 16-bit vector; other VL=3 variants are not qualified. */
    if (vl == 3u) {
        if (vn != 4u) return PS2_VIF1_PROBE_UNSUPPORTED;
        bits_per_component = 4u; /* four packed 4-bit colour lanes: two bytes */
        vn = 4u;
        consumed_vectors = count;
        total_bits = (u64)count * 16u;
    } else {
        bits_per_component = 32u >> vl;
        if (wl > cl) {
            consumed_vectors = 0;
            for (u32 row = 0; row < count; ++row)
                if ((row % wl) < cl) ++consumed_vectors;
        }
        total_bits = (u64)consumed_vectors * vn * bits_per_component;
    }

    if (total_bits > 0xFFFFFFFFull * 8ull) return PS2_VIF1_PROBE_UNSUPPORTED;
    *source_vectors = consumed_vectors;
    *destination_vectors = count;
    *payload_bytes = align4((u32)((total_bits + 7u) / 8u));
    (void)imm; /* Address, mask and mode do not alter input byte count. */
    return PS2_VIF1_PROBE_OK;
}

Ps2Vif1ProbeStatus ps2_vif1_probe_packet_cycle(const u8 *data, u32 bytes,
                                                u32 initial_cl, u32 initial_wl,
                                                Ps2Vif1ProbeResult *result) {
    u32 at = 0, cl = initial_cl, wl = initial_wl;
    if (!result) return PS2_VIF1_PROBE_UNSUPPORTED;
    memset(result, 0, sizeof(*result));
    result->status = PS2_VIF1_PROBE_OK;
    result->cycle_cl = cl;
    result->cycle_wl = wl;
    if ((!data && bytes) || (bytes & 15u)) {
        result->status = PS2_VIF1_PROBE_TRUNCATED;
        return result->status;
    }
    if (!cl || !wl || cl > 255u || wl > 255u) {
        result->status = PS2_VIF1_PROBE_UNSUPPORTED;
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
            u32 src_vectors, dst_vectors;
            Ps2Vif1ProbeStatus unpack_status = unpack_payload_size(
                opcode, num, imm, cl, wl, &src_vectors, &dst_vectors, &payload);
            if (unpack_status != PS2_VIF1_PROBE_OK) {
                result->status = unpack_status;
                break;
            }
            result->unpack_count++;
            result->unpack_source_vectors += src_vectors;
            result->unpack_source_bytes += payload;
            result->unpack_destination_vectors += dst_vectors;
            result->last_unpack_address = imm & 0x3FFu;
            result->last_unpack_source_vectors = src_vectors;
            result->last_unpack_source_bytes = payload;
            result->last_unpack_destination_vectors = dst_vectors;
        } else {
            switch (opcode) {
            case 0x00: /* NOP */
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
            case 0x01: /* STCYCL */
                cl = imm & 0xFFu;
                wl = (imm >> 8) & 0xFFu;
                if (!cl || !wl) result->status = PS2_VIF1_PROBE_UNSUPPORTED;
                result->cycle_cl = cl;
                result->cycle_wl = wl;
                break;
            case 0x14: /* MSCAL */
            case 0x15: /* MSCALF */
                if (result->mscal_count < PS2_VIF1_MAX_MSCAL)
                    result->mscal_targets[result->mscal_count] = imm;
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
                result->mpg_commands++;
                result->mpg_micro_instructions += num ? num : 256u;
                break;
            case 0x50: /* DIRECT */
            case 0x51: /* DIRECTHL: immediate is a QWC count. */
                payload = (imm ? imm : 65536u) * 16u;
                break;
            default:
                result->status = PS2_VIF1_PROBE_UNSUPPORTED;
                break;
            }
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

Ps2Vif1ProbeStatus ps2_vif1_probe_packet(const u8 *data, u32 bytes,
                                         Ps2Vif1ProbeResult *result) {
    return ps2_vif1_probe_packet_cycle(data, bytes, 1u, 1u, result);
}

static int trace_enabled(void) {
    const char *value = getenv("PS2_VIF1_TRACE");
    return value && value[0] == '1' && value[1] == '\0';
}

/* This initial observer handles direct DMA only; it never mutates guest state. */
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
    VIF_LOGI("VIF1 probe: direct qwc=%u status=%u commands=%u unpack=%u vectors=%u/%u bytes=%u mscal=%u mpg=%u",
             qwc, (unsigned)status, result.commands, result.unpack_count,
             result.unpack_source_vectors, result.unpack_destination_vectors,
             result.unpack_source_bytes, result.mscal_count, result.mpg_micro_instructions);
    if (result.mscal_count) {
        u32 i, n = result.mscal_count < PS2_VIF1_MAX_MSCAL ? result.mscal_count : PS2_VIF1_MAX_MSCAL;
        for (i = 0; i < n; ++i)
            VIF_LOGI("VIF1 probe: MSCAL[%u] entry_qword=0x%03x", i, result.mscal_targets[i]);
    }
    if (status != PS2_VIF1_PROBE_OK)
        VIF_LOGW("VIF1 probe stopped at byte %u (unsupported command or malformed payload)", result.consumed_bytes);
}
