/* ps2rt.h - minimal runtime for code emitted by r5900lift.py.
 * Portable C99. Assumes a little-endian host (x86-64, Android arm64, Switch). */
#ifndef PS2RT_H
#define PS2RT_H
#include <stdint.h>
#include <string.h>
#include <math.h>

typedef uint8_t u8;   typedef int8_t s8;
typedef uint16_t u16; typedef int16_t s16;
typedef uint32_t u32; typedef int32_t s32;
typedef uint64_t u64; typedef int64_t s64;

#define PS2_RAM_SIZE (32u * 1024u * 1024u)

typedef struct { u64 d[2]; } u128;

typedef struct Ctx {
    u128 r[32];
    u64 hi[2], lo[2];
    u8 *ram;
    u8 *spr;
    void *kthread;
    u8 dummy[16];
    u32 f[32];
    u32 facc;
    u32 fcr31;
    u32 cop0[32];
    u32 sa;
} Ctx;

typedef struct { u32 addr; void (*fn)(Ctx *); } PS2FuncEntry;
extern const PS2FuncEntry ps2_func_table[];
extern const u32 ps2_func_count;
extern const u32 ps2_entry_addr;

#define G(n)  (ctx->r[n].d[0])
#define HI    (ctx->hi[0])
#define LO    (ctx->lo[0])
#define F(n)  (ctx->f[n])
#define SX32(x) ((u64)(s64)(s32)(x))

void ps2_dispatch(Ctx *ctx, u32 addr);
void ps2_unimpl(Ctx *ctx, u32 pc, u32 word);
void ps2_syscall(Ctx *ctx, u32 pc);
u8  *ps2_hw_access(Ctx *ctx, u32 addr);

/*
 * ps2_hw_hle.c provides the real implementation on emulator builds.  The weak
 * declaration supplies a host/synthetic-test fallback so ps2rt.c and generated
 * programs link without hardware-emulation sources.  Android keeps the strong
 * HLE implementation and overrides this weak fallback at link time.
 */
#if defined(__GNUC__)
void ps2_hw_on_access(Ctx *ctx, u32 addr, u8 *ptr)
    __attribute__((weak));
#else
void ps2_hw_on_access(Ctx *ctx, u32 addr, u8 *ptr);
#endif

static inline void ps2_break(Ctx *ctx, u32 pc) { ps2_unimpl(ctx, pc, 0x0Du); }

static inline u8 *ps2_ptr(Ctx *ctx, u32 a) {
    u32 p = a & 0x1FFFFFFFu;
    if (p < PS2_RAM_SIZE) return ctx->ram + p;
    if (a - 0x70000000u < 16384u) return ctx->spr + (a - 0x70000000u);
    return ps2_hw_access(ctx, a);
}

static inline u8  ps2_rd8 (Ctx *c, u32 a) { return *ps2_ptr(c, a); }
static inline u16 ps2_rd16(Ctx *c, u32 a) { u16 v; memcpy(&v, ps2_ptr(c, a), 2); return v; }
static inline u32 ps2_rd32(Ctx *c, u32 a) { u32 v; memcpy(&v, ps2_ptr(c, a), 4); return v; }
static inline u64 ps2_rd64(Ctx *c, u32 a) { u64 v; memcpy(&v, ps2_ptr(c, a), 8); return v; }
static inline void ps2_wr8 (Ctx *c, u32 a, u8  v) { *ps2_ptr(c, a) = v; }
static inline void ps2_wr16(Ctx *c, u32 a, u16 v) { memcpy(ps2_ptr(c, a), &v, 2); }
static inline void ps2_wr32(Ctx *c, u32 a, u32 v) { memcpy(ps2_ptr(c, a), &v, 4); }
static inline void ps2_wr64(Ctx *c, u32 a, u64 v) { memcpy(ps2_ptr(c, a), &v, 8); }

static inline u32 ps2_lwl(Ctx *c, u32 a, u32 old) {
    u32 w = ps2_rd32(c, a & ~3u), s = (3 - (a & 3)) * 8;
    return (w << s) | (old & ((1u << s) - 1));
}
static inline u32 ps2_lwr(Ctx *c, u32 a, u32 old) {
    u32 w = ps2_rd32(c, a & ~3u), s = (a & 3) * 8;
    return (w >> s) | (old & ~(0xFFFFFFFFu >> s));
}
static inline void ps2_swl(Ctx *c, u32 a, u32 v) {
    u32 al = a & ~3u, w = ps2_rd32(c, al), s = (3 - (a & 3)) * 8;
    ps2_wr32(c, al, (w & ~(0xFFFFFFFFu >> s)) | (v >> s));
}
static inline void ps2_swr(Ctx *c, u32 a, u32 v) {
    u32 al = a & ~3u, w = ps2_rd32(c, al), s = (a & 3) * 8;
    ps2_wr32(c, al, (w & ~(0xFFFFFFFFu << s)) | (v << s));
}

static inline void ps2_div(Ctx *ctx, u64 a, u64 b) {
    s32 x = (s32)a, y = (s32)b;
    if (y == 0)                       { LO = SX32(x < 0 ? 1 : -1); HI = SX32(x); }
    else if (x == INT32_MIN && y == -1) { LO = SX32(x); HI = 0; }
    else                              { LO = SX32(x / y); HI = SX32(x % y); }
}
static inline void ps2_divu(Ctx *ctx, u64 a, u64 b) {
    u32 x = (u32)a, y = (u32)b;
    if (y == 0) { LO = SX32(-1); HI = SX32(x); }
    else        { LO = SX32(x / y); HI = SX32(x % y); }
}

static inline u64 ps2_ldl(Ctx *c, u32 a, u64 old) {
    u64 w = ps2_rd64(c, a & ~7u); u32 s = (7 - (a & 7)) * 8;
    return (w << s) | (old & ((1ull << s) - 1));
}
static inline u64 ps2_ldr(Ctx *c, u32 a, u64 old) {
    u64 w = ps2_rd64(c, a & ~7u); u32 s = (a & 7) * 8;
    return (w >> s) | (old & ~(~0ull >> s));
}
static inline void ps2_sdl(Ctx *c, u32 a, u64 v) {
    u32 al = a & ~7u, s = (7 - (a & 7)) * 8; u64 w = ps2_rd64(c, al);
    ps2_wr64(c, al, (w & ~(~0ull >> s)) | (v >> s));
}
static inline void ps2_sdr(Ctx *c, u32 a, u64 v) {
    u32 al = a & ~7u, s = (a & 7) * 8; u64 w = ps2_rd64(c, al);
    ps2_wr64(c, al, (w & ~(~0ull << s)) | (v << s));
}

static inline float ps2_f(u32 b) { float v; memcpy(&v, &b, 4); return v; }
static inline u32 ps2_fix(float v) {
    u32 b, e; memcpy(&b, &v, 4); e = (b >> 23) & 0xFFu;
    if (e == 0xFFu) b = (b & 0x80000000u) | 0x7F7FFFFFu;
    else if (e == 0) b &= 0x80000000u;
    return b;
}
static inline u32 ps2_cvtws(float v) {
    if (v >= 2147483648.0f) return 0x7FFFFFFFu;
    if (v <= -2147483648.0f) return 0x80000000u;
    return (u32)(s32)v;
}
static inline void ps2_fc(Ctx *ctx, int c) {
    if (c) ctx->fcr31 |= 0x800000u; else ctx->fcr31 &= ~0x800000u;
}
static inline u32 ps2_cfc1(Ctx *ctx, u32 r) { return r == 31 ? ctx->fcr31 : (r == 0 ? 0x2E00u : 0u); }
static inline void ps2_ctc1(Ctx *ctx, u32 r, u32 v) { if (r == 31) ctx->fcr31 = v; }

static inline u32 ps2_cop0_read(Ctx *c, u32 r) {
    r &= 31;
    if (r == 9) c->cop0[9] += 64;
    if (r == 15) return 0x2E20u;
    return c->cop0[r];
}
static inline void ps2_cop0_write(Ctx *c, u32 r, u32 v) { c->cop0[r & 31] = v; }
static inline void ps2_cop0_ei(Ctx *c) { c->cop0[12] |= 1u; }
static inline void ps2_cop0_di(Ctx *c) { c->cop0[12] &= ~1u; }

static inline void ps2_div1(Ctx *ctx, u64 a, u64 b) {
    s32 x = (s32)a, y = (s32)b;
    if (y == 0)                         { ctx->lo[1] = SX32(x < 0 ? 1 : -1); ctx->hi[1] = SX32(x); }
    else if (x == INT32_MIN && y == -1) { ctx->lo[1] = SX32(x); ctx->hi[1] = 0; }
    else                                { ctx->lo[1] = SX32(x / y); ctx->hi[1] = SX32(x % y); }
}
static inline void ps2_divu1(Ctx *ctx, u64 a, u64 b) {
    u32 x = (u32)a, y = (u32)b;
    if (y == 0) { ctx->lo[1] = SX32(-1); ctx->hi[1] = SX32(x); }
    else        { ctx->lo[1] = SX32(x / y); ctx->hi[1] = SX32(x % y); }
}

void ps2_vu0_lqc2(Ctx *ctx, u32 rt, u32 addr);
void ps2_vu0_sqc2(Ctx *ctx, u32 rt, u32 addr);
void ps2_vu0_macro(Ctx *ctx, u32 word);

#endif
