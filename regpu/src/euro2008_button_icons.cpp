// ReGPU asks the port to paint other button symbols over the game's own when it uploads a texture. UEFA Euro 2008 keeps each button in a small
// file of its own, so nothing is painted here (the ready build exchanges those files).
#include <cstdint>

bool Mk9ButtonIconsPS() { return false; }
uint64_t Mk9ButtonIconsKey() { return 0; }
int Mk9ButtonAtlas(const uint8_t*, uint32_t, uint32_t, uint32_t) { return -1; }
void Mk9PaintButtons(int, uint8_t*, uint32_t) {}
