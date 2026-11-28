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
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", message);
        failures++;
    }
}

static void put32(u8 *p, u32 value) {
    p[0] = (u8)value;
    p[1] = (u8)(value >> 8);
    p[2] = (u8)(value >> 16);
    p[3] = (u8)(value >> 24);
}

static u32 vif(u32 opcode, u32 num, u32 imm) {
    return (opcode << 24) | ((num & 0xFFu) << 16) | (imm & 0xFFFFu);
}

int main(void) {
    u8 packet[64] = {0};
    Ps2Vif1ProbeResult r;
    Ps2Vif1ProbeStatus status;
    u32 at = 0;

    put32(packet + at, vif(0x00, 0, 0)); at += 4;       /* NOP */
    put32(packet + at, vif(0x14, 0, 0x23)); at += 4;    /* MSCAL 0x23 */
    put32(packet + at, vif(0x20, 0, 0)); at += 4;       /* STMASK + one word */
    put32(packet + at, 0x03020100u); at += 4;
    put32(packet + at, vif(0x50, 0, 1)); at += 4;       /* DIRECT, one QW */
    memset(packet + at, 0xA5, 16); at += 16;
    put32(packet + at, vif(0x15, 0, 0x7F)); at += 4;   /* MSCALF 0x7f */
    while (at < sizeof(packet)) { put32(packet + at, 0); at += 4; }

    status = ps2_vif1_probe_packet(packet, sizeof(packet), &r);
    require(status == PS2_VIF1_PROBE_OK, "valid fixed-command packet accepted");
    require(r.mscal_count == 2, "MSCAL and MSCALF are recorded");
    require(r.mscal_targets[0] == 0x23 && r.mscal_targets[1] == 0x7F, "MSCAL immediates are preserved");
    require(r.opcode_count[0x20] == 1 && r.opcode_count[0x50] == 1, "payload commands counted once");
    require(r.consumed_bytes == sizeof(packet), "complete packet is consumed including NOP padding");

    memset(packet, 0, sizeof(packet));
    put32(packet, vif(0x60, 1, 0));
    status = ps2_vif1_probe_packet(packet, 16, &r);
    require(status == PS2_VIF1_PROBE_UNSUPPORTED, "UNPACK is explicitly unsupported in this prototype");
    require(r.consumed_bytes == 0, "unsupported command does not claim payload bytes");

    status = ps2_vif1_probe_packet(packet, 15, &r);
    require(status == PS2_VIF1_PROBE_TRUNCATED, "non-QWC packet length is rejected");

    memset(packet, 0, sizeof(packet));
    put32(packet, vif(0x30, 0, 0));
    status = ps2_vif1_probe_packet(packet, 16, &r);
    require(status == PS2_VIF1_PROBE_TRUNCATED, "truncated fixed payload is rejected");

    if (failures) return 1;
    puts("PASS - VIF1 command probe fixtures");
    return 0;
}
