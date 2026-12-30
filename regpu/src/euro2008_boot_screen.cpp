// MK9: the screen ReGPU shows while it compiles the shaders on the first start (Host::bootScreen): 1280x720
// RGBA8, drawn with GDI in the NOBK.Online look (the pre-game window's colours and fonts: Barlow Condensed
// ExtraBold and Cinzel ExtraBold from <mk9.exe folder>\fonts, OFL).
// [mk9bootsharp] Drawn at the output's 16:9 size through Host::bootScreenSized:
// the layout below is written for 1280x720 and scaled (S()), fonts at the real pixel size.
// [mk9bootart] With the player's game files at hand: the MORTAL KOMBAT title shot of the opening movie (Game\Movies\mk001_002_003.wmv at 0:16) behind the
// progress, and the movie's first 75 s of sound (English track) as music, looped, fading out when the work is
// done (Host::bootScreenEnd). Both are read at run time through Media Foundation; nothing of the game is shipped.
// Without the file (a disc image, a missing codec) the plain NOBK screen is shown, silently.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <thread>
#include <cmath>
#include <cstdint>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <xaudio2.h>
#undef small // rpcndr.h (through the Media Foundation headers) defines it

std::wstring Mk9GameFolder(); // regpu_graphics_system.cpp
std::wstring Mk9GameImage();  // the same, when the game is a disc image (.iso)
#include "euro2008_iso.h"

namespace
{
// [mk9bootsharp] The size this frame is drawn at: 1280x720, or the output's 16:9 size (Host::bootScreenSized), and
// the layout scale (the layout below is written for 1280x720).
int kW = 1280, kH = 720;
float kS = 1.0f;
int S(float v)
{
    return int(v * kS + 0.5f);
}

void LoadFonts()
{
    static std::once_flag once;
    std::call_once(once, [] {
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::filesystem::path dir = std::filesystem::path(exe).parent_path() / "resources" / "fonts";
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) dir = std::filesystem::path(exe).parent_path() / "fonts";  // older layout
        for (const wchar_t* f : { L"BarlowCondensed-ExtraBold.ttf", L"Cinzel-ExtraBold.ttf" })
            AddFontResourceExW((dir / f).c_str(), FR_PRIVATE, nullptr);
    });
}

HFONT Font(int px, const wchar_t* face)
{
    return CreateFontW(-px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
}

int TextWidth(HDC dc, const std::wstring& s)
{
    SIZE sz{};
    GetTextExtentPoint32W(dc, s.c_str(), int(s.size()), &sz);
    return sz.cx;
}

void Text(HDC dc, int x, int y, const std::wstring& s, COLORREF c)
{
    SetTextColor(dc, c);
    TextOutW(dc, x, y, s.c_str(), int(s.size()));
}

void Centered(HDC dc, int y, const std::wstring& s, COLORREF c)
{
    Text(dc, (kW - TextWidth(dc, s)) / 2, y, s, c);
}

struct Px
{
    uint8_t* bits; // BGRA, top-down
    void Blend(int x, int y, int r, int g, int b, float a)
    {
        if (x < 0 || y < 0 || x >= kW || y >= kH || a <= 0)
            return;
        a = std::min(a, 1.0f);
        uint8_t* p = bits + (size_t(y) * kW + x) * 4;
        p[0] = uint8_t(p[0] + (b - p[0]) * a);
        p[1] = uint8_t(p[1] + (g - p[1]) * a);
        p[2] = uint8_t(p[2] + (r - p[2]) * a);
    }
    void Circle(float cx, float cy, float rad, int r, int g, int b)
    {
        for (int y = int(cy - rad - 1); y <= int(cy + rad + 1); y++)
            for (int x = int(cx - rad - 1); x <= int(cx + rad + 1); x++)
                Blend(x, y, r, g, b, rad + 0.5f - std::hypot(x + 0.5f - cx, y + 0.5f - cy));
    }
    void Rect(int x0, int y0, int x1, int y1, int r, int g, int b, float a = 1.0f)
    {
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++)
                Blend(x, y, r, g, b, a);
    }
};

// The dark red glow of the pre-game window, behind everything.
const std::vector<uint8_t>& Background()
{
    static std::vector<uint8_t> bg;
    static int bw = 0, bh = 0;
    if (bg.empty() || bw != kW || bh != kH)
    {
        bw = kW;
        bh = kH;
        bg.resize(size_t(kW) * kH * 4);
        for (int y = 0; y < kH; y++)
            for (int x = 0; x < kW; x++)
            {
                const float dx = (x - kW * 0.5f) / (kW * 0.62f), dy = (y - kH * 0.44f) / (kH * 0.72f);
                const float g = std::clamp(1.0f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
                const float glow = g * g;
                uint8_t* p = &bg[(size_t(y) * kW + x) * 4];
                // [euro1a] Euro 2008's deep blue (concept 1A: #1D5FC4 in the middle to #05164A at the edges)
                p[2] = uint8_t(5 + 24 * glow); // red
                p[1] = uint8_t(22 + 73 * glow);
                p[0] = uint8_t(74 + 122 * glow);
                p[3] = 255;
            }
    }
    return bg;
}

// ---- [mk9bootart] the game's picture and music ----------------------------------------------------------------
constexpr const wchar_t* kMovie = L"Movies\\mk001_002_003.wmv";
constexpr LONGLONG kTitleAt = 160000000;   // 0:16, the title shot (100 ns units)
constexpr LONGLONG kMusicEnd = 750000000;  // the first 75 s: music under the opening, before the story starts
constexpr float kMusicVolume = 0.55f;

} // namespace

// [mk9isoshaders] Every file in a game given as a disc image (.iso, XDVDFS; Redump images have the game partition
// at one of the offsets below): lower-case path ("movies/mk001_002_003.wmv"), byte offset in the image, size.
// Used for the opening movie below and for the shader search (mk9_static_shaders.cpp).
bool Mk9IsoFiles(const std::wstring& iso, std::vector<Mk9IsoFile>& files)
{
    files.clear();
    FILE* f = _wfopen(iso.c_str(), L"rb");
    if (!f)
        return false;
    // Reads through a network share can come back short now and then: a few tries.
    auto readAt = [&](uint64_t off, void* dst, size_t n) {
        for (int tries = 0; tries < 3; tries++)
            if (_fseeki64(f, int64_t(off), SEEK_SET) == 0 && fread(dst, 1, n, f) == n)
                return true;
        return false;
    };
    uint64_t base = UINT64_MAX;
    for (uint64_t off : { 0ull, 0x2080000ull, 0xFD90000ull, 0x18300000ull })
    {
        char magic[20];
        if (readAt(off + 0x10000, magic, 20) && std::memcmp(magic, "MICROSOFT*XBOX*MEDIA", 20) == 0)
        {
            base = off;
            break;
        }
    }
    uint32_t rootSector = 0, rootSize = 0;
    if (base == UINT64_MAX || !readAt(base + 0x10000 + 20, &rootSector, 4) || !readAt(base + 0x10000 + 24, &rootSize, 4))
    {
        fclose(f);
        return false;
    }
    auto lower = [](std::string x) {
        for (char& c : x)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        return x;
    };
    // Each directory is a binary tree of entries (left, right, sector, size, attributes, name).
    std::vector<std::pair<std::string, std::pair<uint32_t, uint32_t>>> dirs{ { "", { rootSector, rootSize } } };
    for (size_t di = 0; di < dirs.size() && di < 4096; di++)
    {
        const auto [prefix, ds] = dirs[di];
        if (ds.second == 0 || ds.second > (16u << 20))
            continue;
        std::vector<uint8_t> d(ds.second);
        if (!readAt(base + uint64_t(ds.first) * 2048, d.data(), d.size()))
            continue;
        std::vector<size_t> stack{ 0 }, seen;
        while (!stack.empty())
        {
            const size_t o = stack.back();
            stack.pop_back();
            if (o + 14 > d.size() || std::find(seen.begin(), seen.end(), o) != seen.end())
                continue;
            seen.push_back(o);
            uint16_t l, r;
            uint32_t sec, sz;
            std::memcpy(&l, &d[o], 2);
            std::memcpy(&r, &d[o + 2], 2);
            std::memcpy(&sec, &d[o + 4], 4);
            std::memcpy(&sz, &d[o + 8], 4);
            const uint8_t attr = d[o + 12], nl = d[o + 13];
            if (l == 0xFFFF || o + 14 + nl > d.size())
                continue;
            if (l)
                stack.push_back(size_t(l) * 4);
            if (r)
                stack.push_back(size_t(r) * 4);
            const std::string name = prefix + lower(std::string(reinterpret_cast<const char*>(&d[o + 14]), nl));
            if (attr & 0x10)
                dirs.push_back({ name + "/", { sec, sz } });
            else
                files.push_back({ name, base + uint64_t(sec) * 2048, sz });
        }
    }
    fclose(f);
    return !files.empty();
}

namespace
{
// [mk9bootart] The opening movie of a disc image, copied once to <exe>\userdata\cache\boot_opening.wmv (the
// player's own data, never shipped), so Media Foundation can read it like a file.
bool ExtractFromIso(const std::wstring& iso, const std::string& want, const std::filesystem::path& out)
{
    std::vector<Mk9IsoFile> files;
    if (!Mk9IsoFiles(iso, files))
        return false;
    const auto it = std::find_if(files.begin(), files.end(), [&](const Mk9IsoFile& x) { return x.name == want; });
    if (it == files.end() || !it->size)
        return false;
    FILE* f = _wfopen(iso.c_str(), L"rb");
    if (!f)
        return false;
    bool ok = false;
    std::error_code ec;
    std::filesystem::create_directories(out.parent_path(), ec);
    const std::filesystem::path tmp = out.wstring() + L".part";
    if (FILE* o = _wfopen(tmp.c_str(), L"wb"))
    {
        std::vector<uint8_t> buf(4 << 20);
        uint64_t left = it->size, off = it->offset;
        ok = true;
        while (left && ok)
        {
            const size_t n = size_t(std::min<uint64_t>(left, buf.size()));
            ok = false;
            for (int tries = 0; tries < 3 && !ok; tries++)
                ok = _fseeki64(f, int64_t(off), SEEK_SET) == 0 && fread(buf.data(), 1, n, f) == n;
            ok = ok && fwrite(buf.data(), 1, n, o) == n;
            off += n;
            left -= n;
        }
        fclose(o);
        if (ok)
        {
            std::filesystem::rename(tmp, out, ec);
            ok = !ec;
        }
        if (!ok)
            std::filesystem::remove(tmp, ec);
    }
    fclose(f);
    return ok;
}

// [mk9prebootart] tried again (every 2 s) until found: the pre-game window asks before the player has picked the game
std::wstring MoviePath()
{
    static std::mutex mutex;
    static std::wstring path;
    static ULONGLONG lastTry = 0;
    std::lock_guard<std::mutex> lock(mutex);
    if (!path.empty() || (lastTry && GetTickCount64() - lastTry < 2000))
        return path;
    lastTry = GetTickCount64();
    [&] {
        std::error_code ec;
        const std::wstring game = Mk9GameFolder();
        if (!game.empty())
        {
            const std::filesystem::path p = std::filesystem::path(game) / kMovie;
            if (std::filesystem::is_regular_file(p, ec))
            {
                path = p.wstring();
                return;
            }
        }
        const std::wstring image = Mk9GameImage();
        if (image.empty())
            return;
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const std::filesystem::path cached = std::filesystem::path(exe).parent_path() / L"userdata" / L"cache" / L"boot_opening.wmv";
        if (std::filesystem::is_regular_file(cached, ec) || ExtractFromIso(image, "movies/mk001_002_003.wmv", cached))
            path = cached.wstring();
    }();
    return path;
}

void MediaStartup()
{
    static std::once_flag once;
    std::call_once(once, [] { MFStartup(MF_VERSION, MFSTARTUP_LITE); });
}

template <class T> void SafeRelease(T*& p)
{
    if (p)
        p->Release();
    p = nullptr;
}

// One video frame at `at`, BGRA at the movie's own size.
bool DecodeFrame(const std::wstring& file, LONGLONG at, std::vector<uint8_t>& out, int& outW, int& outH)
{
    MediaStartup();
    IMFAttributes* attrs = nullptr;
    IMFSourceReader* reader = nullptr;
    IMFMediaType* type = nullptr;
    bool ok = false;
    if (SUCCEEDED(MFCreateAttributes(&attrs, 1)))
        attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    if (FAILED(MFCreateSourceReaderFromURL(file.c_str(), attrs, &reader)))
    {
        SafeRelease(attrs);
        return false;
    }
    SafeRelease(attrs);
    reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    reader->SetStreamSelection(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), TRUE);
    if (SUCCEEDED(MFCreateMediaType(&type)))
    {
        type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        if (FAILED(reader->SetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, type)))
        {
            SafeRelease(type);
            SafeRelease(reader);
            return false;
        }
        SafeRelease(type);
    }
    UINT32 w = 0, h = 0;
    LONG stride = 0;
    if (SUCCEEDED(reader->GetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &type)))
    {
        MFGetAttributeSize(type, MF_MT_FRAME_SIZE, &w, &h);
        stride = LONG(MFGetAttributeUINT32(type, MF_MT_DEFAULT_STRIDE, w * 4));
        SafeRelease(type);
    }
    PROPVARIANT pos;
    PropVariantInit(&pos);
    pos.vt = VT_I8;
    pos.hVal.QuadPart = at;
    reader->SetCurrentPosition(GUID_NULL, pos);
    PropVariantClear(&pos);
    for (int i = 0; i < 600 && w && h && !ok; i++)
    {
        DWORD index = 0, flags = 0;
        LONGLONG ts = 0;
        IMFSample* sample = nullptr;
        if (FAILED(reader->ReadSample(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, &index, &flags, &ts, &sample)) ||
            (flags & MF_SOURCE_READERF_ENDOFSTREAM))
        {
            SafeRelease(sample);
            break;
        }
        if (!sample)
            continue;
        if (ts + 200000 < at) // before the wanted moment (the seek lands on a key frame)
        {
            SafeRelease(sample);
            continue;
        }
        IMFMediaBuffer* buffer = nullptr;
        BYTE* data = nullptr;
        DWORD length = 0;
        if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)) && SUCCEEDED(buffer->Lock(&data, nullptr, &length)))
        {
            const LONG pitch = stride ? std::abs(stride) : LONG(w * 4);
            if (DWORD(pitch) * h <= length)
            {
                out.resize(size_t(w) * h * 4); // the movie's own size (720p); scaled per screen size later
                outW = int(w);
                outH = int(h);
                for (UINT32 y = 0; y < h; y++)
                {
                    const BYTE* row = data + size_t(stride < 0 ? h - 1 - y : y) * pitch;
                    for (UINT32 x = 0; x < w; x++)
                    {
                        const BYTE* q = row + size_t(x) * 4;
                        uint8_t* o = &out[(size_t(y) * w + x) * 4];
                        o[0] = q[0];
                        o[1] = q[1];
                        o[2] = q[2];
                        o[3] = 255;
                    }
                }
                ok = true;
            }
            buffer->Unlock();
        }
        SafeRelease(buffer);
        SafeRelease(sample);
    }
    SafeRelease(reader);
    return ok;
}

// Bilinear resize of a BGRA picture (the 720p movie frame to the screen's size: smooth, not blocky).
std::vector<uint8_t> Resize(const std::vector<uint8_t>& src, int sw, int sh, int dw, int dh)
{
    std::vector<uint8_t> dst(size_t(dw) * dh * 4);
    for (int y = 0; y < dh; y++)
    {
        const float fy = std::clamp((y + 0.5f) * sh / dh - 0.5f, 0.0f, float(sh - 1));
        const int y0 = int(fy), y1 = std::min(sh - 1, y0 + 1);
        const float ty = fy - y0;
        for (int x = 0; x < dw; x++)
        {
            const float fx = std::clamp((x + 0.5f) * sw / dw - 0.5f, 0.0f, float(sw - 1));
            const int x0 = int(fx), x1 = std::min(sw - 1, x0 + 1);
            const float tx = fx - x0;
            const uint8_t* a = &src[(size_t(y0) * sw + x0) * 4];
            const uint8_t* b = &src[(size_t(y0) * sw + x1) * 4];
            const uint8_t* c = &src[(size_t(y1) * sw + x0) * 4];
            const uint8_t* d = &src[(size_t(y1) * sw + x1) * 4];
            uint8_t* o = &dst[(size_t(y) * dw + x) * 4];
            for (int k = 0; k < 3; k++)
                o[k] = uint8_t((a[k] * (1 - tx) + b[k] * tx) * (1 - ty) + (c[k] * (1 - tx) + d[k] * tx) * ty + 0.5f);
            o[3] = 255;
        }
    }
    return dst;
}

// The title shot at this frame's size, darkened at the edges and towards the bottom (where the progress goes).
// Empty: not available.
// [mk9prebootart] the title shot at the movie's own size (BGRA), decoded once the movie is known (shared with the
// pre-game window through mk9_regpu_boot_art).
bool MovieFrame(const std::vector<uint8_t>** frame, int* w, int* h)
{
    static std::mutex mutex;
    static std::vector<uint8_t> f;
    static int fw = 0, fh = 0;
    static std::wstring tried;
    std::lock_guard<std::mutex> lock(mutex);
    if (f.empty())
    {
        const std::wstring movie = MoviePath();
        if (!movie.empty() && movie != tried)
        {
            tried = movie;
            if (!DecodeFrame(movie, kTitleAt, f, fw, fh))
                f.clear();
        }
    }
    if (f.empty())
        return false;
    *frame = &f;
    *w = fw;
    *h = fh;
    return true;
}

const std::vector<uint8_t>& ArtBackground()
{
    static std::vector<uint8_t> art;
    static int aw = 0, ah = 0;
    const std::vector<uint8_t>* movieFrame = nullptr;
    int mw = 0, mh = 0;
    if (!MovieFrame(&movieFrame, &mw, &mh))
        return art;
    if (aw != kW || ah != kH)
    {
        std::vector<uint8_t> frame = Resize(*movieFrame, mw, mh, kW, kH);
        const float fold = 430.0f * kH / 720.0f;
        for (int y = 0; y < kH; y++)
            for (int x = 0; x < kW; x++)
            {
                const float dx = (x - kW * 0.5f) / (kW * 0.5f * 1.15f), dy = (y - kH * 0.5f) / (kH * 0.5f * 1.25f);
                const float edge = std::clamp((std::sqrt(dx * dx + dy * dy) - 0.55f) / 0.6f, 0.0f, 1.0f) * 0.47f;
                const float bottom = y > fold ? 0.92f * float(y - fold) / float(kH - fold) : 0.0f;
                const float keep = (1.0f - edge) * (1.0f - bottom);
                uint8_t* p = &frame[(size_t(y) * kW + x) * 4];
                p[0] = uint8_t(p[0] * keep + 4 * (1.0f - keep));
                p[1] = uint8_t(p[1] * keep + 4 * (1.0f - keep));
                p[2] = uint8_t(p[2] * keep + 8 * (1.0f - keep));
            }
        art = std::move(frame);
        aw = kW;
        ah = kH;
    }
    return art;
}

// The music: the movie's English sound (first audio stream otherwise) as float PCM into XAudio2, the first 75 s,
// looped with a fade, until Mk9BootScreenEnd (or 12 s without a boot screen frame), then a 1.5 s fade out.
std::atomic<bool> g_musicStop{ false };
std::atomic<bool> g_musicPlaying{ false };
std::atomic<int64_t> g_lastFrameMs{ 0 };

int64_t NowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

DWORD EnglishAudioStream(IMFSourceReader* reader)
{
    DWORD first = DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
    for (DWORD i = 0; i < 32; i++)
    {
        IMFMediaType* native = nullptr;
        if (FAILED(reader->GetNativeMediaType(i, 0, &native)))
            break;
        GUID major{};
        native->GetGUID(MF_MT_MAJOR_TYPE, &major);
        SafeRelease(native);
        if (major != MFMediaType_Audio)
            continue;
        if (first == DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM))
            first = i;
        PROPVARIANT lang;
        PropVariantInit(&lang);
        const bool eng = SUCCEEDED(reader->GetPresentationAttribute(i, MF_SD_LANGUAGE, &lang)) && lang.vt == VT_LPWSTR &&
                         lang.pwszVal && _wcsnicmp(lang.pwszVal, L"en", 2) == 0;
        PropVariantClear(&lang);
        if (eng)
            return i;
    }
    return first;
}

void MusicThread(std::wstring file)
{
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    MediaStartup();
    IXAudio2* xa = nullptr;
    IXAudio2MasteringVoice* master = nullptr;
    IXAudio2SourceVoice* voice = nullptr;
    WAVEFORMATEX wf{};
    wf.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    wf.nChannels = 2;
    wf.nSamplesPerSec = 48000;
    wf.wBitsPerSample = 32;
    wf.nBlockAlign = 8;
    wf.nAvgBytesPerSec = 48000 * 8;
    if (FAILED(XAudio2Create(&xa, 0, XAUDIO2_DEFAULT_PROCESSOR)) || FAILED(xa->CreateMasteringVoice(&master)) ||
        FAILED(xa->CreateSourceVoice(&voice, &wf)))
    {
        if (master)
            master->DestroyVoice();
        SafeRelease(xa);
        if (SUCCEEDED(co))
            CoUninitialize();
        return;
    }
    voice->SetVolume(0.0f);
    voice->Start();
    g_musicPlaying = true;
    std::deque<std::vector<float>> queued; // kept alive while XAudio2 plays them
    float fadeOut = 1.0f;                  // 1 until the end, then down to 0 over 1.5 s
    bool ending = false;
    for (int loop = 0; !ending || fadeOut > 0.0f; loop++)
    {
        IMFSourceReader* reader = nullptr;
        if (FAILED(MFCreateSourceReaderFromURL(file.c_str(), nullptr, &reader)))
            break;
        const DWORD stream = EnglishAudioStream(reader);
        reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS), FALSE);
        reader->SetStreamSelection(stream, TRUE);
        IMFMediaType* type = nullptr;
        bool typed = false;
        if (SUCCEEDED(MFCreateMediaType(&type)))
        {
            type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
            type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
            type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000);
            type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 32);
            type->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 8);
            type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 48000 * 8);
            typed = SUCCEEDED(reader->SetCurrentMediaType(stream, nullptr, type));
            SafeRelease(type);
        }
        if (!typed)
        {
            SafeRelease(reader);
            break;
        }
        for (;;)
        {
            DWORD index = 0, flags = 0;
            LONGLONG ts = 0;
            IMFSample* sample = nullptr;
            if (FAILED(reader->ReadSample(stream, 0, &index, &flags, &ts, &sample)) || (flags & MF_SOURCE_READERF_ENDOFSTREAM) ||
                ts >= kMusicEnd)
            {
                SafeRelease(sample);
                break;
            }
            if (!sample)
                continue;
            IMFMediaBuffer* buffer = nullptr;
            BYTE* data = nullptr;
            DWORD length = 0;
            if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)) && SUCCEEDED(buffer->Lock(&data, nullptr, &length)))
            {
                queued.emplace_back(reinterpret_cast<const float*>(data), reinterpret_cast<const float*>(data) + length / 4);
                buffer->Unlock();
                XAUDIO2_BUFFER xb{};
                xb.AudioBytes = UINT32(queued.back().size() * 4);
                xb.pAudioData = reinterpret_cast<const BYTE*>(queued.back().data());
                voice->SubmitSourceBuffer(&xb);
            }
            SafeRelease(buffer);
            SafeRelease(sample);
            // volume: 2 s in at the start of each pass (3 s for the first), 3 s out before 75 s, then the end fade
            const float t = float(ts) / 1e7f, end = float(kMusicEnd) / 1e7f;
            const float in = std::clamp(t / (loop == 0 ? 3.0f : 2.0f), 0.0f, 1.0f);
            const float out = std::clamp((end - t) / 3.0f, 0.0f, 1.0f);
            if (!ending && (g_musicStop || NowMs() - g_lastFrameMs > 12000))
                ending = true;
            for (;;) // stay a few buffers ahead of the voice; the end fade runs here
            {
                XAUDIO2_VOICE_STATE st{};
                voice->GetState(&st, XAUDIO2_VOICE_NOSAMPLESPLAYED);
                while (queued.size() > st.BuffersQueued)
                    queued.pop_front();
                if (ending)
                    fadeOut = std::max(0.0f, fadeOut - 0.02f / 1.5f);
                voice->SetVolume(kMusicVolume * in * out * fadeOut);
                if (st.BuffersQueued < 6 || (ending && fadeOut <= 0.0f))
                    break;
                Sleep(20);
            }
            if (ending && fadeOut <= 0.0f)
                break;
        }
        SafeRelease(reader);
    }
    voice->Stop();
    voice->FlushSourceBuffers();
    voice->DestroyVoice();
    master->DestroyVoice();
    SafeRelease(xa);
    g_musicPlaying = false;
    if (SUCCEEDED(co))
        CoUninitialize();
}

void StartMusic()
{
    static std::atomic<bool> started{ false };
    if (started || g_musicStop)
        return;
    const std::wstring movie = MoviePath(); // (empty until the game is known: asked again later)
    if (!movie.empty() && !started.exchange(true))
        std::thread(MusicThread, movie).detach();
}

void CopyOut(const void* bits, std::vector<uint8_t>& rgba)
{
    rgba.resize(size_t(kW) * kH * 4);
    const uint8_t* s = static_cast<const uint8_t*>(bits);
    for (size_t i = 0; i < size_t(kW) * kH; i++)
    {
        rgba[i * 4 + 0] = s[i * 4 + 2];
        rgba[i * 4 + 1] = s[i * 4 + 1];
        rgba[i * 4 + 2] = s[i * 4 + 0];
        rgba[i * 4 + 3] = 255;
    }
}

// Concept A: the title shot, the work's title and progress under the MORTAL KOMBAT logo, the
// small NOBK·ONLINE wordmark top left, what plays top right.
bool DrawArtScreen(HDC dc, void* bits, const std::vector<uint8_t>& art, const wchar_t* title, uint32_t done, uint32_t total)
{
    std::memcpy(bits, art.data(), art.size());
    Px px{ static_cast<uint8_t*>(bits) };
    SetBkMode(dc, TRANSPARENT);
    HFONT brand = Font(S(30), L"Barlow Condensed ExtraBold");
    HGDIOBJ oldFont = SelectObject(dc, brand);
    const int w1 = TextWidth(dc, L"NOBK"), gap = S(16);
    Text(dc, S(40), S(28), L"NOBK", RGB(245, 240, 232));
    Text(dc, S(40) + w1 + gap, S(28), L"ONLINE", RGB(245, 240, 232));
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    HFONT tag = Font(S(19), L"Barlow Condensed ExtraBold");
    SelectObject(dc, tag);
    if (g_musicPlaying)
    {
        const std::wstring m = L"MUSIC: MORTAL KOMBAT OPENING";
        Text(dc, kW - S(40) - TextWidth(dc, m), S(34), m, RGB(206, 192, 178));
    }

    std::wstring head = title ? title : L"";
    std::wstring sub = L"Only on the first start, and once after an update. The next starts skip this.";
    if (head == L"PREPARING SHADERS")
    {
        head = L"PREPARING THE GAME";
        sub = L"Looking for the shaders in your game files. This takes a few seconds.";
    }
    HFONT cinzel = Font(S(36), L"Cinzel ExtraBold");
    SelectObject(dc, cinzel);
    Centered(dc, S(556), head, RGB(232, 178, 96));
    HFONT small = Font(S(23), L"Barlow Condensed ExtraBold");
    SelectObject(dc, small);
    Centered(dc, S(600), sub, RGB(204, 190, 176));

    const int x0 = S(390), x1 = S(890), y0 = S(640), y1 = S(652), b = std::max(1, S(2));
    GdiFlush();
    px.Circle(S(40) + w1 + gap * 0.5f, S(28) + tm.tmAscent * 0.55f + S(1), 3.5f * kS, 226, 36, 48);
    px.Rect(x0 - b, y0 - b, x1 + b, y1 + b, 120, 70, 40);
    px.Rect(x0, y0, x1, y1, 28, 8, 8);
    if (total)
    {
        const float f = std::clamp(float(done) / float(total), 0.0f, 1.0f);
        const int xe = x0 + int((x1 - x0) * f);
        for (int x = x0; x < xe; x++)
        {
            const float t = float(x - x0) / float(x1 - x0);
            px.Rect(x, y0, x + 1, y1, int(214 + 33 * t), int(146 + 54 * t), int(82 + 58 * t));
        }
        px.Rect(x0, y0, xe, y0 + S(3), 255, 236, 200, 0.35f);
        wchar_t line[96];
        swprintf(line, std::size(line), L"%u / %u   ·   %u%%", done, total, unsigned(f * 100.0f + 0.5f));
        SelectObject(dc, small);
        Centered(dc, S(662), line, RGB(226, 214, 202));
    }
    else
        px.Rect(x0, y0, x1, y1, 232, 178, 96, 0.28f);
    GdiFlush();
    SelectObject(dc, oldFont);
    for (HFONT f : { brand, tag, cinzel, small })
        DeleteObject(f);
    return true;
}
} // namespace

void Mk9BootScreenEnd()
{
    g_musicStop = true;
}

// [mk9prebootart] The pre-game window (mk9.exe, before the runtime starts) shows the same title shot and plays the
// same music. keep = 1 every frame of the
// window; 0 when it closes: the music then ends ~6 s later unless the shader screen comes and keeps it going.
extern "C" __declspec(dllexport) bool mk9_regpu_boot_art(const uint8_t** bgra, int* w, int* h)
{
    const std::vector<uint8_t>* frame = nullptr;
    if (!bgra || !w || !h || !MovieFrame(&frame, w, h))
        return false;
    *bgra = frame->data();
    return true;
}
extern "C" __declspec(dllexport) int mk9_regpu_boot_music(int keep)
{
    if (keep)
    {
        g_lastFrameMs = NowMs();
        StartMusic();
    }
    else
        g_lastFrameMs = NowMs() - 6000;
    return g_musicPlaying ? 1 : 0;
}

static bool DrawBootScreen(const wchar_t* title, uint32_t done, uint32_t total, std::vector<uint8_t>& rgba)
{
    LoadFonts();
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = kW;
    bi.bmiHeader.biHeight = -kH; // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (!bmp || !bits)
    {
        if (dc)
            DeleteDC(dc);
        return false;
    }
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    g_lastFrameMs = NowMs();
    const std::vector<uint8_t>& art = ArtBackground();
    if (!art.empty())
    {
        StartMusic();
        const bool ok = DrawArtScreen(dc, bits, art, title, done, total);
        SelectObject(dc, oldBmp);
        if (ok)
            CopyOut(bits, rgba);
        DeleteObject(bmp);
        DeleteDC(dc);
        return ok;
    }
    std::memcpy(bits, Background().data(), Background().size());
    Px px{ static_cast<uint8_t*>(bits) };
    SetBkMode(dc, TRANSPARENT);

    // [euro1a] the game's name big in the middle, NOBK·ONLINE (the site's wordmark: white words, a red dot between
    // them) small top left, as on the art screen
    HFONT game = Font(S(84), L"Barlow Condensed ExtraBold");
    HGDIOBJ oldFont = SelectObject(dc, game);
    Centered(dc, S(150), L"UEFA EURO 2008", RGB(255, 255, 255));
    DeleteObject(game);
    HFONT brand = Font(S(30), L"Barlow Condensed ExtraBold");
    SelectObject(dc, brand);
    const int w1 = TextWidth(dc, L"NOBK"), gap = S(16);
    const int bx = S(40), by = S(28);
    Text(dc, bx, by, L"NOBK", RGB(245, 240, 232));
    Text(dc, bx + w1 + gap, by, L"ONLINE", RGB(245, 240, 232));
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    GdiFlush();
    px.Circle(bx + w1 + gap * 0.5f, by + tm.tmAscent * 0.55f + S(1), 3.5f * kS, 226, 35, 26);

    // what is being done, in white (Euro: no gold)
    std::wstring head = title ? title : L"";
    std::wstring sub = L"Only on the first start, and once after an update. The next starts skip this.";
    if (head == L"PREPARING SHADERS")
    {
        head = L"PREPARING THE GAME";
        sub = L"Looking for the shaders in your game files. This takes a few seconds.";
    }
    HFONT cinzel = Font(S(40), L"Barlow Condensed ExtraBold");
    SelectObject(dc, cinzel);
    Centered(dc, S(318), head, RGB(255, 255, 255));
    HFONT small = Font(S(26), L"Barlow Condensed ExtraBold");
    SelectObject(dc, small);
    Centered(dc, S(384), sub, RGB(159, 208, 255));

    // the progress bar: green - white - red (the tournament's colours) on a deep blue track
    const int x0 = S(340), x1 = S(940), y0 = S(444), y1 = S(460), bd = std::max(1, S(2));
    GdiFlush();
    px.Rect(x0 - bd, y0 - bd, x1 + bd, y1 + bd, 120, 170, 240);
    px.Rect(x0, y0, x1, y1, 8, 30, 80);
    if (total)
    {
        const float f = std::clamp(float(done) / float(total), 0.0f, 1.0f);
        const int xe = x0 + int((x1 - x0) * f);
        for (int x = x0; x < xe; x++)
        {
            const float t = float(x - x0) / float(x1 - x0);
            const float a = std::min(t / 0.6f, 1.0f), c = std::max((t - 0.6f) / 0.4f, 0.0f);   // green -> white -> red
            px.Rect(x, y0, x + 1, y1, int(63 + (255 - 63) * a - (255 - 226) * c), int(174 + (255 - 174) * a - (255 - 35) * c),
                    int(73 + (255 - 73) * a - (255 - 26) * c));
        }
        px.Rect(x0, y0, xe, y0 + S(4), 255, 255, 255, 0.30f);
        wchar_t line[96];
        swprintf(line, std::size(line), L"%u / %u   ·   %u%%", done, total, unsigned(f * 100.0f + 0.5f));
        SelectObject(dc, small);
        Centered(dc, S(478), line, RGB(207, 227, 255));
    }
    else // searching: no count yet (one frame stays up meanwhile, so no animation)
        px.Rect(x0, y0, x1, y1, 159, 208, 255, 0.28f);
    HFONT foot = Font(S(22), L"Barlow Condensed ExtraBold");
    SelectObject(dc, foot);
    Centered(dc, S(660), L"nobkonline.com", RGB(120, 170, 240));
    GdiFlush();

    rgba.resize(size_t(kW) * kH * 4);
    const uint8_t* s = static_cast<const uint8_t*>(bits);
    for (size_t i = 0; i < size_t(kW) * kH; i++)
    {
        rgba[i * 4 + 0] = s[i * 4 + 2];
        rgba[i * 4 + 1] = s[i * 4 + 1];
        rgba[i * 4 + 2] = s[i * 4 + 0];
        rgba[i * 4 + 3] = 255;
    }
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBmp);
    for (HFONT f : { brand, cinzel, small, foot })
        DeleteObject(f);
    DeleteObject(bmp);
    DeleteDC(dc);
    return true;
}

bool Mk9BootScreen(const wchar_t* title, uint32_t done, uint32_t total, std::vector<uint8_t>& rgba)
{
    kW = 1280;
    kH = 720;
    kS = 1.0f;
    return DrawBootScreen(title, done, total, rgba);
}

// [mk9bootsharp] Host::bootScreenSized: drawn at the output's 16:9 size (2560x1440 on a 1440p screen), text and
// bars sharp, the 720p movie frame scaled smoothly.
bool Mk9BootScreenSized(const wchar_t* title, uint32_t done, uint32_t total, uint32_t width, uint32_t height,
                        std::vector<uint8_t>& rgba)
{
    if (width < 640 || height < 360 || width > 7680 || height > 4320)
        return false;
    kW = int(width);
    kH = int(height);
    kS = float(height) / 720.0f;
    return DrawBootScreen(title, done, total, rgba);
}
