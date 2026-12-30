// [fencewait] + [nospin] (26 Dec 2026, from FIFA 08's fifa08_waits.cpp; GRAPHICS.md 56 and 60). Two threads waited in loops that never sleep, a
// whole core each: D3D's wait for the graphics card (sub_82264388) and the main loop's limiter (sub_82276008: reads the time base until
// [r3+0] + [r3+24] / r4). Both sleep now; the game's own checks run as before. The first needs ReGPU nobk-d3d12 (nobk_regpu_wait_write); with
// an older ReGPU it does nothing and the log says "[fencewait] not in this renderer".
#include <rex/cvar.h>
#include <rex/logging.h>

#include "nobk_fps.h"

REXCVAR_DEFINE_BOOL(nobk_fence_sleep, true, "Nobk", "The render thread sleeps while it waits for the graphics card instead of burning a core");
REXCVAR_DEFINE_BOOL(nobk_limiter_sleep, true, "Nobk", "The main loop's limiter sleeps instead of burning a core");

NOBK_FENCE_WAIT(sub_82264388, 10896, 8)

namespace {
uint64_t Load64(uint8_t* base, uint32_t a) {
  return __builtin_bswap64(*reinterpret_cast<volatile uint64_t*>(base + a + (a >= 0xE0000000u ? 0x1000u : 0u)));
}
}  // namespace

// [novblank] (GRAPHICS.md 56) sub_826B1CD0 is the game's "set present interval" (r4): 1 = the picture waits for the console's next vblank. ReGPU's
// cap (the Frame rate row) and VSync set the pace here, so that wait only costs time: menus stopped at ~92 of 240. 0 = at once.
REXCVAR_DEFINE_BOOL(euro2008_no_vblank_wait, true, "Euro2008", "The game does not wait for the console's vblank; the Frame rate row and VSync set the pace");
REX_EXTERN(__imp__sub_826B1CD0);
REX_EXTERN(sub_826B1CD0) {
  static bool logged = false;
  if (!logged) { logged = true; REXLOG_INFO("[novblank] the game asked for present interval {}: {}", ctx.r4.u32, REXCVAR_GET(euro2008_no_vblank_wait) ? "no wait" : "kept"); }
  if (REXCVAR_GET(euro2008_no_vblank_wait)) ctx.r4.u64 = 0;
  __imp__sub_826B1CD0(ctx, base);
}

REX_EXTERN(__imp__sub_82276008);
REX_EXTERN(sub_82276008) {
  if (ctx.r4.s32 == 200) ctx.r4.s64 = 1000;  // [cap200] the main loop's own ceiling; the Frame rate row goes to 240
  const int64_t rate = ctx.r4.s32;
  if (rate > 0 && REXCVAR_GET(nobk_limiter_sleep)) {
    const uint32_t t = ctx.r3.u32;
    nobk::fps::SleepUntilTicks(uint64_t(int64_t(Load64(base, t + 24)) / rate) + Load64(base, t));
  }
  __imp__sub_82276008(ctx, base);
}
