// Frame-rate hooks for UEFA Euro 2008.
//
// sub_825C15A0 switches the D3D present interval (sub_826B1CD0: 0 immediate, 1 every vblank,
// 2 every second vblank) to 2 while one of its presentation flags is set (cutscenes, set pieces:
// kick-off walk-out, corners, free kicks) and back to 1 afterwards. On the Xbox 360 that held those
// scenes at 30 fps. The match simulation is time-based (it ran at normal speed uncapped on Xenos),
// so presenting every vblank only makes those scenes smoother.

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include <atomic>

REXCVAR_DEFINE_BOOL(euro2008_60fps_cutscenes, true, "Game",
                    "Keep cutscenes and set pieces at the full frame rate instead of the console's "
                    "30 fps (present interval 2)");

// r4 = present interval the game asks for (2) at 0x825C16F4.
void EuroCutscenePresentHook(PPCRegister& r4) {
  static std::atomic<bool> logged{false};
  if (!REXCVAR_GET(euro2008_60fps_cutscenes)) return;
  if (!logged.exchange(true, std::memory_order_relaxed))
    REXLOG_INFO("[fps] cutscene asked for present interval {}; keeping 1", r4.u32);
  r4.u64 = 1;
}

// r4 = the frame limit (fps) sub_8227DCA0 asks sub_82276008 to wait for in presentation scenes (40).
void EuroCutsceneLimitHook(PPCRegister& r4) {
  if (!REXCVAR_GET(euro2008_60fps_cutscenes)) return;
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true, std::memory_order_relaxed))
    REXLOG_INFO("[fps] cutscene frame limit {} fps lifted (ReGPU's frame cap sets the rate)", r4.u32);
  r4.u64 = 1000;
}

// [goalnets] the "goal nets disabled" byte reads 0 (see the toml), unless euro2008_goal_nets=false.
REXCVAR_DEFINE_BOOL(euro2008_goal_nets, true, "Euro2008", "Draw the goal nets (the game's DISABLE_GOALNET default is on)");
void EuroGoalNetsHook(PPCRegister& r11) {
  static std::atomic<int> n{0};
  if (n++ % 600 == 0) REXLOG_INFO("[goalnets] disabled byte {} (#{})", r11.u32, n.load());
  if (REXCVAR_GET(euro2008_goal_nets)) r11.u64 = 0;
}
