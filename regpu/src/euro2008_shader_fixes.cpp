// UEFA Euro 2008: fixes to the game's own shaders on ReGPU (Host::rewriteShader). [bigscreen] (26 Dec 2026, from FIFA 08's fifa08_shader_fixes.cpp,
// GRAPHICS.md 44). The stadium screens: the picture times a small tile of red, green and blue lamps, repeated over the screen. The game reads that
// tile at a fixed mip level, so on any screen further away than a few metres one pixel hits one lamp by chance: coloured stripes that crawl with
// the camera instead of the picture. From about eight pixels a tile on, the lamps melt into the tile's average.
#include <cstdint>
#include <string>

#include "regpu/regpu.h"

// [wide] (29 Dec 2026, after FIFA 09's fifa09_shader_fixes.cpp) On a screen wider than 16:9 the menus, the score and the names stay in the 16:9 middle (Host::wideHud).
constexpr uint64_t kFill = 0xb28422d99c167367ull;     // plain fills
constexpr uint64_t kPicture = 0xbc940ffa73777097ull;  // pictures
constexpr uint64_t kLetters = 0xb6470707b604295dull;  // letters
// The marks over the players (chosen player, off-screen arrows) and the radar, one picture a draw. The game places the marks with the match camera, which is as wide as the
// screen (src/euro2008_wide.cpp): they are where they belong and only their own width is narrowed; the radar and its dots go to the 16:9 middle with the rest.
constexpr uint64_t kMarks = 0x6a92785719e69132ull;

namespace
{
uint32_t PictureSize() { return regpu::DrawRegister(0x4802); }   // of the draw's first texture: width - 1 (13 bits), height - 1 (13 bits)
}

// Asked for every flat draw, in order, on the thread that draws. The menus' background is fills too: a frame begins with them and with the background's pictures (the mountains 720x568 and
// a sheet of 1268x628 cut in slices); from the sheet's second slice on, or from the first letter or small picture, fills belong to a panel. Copies of the screen (1280x720) fill the width as well.
bool Euro2008IsHud(uint64_t vs)
{
    constexpr uint64_t kFrameEnd = 0x2fe309ee34c62d1full;   // the 24 small draws that end every frame
    constexpr uint64_t kScene = 0xcae5a36411b52387ull;      // the match's full-screen steps (bloom, colours): no menu background in this frame
    static int background = 2;                               // slices of the sheet until the panels begin
    static bool panels = false;                              // a big picture after the first letter is a panel's too (the flags at the team select)
    if (vs == kFrameEnd)
    {
        background = 2;
        panels = false;
    }
    else if (vs == kScene)
        background = 0;
    else if (vs == kLetters)
    {
        background = 0;
        panels = true;
    }
    else if (vs == kPicture)
    {
        const uint32_t size = PictureSize(), width = (size & 0x1FFF) + 1, height = ((size >> 13) & 0x1FFF) + 1;
        if (width >= 700 && height >= 512 && !panels)
        {
            if (width >= 1024 && background > 0)
                --background;
            return false;
        }
        background = 0;
        panels = true;
    }
    return vs == kLetters || vs == kPicture || (vs == kFill && !background);
}

bool Euro2008IsMark(uint64_t vs)   // by the picture's size: the pitch is 256x128, its dots 16x16
{
    if (vs != kMarks)
        return false;
    const uint32_t width = (PictureSize() & 0x1FFF) + 1;
    return width > 16 && width < 256;
}

static uint32_t WideVertexShader(uint64_t hash, std::string& hlsl)
{
    if (hash != kFill && hash != kMarks && hash != kPicture && hash != kLetters)
        return 0;
    const std::string head = "void GuestVS(uint vindex, out float4 opos, out float4 o[16], out float4 opts)\n{";
    const size_t at = hlsl.find(head);
    const size_t end = at == std::string::npos ? at : hlsl.find("\n}", at);
    if (end == std::string::npos)
        return 0;
    if (hash == kPicture || hash == kLetters)
    {
        // what the game keeps ready outside the 16:9 screen (button pictures of the replay's bar) must not stand in the wider one: no further than the edge, where it has no width
        hlsl.insert(end, "\n    if (vwide.x < 0.999) opos.x = clamp(opos.x, -abs(opos.w), abs(opos.w));");
        return 0;
    }
    if (hash == kFill)
    {
        // a fill that reaches the edge of the 16:9 screen (dark layers, fades) goes on to the wider one's; not a bright one (the white under a video)
        hlsl.insert(end, "\n    if (abs(opos.x) >= 0.99 * abs(opos.w)) opos.x = dot(o[0].xyz, 1.0) < 1.5 ? opos.x / vwide.x : clamp(opos.x, -abs(opos.w), abs(opos.w));");
        return 0;
    }
    hlsl.insert(end, R"(
    if (vuser[0].x > 0.0)
    {
        float middle = 0;
        [unroll] for (int i = 0; i < 4; i++) middle += VFetch(95, float((vindex & ~3u) + uint(i)), 5, 0, 37, true, false).x * 0.25;
        opos.x += (r2.x - middle) * vc[0].z * (vuser[0].x - 1.0);
    })");
    return 1;
}

uint32_t Euro2008RewriteShader(uint64_t hash, std::string& hlsl, bool pixel)
{
    if (!pixel)
        return WideVertexShader(hash, hlsl);
    if (hash != 0xe4301ac7de390595ull)
        return 0;
    const size_t at = hlsl.find("t = TFetch(2, float3(r0.z, r0.w, r0.z)");
    const size_t end = at == std::string::npos ? at : hlsl.find(';', at);
    if (end == std::string::npos)
        return 0;
    hlsl.insert(end + 1, R"(
      const float2 lampsPerPixel = fwidth(r0.zw);
      const float melt = smoothstep(0.12, 0.30, max(lampsPerPixel.x, lampsPerPixel.y));
      if (melt > 0.0)
      {
          float4 mean = 0;
          [unroll] for (int i = 0; i < 16; i++)
              mean += TFetch(2, float3((i % 4 + 0.5) * 0.25, (i / 4 + 0.5) * 0.25, 0), false, false, 2.0, float2(0, 0));
          t = lerp(t, mean / 16.0, melt);
      }
)");
    return 0;
}
