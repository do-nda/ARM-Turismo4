#include "../runtime/ps2_vif1_probe.h"

#include <stdio.h>
#include <string.h>

/* The parser tests do not exercise the hardware observer. */
void ps2_hw_on_access(Ctx *ctx, u32 addr, u8 *ptr) {
    (void)ctx; (void)addr; (void)ptr;
}
u8 *ps2_hw_access(Ctx *ctx, u32 addr) {
    (void)addr;
    return ctx->dummy;
}

static int failures;
static void require(int ok, const char *message) {
    if (!ok) { fprintf(stderr, "FAIL: %s\n", message); failures++; }
}
static void put32(u8 *p, u32 value) {
    p[0] = (u8)value; p[1] = (u8)(value >> 8);
    p[2] = (u8)(value >> 16); p[3] = (u8)(value >> 24);
}
static u32 vif(u32 opcode, u32 num, u32 imm) {
    return (opcode << 24) | ((num & 0xFFu) << 16) | (imm & 0xFFFFu);
}

int main(void) {
    u8 packet[128] = {0};
    Ps2Vif1ProbeResult r;
    Ps2Vif1ProbeStatus status;
    u32 at = 0;

    put32(packet + at, vif(0x00, 0, 0)); at += 4;
    put32(packet + at, vif(0x14, 0, 0x23)); at += 4;
    put32(packet + at, vif(0x20, 0, 0)); at += 4;
    put32(packet + at, 0x03020100u); at += 4;
    put32(packet + at, vif(0x50, 0, 1)); at += 4;
    memset(packet + at, 0xA5, 16); at += 16;
    put32(packet + at, vif(0x15, 0, 0x7F)); at += 4;
    while (at < 64) { put32(packet + at, 0); at += 4; }

    status = ps2_vif1_probe_packet(packet, 64, &r);
    require(status == PS2_VIF1_PROBE_OK, "valid fixed-command packet accepted");
    require(r.mscal_count == 2, "MSCAL and MSCALF recorded");
    require(r.mscal_targets[0] == 0x23 && r.mscal_targets[1] == 0x7F, "MSCAL immediates preserved");
    require(r.consumed_bytes == 64, "full packet consumed");

    /* V3-32 UNPACK of two vectors: 24 source bytes, padded to a QWC. */
    memset(packet, 0, sizeof(packet));
    put32(packet, vif(0x68, 2, 0x12));
    status = ps2_vif1_probe_packet(packet, 32, &r);
    require(status == PS2_VIF1_PROBE_OK, "V3-32 UNPACK frame accepted under CL/WL=1/1");
    require(r.unpack_count == 1 && r.unpack_source_vectors == 2, "UNPACK vectors counted");
    require(r.unpack_source_bytes == 24 && r.unpack_destination_vectors == 2, "UNPACK source and destination sizes");
    require(r.last_unpack_address == 0x12, "UNPACK VU destination address extracted");

    /* STCYCL CL=2, WL=4: five destination rows consume three source vectors. */
    memset(packet, 0, sizeof(packet));
    put32(packet, vif(0x01, 0, 0x0402));
    put32(packet + 4, vif(0x68, 5, 0));
    status = ps2_vif1_probe_packet_cycle(packet, 48, 1, 1, &r);
    require(status == PS2_VIF1_PROBE_OK, "fill-cycle UNPACK accepted with explicit STCYCL");
    require(r.cycle_cl == 2 && r.cycle_wl == 4, "STCYCL updates CL/WL state");
    require(r.last_unpack_source_vectors == 3 && r.last_unpack_destination_vectors == 5,
            "fill cycle separates source and destination vector counts");
    require(r.last_unpack_source_bytes == 36, "fill-cycle source byte count is padded to word boundary");

    /* MPG NUM=2 carries 16 bytes of microcode. */
    memset(packet, 0, sizeof(packet));
    put32(packet, vif(0x4A, 2, 0));
    status = ps2_vif1_probe_packet(packet, 32, &r);
    require(status == PS2_VIF1_PROBE_OK && r.mpg_commands == 1 && r.mpg_micro_instructions == 2,
            "MPG microprogram upload is framed");

    memset(packet, 0, sizeof(packet));
    put32(packet, vif(0x60, 1, 0));
    status = ps2_vif1_probe_packet(packet, 16, &r);
    require(status == PS2_VIF1_PROBE_UNSUPPORTED, "unqualified V1-32 UNPACK is rejected");
    require(r.consumed_bytes == 0, "unsupported command claims no payload");
    require(ps2_vif1_probe_packet(packet, 15, &r) == PS2_VIF1_PROBE_TRUNCATED,
            "non-QWC packet length rejected");

    memset(packet, 0, sizeof(packet));
    put32(packet, vif(0x30, 0, 0));
    require(ps2_vif1_probe_packet(packet, 16, &r) == PS2_VIF1_PROBE_TRUNCATED,
            "truncated fixed payload rejected");
    require(ps2_vif1_probe_packet_cycle(packet, 16, 0, 1, &r) == PS2_VIF1_PROBE_UNSUPPORTED,
            "zero initial cycle rejected explicitly");

    if (failures) return 1;
    puts("PASS - VIF1 command framing fixtures");
    return 0;
}
