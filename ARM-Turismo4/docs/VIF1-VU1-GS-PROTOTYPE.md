# VIF1/VU1/GS prototype notes

This prototype layer is an observation and packet-framing step, not a VU1 emulator
or a claim of GT4 rendering support. It is deliberately separated from the
recompiler's integer CPU runtime so parser tests can use synthetic packets.

## Current scope

- VIF1 fixed-size commands, `STCYCL`, `MPG`, `DIRECT`, `MSCAL` and `MSCALF` are
  framed without writing guest or VU memory.
- Standard UNPACK byte lengths are computed with an explicitly supplied CL/WL
  state. The convenience function assumes `(CL, WL) = (1, 1)` only for fixtures;
  the live observer still uses that conditional default, so results from real
  game packets must be treated as provisional until runtime VIF state is traced.
- The VIF1 DMAC observer is opt-in via `PS2_VIF1_TRACE=1`; it currently inspects
  direct mode only. Chain modes are logged as not decoded. It never completes or
  acknowledges DMAC channel 1 and does not execute VIF commands.
- GS remains a basic GLES colored-triangle prototype. This is insufficient for
  GT4: texture formats/CLUT, GS local memory, frame/Z buffers, blending and
  readback are still missing.

## Next implementation gates

1. Capture the CL/WL/VIF register state and chain packets from a legal PAL run;
   replace assumptions with observed preconditions and tests.
2. Implement bounded VIF state updates and UNPACK writes to a separate VU1 data
   memory model; add synthetic tests for fill/skip cycles, masks and formats.
3. Implement a small VU1 interpreter slice and test it against hand-built
   instruction programs before connecting `MSCAL` to it.
4. Capture emitted GIF streams and implement GS register/memory behavior in
   stages, with GLES presenting GS framebuffer state rather than treating
   screen-space vertex coordinates as the frame.

Do not commit disc images, ELF files, captured game packets, or game assets.
