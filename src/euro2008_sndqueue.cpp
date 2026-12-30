// [sndqueue] The sound engine's command queue has no end check (WC2010 chat, 24 Dec 2026; EA_FOOTBALL_ONLINE.md 11 point 13): every sound call of
// the game appends a command (function, parameters) at queue + used, the mixer's turn runs them all and sets used to 0. On a console the mixer
// comes every few ms; on a busy PC it comes late, the queue runs over its end into the next block of the sound memory, and the mixer calls whatever
// stands there ("Call to invalid or unregistered function").
// Euro 2008 has the same code with smaller offsets (found 26 Dec by its 20 writers, "lwz 180; lwz 32; add; stw 180", e.g. sub_82AE3778):
// +32 queue, +176 size, +180 used, +184 the most used so far. Here: a queue of our own of 4 MB right after the sound system is made
// (FIFA 08, same offsets: about 200 KB a second, 1 MB ran over too when the mixer came 6 s late).
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <cstdint>

namespace {
constexpr uint32_t kQueue = 32, kSize = 176, kUsed = 180, kMost = 184, kOurs = 0x400000;
uint32_t Get(uint8_t* base, uint32_t a) { return __builtin_bswap32(*reinterpret_cast<volatile uint32_t*>(base + a)); }
void Set(uint8_t* base, uint32_t a, uint32_t v) { *reinterpret_cast<volatile uint32_t*>(base + a) = __builtin_bswap32(v); }
uint32_t g_old_size = 0;
}  // namespace

REX_EXTERN(__imp__sub_82AE4120);  // makes the sound system (r3 allocator, r4 bytes for the queue) -> r3 object, 0 = no memory
REX_EXTERN(sub_82AE4120) {
  const uint32_t size = ctx.r4.u32;
  __imp__sub_82AE4120(ctx, base);
  const uint32_t snd = ctx.r3.u32;
  if (!snd || Get(base, snd + kUsed) || Get(base, snd + kSize) != size || size >= kOurs) return;
  static uint32_t ours = 0;  // kept for good: a second sound system (after a shutdown) uses it again
  if (!ours) ours = REX_KERNEL_MEMORY()->SystemHeapAlloc(kOurs, 128);
  if (!ours) {
    REXLOG_WARN("[sndqueue] no memory, the game's queue of {} bytes stays", size);
    return;
  }
  g_old_size = size;
  REXLOG_INFO("[sndqueue] sound commands: {} bytes at {:08X} instead of {} at {:08X}", kOurs, ours, size, Get(base, snd + kQueue));
  Set(base, snd + kQueue, ours);
  Set(base, snd + kSize, kOurs);
}

REX_EXTERN(__imp__sub_82AE43C8);  // the mixer's turn (r3 object): runs the commands
REX_EXTERN(sub_82AE43C8) {
  static uint32_t said = 0;
  const uint32_t snd = ctx.r3.u32;
  __imp__sub_82AE43C8(ctx, base);
  const uint32_t most = Get(base, snd + kMost);
  if (g_old_size && most > g_old_size && most > said + 0x8000) {
    said = most;
    REXLOG_WARN("[sndqueue] {} bytes of commands waited for the mixer (the game's own queue: {})", most, g_old_size);
  }
}
