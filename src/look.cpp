#include <map>
#include "look.hpp"
#include "background.hpp"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_FAILURE_STRINGS
#include "stb_image.h"
#pragma GCC diagnostic pop
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <array>
#include <functional>
#include <future>
#include <mutex>
#include <thread>
#include <stdexcept>
#include <utility>
#include <vector>

namespace fret::look {
SDL_Renderer *renderer = nullptr;
const std::vector<Palette> &palettes() {
    // Six colours each: green, red, yellow, blue and orange frets, then open
    // notes. Palettes need not follow the frets: lane position alone tells
    // the notes apart, so a palette may repeat a colour or be one colour.
    auto one = [](SDL_Color c, SDL_Color open) { return std::array<SDL_Color, 6>{c, c, c, c, c, open}; };
    auto two = [](SDL_Color a, SDL_Color b, SDL_Color open) { return std::array<SDL_Color, 6>{a, b, a, b, a, open}; };
    static const std::vector<Palette> list = {
        {"CLASSIC",
         {SDL_Color{40, 210, 70, 255}, {232, 36, 44, 255}, {250, 208, 28, 255}, {38, 112, 246, 255}, {255, 132, 18, 255},
          {178, 76, 255, 255}}},
        // Soft and milky, but still five hues far enough apart to read at speed:
        // mint, rose, butter, baby blue, peach, and lavender for open notes.
        {"PASTEL",
         {SDL_Color{140, 226, 170, 255}, {255, 150, 172, 255}, {255, 232, 140, 255}, {148, 196, 255, 255},
          {255, 186, 138, 255}, {200, 166, 255, 255}}},
        {"NEON",
         {SDL_Color{57, 255, 20, 255}, {255, 20, 110, 255}, {255, 240, 0, 255}, {0, 210, 255, 255}, {255, 110, 0, 255},
          {196, 60, 255, 255}}},
        // Okabe-Ito colours, which stay distinct with the common colour blindnesses.
        {"COLORBLIND",
         {SDL_Color{0, 158, 115, 255}, {213, 94, 0, 255}, {240, 228, 66, 255}, {86, 180, 233, 255}, {230, 159, 0, 255},
          {204, 121, 167, 255}}},
        // One colour for every fret.
        {"BLOOD", one({196, 8, 18, 255}, {110, 0, 10, 255})},
        {"BONE", one({232, 222, 196, 255}, {170, 158, 132, 255})},
        {"OBSIDIAN", one({52, 40, 74, 255}, {120, 60, 160, 255})},
        {"GOLD RECORD", one({255, 190, 30, 255}, {255, 236, 160, 255})},
        {"PLATINUM", one({206, 212, 226, 255}, {150, 160, 180, 255})},
        {"RADIOACTIVE", one({120, 255, 40, 255}, {230, 255, 60, 255})},
        {"GHOST", one({190, 214, 236, 255}, {240, 248, 255, 255})},
        // Two colours, alternating across the neck.
        {"BUMBLEBEE", two({255, 206, 0, 255}, {34, 32, 30, 255}, {255, 236, 120, 255})},
        {"CANDY CANE", two({230, 20, 40, 255}, {244, 244, 240, 255}, {120, 220, 120, 255})},
        {"VAPORWAVE", two({255, 106, 200, 255}, {70, 230, 255, 255}, {180, 120, 255, 255})},
        {"ROYALTY", two({120, 40, 200, 255}, {255, 196, 40, 255}, {250, 240, 220, 255})},
        {"CYBERPUNK", two({255, 230, 0, 255}, {255, 0, 150, 255}, {0, 255, 240, 255})},
        // Gradients across the neck.
        {"INFERNO",
         {SDL_Color{255, 40, 0, 255}, {255, 100, 0, 255}, {255, 190, 0, 255}, {255, 100, 0, 255}, {255, 40, 0, 255},
          {255, 240, 190, 255}}},
        {"GLACIER",
         {SDL_Color{150, 236, 255, 255}, {80, 190, 255, 255}, {220, 250, 255, 255}, {40, 130, 230, 255},
          {170, 220, 255, 255}, {255, 255, 255, 255}}},
        {"SUNSET",
         {SDL_Color{255, 90, 120, 255}, {255, 130, 90, 255}, {255, 190, 90, 255}, {200, 90, 200, 255},
          {120, 70, 200, 255}, {255, 220, 180, 255}}},
        {"DEEP SEA",
         {SDL_Color{0, 200, 180, 255}, {0, 140, 200, 255}, {60, 230, 220, 255}, {20, 80, 180, 255}, {0, 170, 140, 255},
          {140, 255, 240, 255}}},
        {"RASTA",
         {SDL_Color{0, 160, 60, 255}, {255, 210, 0, 255}, {220, 20, 30, 255}, {255, 210, 0, 255}, {0, 160, 60, 255},
          {40, 30, 20, 255}}},
        {"ARCADE",
         {SDL_Color{0, 228, 54, 255}, {255, 0, 77, 255}, {255, 236, 39, 255}, {41, 173, 255, 255}, {255, 163, 0, 255},
          {255, 119, 168, 255}}},
        {"CAMO",
         {SDL_Color{96, 112, 52, 255}, {136, 110, 70, 255}, {70, 88, 44, 255}, {160, 144, 100, 255}, {84, 70, 50, 255},
          {186, 176, 130, 255}}},
        {"SAKURA",
         {SDL_Color{255, 196, 214, 255}, {240, 110, 160, 255}, {255, 236, 244, 255}, {200, 80, 140, 255},
          {255, 160, 190, 255}, {140, 200, 120, 255}}},
    };
    return list;
}
std::array<SDL_Color, 6> lanes = palettes()[0].lanes;
namespace {
constexpr float Tau = 6.2831853f;
bool grainOn = false;

// ---------------------------------------------------------------- utilities
struct Canvas {
    int w, h;
    std::vector<Uint8> rgba;
    Canvas(int w, int h) : w(w), h(h), rgba(size_t(w) * h * 4) {}
    void set(int x, int y, SDL_Color c) {
        auto *p = &rgba[(size_t(y) * w + x) * 4];
        p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = c.a;
    }
};
SDL_Texture *upload(Canvas c, SDL_BlendMode blend, SDL_ScaleMode scale = SDL_ScaleModeLinear) {
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(c.rgba.data(), c.w, c.h, 32, c.w * 4, SDL_PIXELFORMAT_RGBA32);
    if (!s)
        return nullptr;
    SDL_Texture *t = SDL_CreateTextureFromSurface(renderer, s);
    SDL_FreeSurface(s);
    if (t) {
        SDL_SetTextureBlendMode(t, blend);
        SDL_SetTextureScaleMode(t, scale);
    }
    return t;
}
// Pixel functions are pure, so a big canvas is split into bands of rows,
// painted by this thread and two helpers on the spare cores at once. The
// start-up textures took over a second of the console's main thread in a row.
Canvas paint(int w, int h, const std::function<SDL_Color(int, int)> &pixel) {
    Canvas c(w, h);
    auto rows = [&](int from, int to) {
        for (int y = from; y < to; ++y)
            for (int x = 0; x < w; ++x)
                c.set(x, y, pixel(x, y));
    };
    constexpr int Bands = 3;
    if (w * h < 16384) {
        rows(0, h);
        return c;
    }
    std::array<std::thread, Bands - 1> helpers;
    for (int b = 1; b < Bands; ++b)
        helpers[size_t(b - 1)] = std::thread([&, b] {
            runInBackground();
            rows(h * b / Bands, h * (b + 1) / Bands);
        });
    rows(0, h / Bands);
    for (auto &t : helpers)
        t.join();
    return c;
}
Uint8 u8(float v) { return Uint8(std::clamp(v, 0.0f, 255.0f)); }
float smooth(float t) { return t * t * (3 - 2 * t); }
float valueNoise(float x, float y, int period, uint32_t seed) {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = smooth(x - xi), fy = smooth(y - yi);
    auto at = [&](int a, int b) {
        a = ((a % period) + period) % period, b = ((b % period) + period) % period;
        return hash01(uint32_t(a) * 73856093u ^ uint32_t(b) * 19349663u ^ seed);
    };
    float top = at(xi, yi) + (at(xi + 1, yi) - at(xi, yi)) * fx;
    float bottom = at(xi, yi + 1) + (at(xi + 1, yi + 1) - at(xi, yi + 1)) * fx;
    return top + (bottom - top) * fy;
}
float fbm(float x, float y, int period, uint32_t seed, int octaves = 4) {
    float sum = 0, amp = .5f, norm = 0;
    for (int i = 0; i < octaves; ++i) {
        sum += valueNoise(x, y, period, seed + i * 101) * amp;
        norm += amp;
        x *= 2, y *= 2, period *= 2, amp *= .5f;
    }
    return sum / norm;
}
// Draws are batched: consecutive geometry with the same texture (or none) is
// collected into one mesh and sent as a single draw call. Each call costs the
// console's driver real CPU time, and split screen drew four highways' worth of
// them, several hundred a frame. Anything that changes renderer state flushes
// first, so the order of what reaches the screen never changes.
struct Batch {
    SDL_Texture *texture = nullptr;
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
} batch;
void flushBatch() {
    if (!batch.indices.empty())
        SDL_RenderGeometry(renderer, batch.texture, batch.vertices.data(), int(batch.vertices.size()),
                           batch.indices.data(), int(batch.indices.size()));
    batch.vertices.clear(), batch.indices.clear();
}
// A page's entrance: everything drawn slides by motionDx and fades by
// motionAlpha, except what is drawn inside a StillScope (backdrops, the stage).
float motionDx = 0, motionAlpha = 1;
int motionHold = 0;
std::vector<SDL_Vertex> motionScratch;
void geometry(SDL_Texture *t, const SDL_Vertex *v, size_t vn, const int *idx, size_t in) {
    if (!vn || !in)
        return;
    if (!motionHold && (motionDx != 0 || motionAlpha < 1)) {
        motionScratch.assign(v, v + vn);
        for (auto &x : motionScratch)
            x.position.x += motionDx, x.color.a = Uint8(float(x.color.a) * motionAlpha);
        v = motionScratch.data();
    }
    if (t != batch.texture || batch.vertices.size() + vn > 60000) {
        flushBatch();
        batch.texture = t;
    }
    const int base = int(batch.vertices.size());
    batch.vertices.insert(batch.vertices.end(), v, v + vn);
    for (size_t i = 0; i < in; ++i)
        batch.indices.push_back(base + idx[i]);
}
void geometry(SDL_Texture *t, const std::vector<SDL_Vertex> &v, const std::vector<int> &idx) {
    geometry(t, v.data(), v.size(), idx.data(), idx.size());
}
// One textured quad, corners clockwise from the top left, tinted by `c`.
void texturedQuad(SDL_Texture *t, const SDL_FPoint (&p)[4], SDL_Color c) {
    const SDL_Vertex v[4] = {{p[0], c, {0, 0}}, {p[1], c, {1, 0}}, {p[2], c, {1, 1}}, {p[3], c, {0, 1}}};
    static const int idx[6] = {0, 1, 2, 0, 2, 3};
    geometry(t, v, 4, idx, 6);
}
SDL_FPoint rotate(SDL_FPoint p, SDL_FPoint around, float radians) {
    float c = std::cos(radians), s = std::sin(radians), x = p.x - around.x, y = p.y - around.y;
    return {around.x + x * c - y * s, around.y + x * s + y * c};
}

// ---------------------------------------------------------------- fonts
struct Glyph {
    int16_t x, y, w, h, xoff, yoff;
    uint16_t advance;
};
struct Font {
    int atlasW = 0, atlasH = 0, px = 1, line = 1, ascent = 1, pad = 0;
    std::vector<Glyph> glyphs;
    std::vector<Uint8> alpha, halo;
    SDL_Texture *alphaTexture = nullptr, *haloTexture = nullptr;
};
std::array<Font, 3> fonts;
std::map<std::string, SDL_Texture *> assetImages; // pictures from assets/, by path

// A file from the assets folder (the NRO's RomFS on the console), by its path
// inside it, such as "fonts/body.font". Empty when it cannot be found.
std::vector<Uint8> readAsset(const std::string &relative) {
    std::vector<std::string> candidates;
#ifdef __SWITCH__
    candidates.push_back("romfs:/" + relative);
    candidates.push_back("sdmc:/switch/switch-hero/" + relative);
#else
    candidates.push_back("assets/" + relative);
    if (char *base = SDL_GetBasePath()) {
        candidates.push_back(std::string(base) + "assets/" + relative);
        candidates.push_back(std::string(base) + "../assets/" + relative);
        SDL_free(base);
    }
#endif
    for (auto &path : candidates)
        if (SDL_RWops *rw = SDL_RWFromFile(path.c_str(), "rb")) {
            std::vector<Uint8> data(size_t(std::max<Sint64>(0, SDL_RWsize(rw))));
            size_t got = data.empty() ? 0 : SDL_RWread(rw, data.data(), 1, data.size());
            SDL_RWclose(rw);
            if (got == data.size() && !data.empty())
                return data;
        }
    return {};
}
std::vector<Uint8> readFile(const std::string &name) {
    auto data = readAsset("fonts/" + name);
    if (data.empty())
        throw std::runtime_error("Missing font asset " + name + " (expected in assets/fonts)");
    return data;
}
void loadFont(Font &f, const std::string &name) {
    auto data = readFile(name);
    size_t at = 0;
    auto u16 = [&]() {
        if (at + 2 > data.size())
            throw std::runtime_error("Truncated font " + name);
        uint16_t v = uint16_t(data[at] | data[at + 1] << 8);
        at += 2;
        return v;
    };
    if (data.size() < 4 || std::string(data.begin(), data.begin() + 4) != "FNT1")
        throw std::runtime_error("Invalid font " + name);
    at = 4;
    f.atlasW = u16(), f.atlasH = u16(), f.px = u16(), f.line = u16(), f.ascent = u16(), f.pad = u16();
    f.glyphs.resize(u16());
    for (auto &g : f.glyphs) {
        g.x = int16_t(u16()), g.y = int16_t(u16()), g.w = int16_t(u16()), g.h = int16_t(u16());
        g.xoff = int16_t(u16()), g.yoff = int16_t(u16()), g.advance = u16();
    }
    const size_t pixels = size_t(f.atlasW) * f.atlasH;
    if (at + pixels * 2 != data.size())
        throw std::runtime_error("Corrupt font " + name);
    f.alpha.assign(data.begin() + at, data.begin() + at + pixels);
    f.halo.assign(data.begin() + at + pixels, data.end());
}
SDL_Texture *alphaTexture(const std::vector<Uint8> &a, int w, int h) {
    if (a.empty() || w <= 0 || h <= 0)
        return nullptr;
    Canvas c(w, h);
    for (size_t i = 0; i < a.size(); ++i) {
        auto *p = &c.rgba[i * 4];
        p[0] = p[1] = p[2] = 255, p[3] = a[i];
    }
    return upload(c, SDL_BLENDMODE_BLEND);
}
// Glyphs are indexed by Latin-1 code. Fonts baked before the Latin-1 range
// was added stop at '~'; there, and on the empty control slots, draw '?'.
const Glyph *glyphFor(const Font &f, unsigned char ch) {
    if (ch < 32 || ch - 32 >= int(f.glyphs.size()) || (ch >= 127 && ch < 160))
        ch = '?';
    return &f.glyphs[ch - 32];
}
// The baked fonts hold printable ASCII and Latin-1, which covers Portuguese
// and most chart titles. Text arrives as UTF-8, so turn it into one Latin-1
// byte per character, fold typographic punctuation to its plain form and show
// anything else as a single '?'.
std::string sanitize(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char ch = s[i];
        if (ch < 128) {
            out += ch < 32 ? ' ' : char(ch);
            ++i;
            continue;
        }
        const int extra = ch >= 0xF0 ? 3 : ch >= 0xE0 ? 2 : ch >= 0xC0 ? 1 : 0;
        uint32_t cp = extra == 3 ? ch & 0x07 : extra == 2 ? ch & 0x0F : ch & 0x1F;
        size_t j = i + 1;
        for (int k = 0; k < extra && j < s.size() && (static_cast<unsigned char>(s[j]) & 0xC0) == 0x80; ++k, ++j)
            cp = (cp << 6) | (static_cast<unsigned char>(s[j]) & 0x3F);
        if (extra == 0 || j - i != size_t(extra + 1))
            cp = 0; // stray or truncated byte
        i = j;
        if (cp == 0x00AD)
            continue; // soft hyphen: invisible, and the fonts have no glyph for it
        if (cp > 0xA0 && cp <= 0xFF && cp != 0xB4)
            out += char(cp);
        else if (cp == 0x2018 || cp == 0x2019 || cp == 0x00B4)
            out += '\'';
        else if (cp == 0x201C || cp == 0x201D)
            out += '"';
        else if (cp == 0x2013 || cp == 0x2014 || cp == 0x2010)
            out += '-';
        else if (cp == 0x2026)
            out += "...";
        else if (cp == 0x00A0)
            out += ' ';
        else if (cp == 0x0152 || cp == 0x0153)
            out += cp == 0x0152 ? "OE" : "oe";
        else
            out += '?';
    }
    return out;
}

// ---------------------------------------------------------------- baked art
SDL_Texture *shadowTex = nullptr, *glowTex = nullptr, *wallTex = nullptr, *vignetteTex = nullptr, *scanTex = nullptr, *tapeTex = nullptr,
            *metalTex = nullptr, *grainTex = nullptr, *ringTex = nullptr, *sparkTex = nullptr, *flareTex = nullptr;
std::array<SDL_Texture *, BoardCount> boardTex{};
constexpr int FlameFrames = 8;
std::array<std::array<SDL_Texture *, FlameFrames>, 2> flameTex{};
constexpr int SpriteW = 256, SpriteH = 192;
constexpr float SpriteCx = 128, SpriteCy = 72, SpriteRx = 116, SpriteRy = 50;
// Gem and fret-button textures, one set per note colour palette. Split screen
// can show a different palette on every board, so the sets are kept rather
// than rebuilt on each switch; the least recently used go past a handful.
struct PaletteSet {
    size_t palette = 0;
    uint64_t used = 0;
    std::array<std::array<SDL_Texture *, GemStyles>, 6> gems{};
    std::array<std::array<SDL_Texture *, 2>, 5> receptors{};
    void destroy() {
        for (auto &set : gems)
            for (auto *&t : set)
                SDL_DestroyTexture(t), t = nullptr;
        for (auto &set : receptors)
            for (auto *&t : set)
                SDL_DestroyTexture(t), t = nullptr;
    }
};
constexpr size_t maxPaletteSets = 6; // four players, plus room to browse
std::vector<PaletteSet> paletteSets;
size_t activePalette = 0;
uint64_t paletteClock = 0;
bool texturesReady = false; // createAll() has run, so fret buttons can be baked
// The set for the palette in use, made (evicting the stalest) if missing.
// The reference is only good until the next call.
PaletteSet &paletteSet() {
    for (auto &set : paletteSets)
        if (set.palette == activePalette) {
            set.used = ++paletteClock;
            return set;
        }
    if (paletteSets.size() >= maxPaletteSets) {
        auto oldest = std::min_element(paletteSets.begin(), paletteSets.end(),
                                       [](const PaletteSet &a, const PaletteSet &b) { return a.used < b.used; });
        flushBatch(); // queued draws may still use its textures
        oldest->destroy();
        paletteSets.erase(oldest);
    }
    paletteSets.push_back({});
    paletteSets.back().palette = activePalette;
    paletteSets.back().used = ++paletteClock;
    return paletteSets.back();
}

void fan(const std::vector<SDL_FPoint> &edge, SDL_FPoint centre, SDL_Color inner, SDL_Color outer) {
    std::vector<SDL_Vertex> v{{centre, inner, {0, 0}}};
    std::vector<int> idx;
    for (size_t i = 0; i < edge.size(); ++i) {
        v.push_back({edge[i], outer, {0, 0}});
        idx.insert(idx.end(), {0, int(i + 1), int((i + 1) % edge.size() + 1)});
    }
    geometry(nullptr, v, idx);
}
void extrude(const std::vector<SDL_FPoint> &edge, float depth, SDL_Color upper, SDL_Color lower) {
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    for (size_t i = 0; i < edge.size(); ++i) {
        v.push_back({edge[i], upper, {0, 0}});
        v.push_back({{edge[i].x, edge[i].y + depth}, lower, {0, 0}});
        int a = int(i * 2), b = int((i + 1) % edge.size() * 2);
        idx.insert(idx.end(), {a, a + 1, b, b, a + 1, b + 1});
    }
    geometry(nullptr, v, idx);
}
std::vector<SDL_FPoint> outline(float cx, float cy, float rx, float ry, bool starShape, int sides = 48) {
    std::vector<SDL_FPoint> pts;
    const int n = starShape ? 10 : sides;
    for (int i = 0; i < n; ++i) {
        float a = -Tau / 4 + float(i) * Tau / n;
        float r = starShape ? (i % 2 ? .47f : 1.1f) : 1;
        pts.push_back({cx + std::cos(a) * rx * r, cy + std::sin(a) * ry * r});
    }
    return pts;
}
SDL_Color shade(SDL_Color c, float k, int add = 0) {
    auto f = [&](Uint8 v) { return Uint8(std::clamp(int(v * k) + add, 0, 255)); };
    return {f(c.r), f(c.g), f(c.b), c.a};
}
// The band between two outlines of the same point count, shaded from the outer
// edge to the inner one.
void ring(const std::vector<SDL_FPoint> &outer, const std::vector<SDL_FPoint> &inner, SDL_Color out, SDL_Color in) {
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    for (size_t i = 0; i < outer.size(); ++i) {
        v.push_back({outer[i], out, {0, 0}});
        v.push_back({inner[i], in, {0, 0}});
        int a = int(i * 2), b = int((i + 1) % outer.size() * 2);
        idx.insert(idx.end(), {a, a + 1, b, b, a + 1, b + 1});
    }
    geometry(nullptr, v, idx);
}
void flat(const std::vector<SDL_FPoint> &edge, SDL_Color c) {
    SDL_FPoint centre{0, 0};
    for (auto p : edge)
        centre.x += p.x / edge.size(), centre.y += p.y / edge.size();
    fan(edge, centre, c, c);
}
const SDL_Color paper{246, 243, 234, 255}, paperEdge{176, 172, 162, 255}, inkBlack{14, 14, 16, 255};
// The one highlight a printed fret button gets: a hard-edged flat shape, not a
// gradient, in keeping with their die-cut look.
void shine(float cx, float cy, float rx, float ry) {
    flat(outline(cx - rx * .34f, cy - ry * .42f, rx * .3f, ry * .15f, false, 24), {255, 255, 255, 235});
    flat(outline(cx + rx * .02f, cy - ry * .5f, rx * .06f, ry * .06f, false, 12), {255, 255, 255, 235});
}
// A stadium outline (straight sides, half-circle ends) centred on cx, cy.
std::vector<SDL_FPoint> capsule(float cx, float cy, float hw, float hh, int perEnd = 20) {
    std::vector<SDL_FPoint> pts;
    const float r = std::min(hw, hh), straight = hw - r;
    for (int end = 0; end < 2; ++end)
        for (int i = 0; i <= perEnd; ++i) {
            const float a = (end ? Tau / 4 : -Tau / 4) + float(i) * (Tau / 2) / perEnd;
            const float ox = end ? -straight : straight;
            pts.push_back({cx + ox + std::cos(a) * r, cy + std::sin(a) * r * hh / r});
        }
    return pts;
}
// Fret buttons are round to match the notes, after the classic five-fret
// strike line: a chrome rim, a ring of lane-coloured glass, a dark well and a
// chrome button in it. Pressed, the button rises out of the well on its piston
// and its top lights in the lane colour.
void bakeReceptor(SDL_Color c, bool pressed) {
    const float k = SpriteRy / SpriteRx; // a circle on the board, seen from above
    const float R = SpriteRx * .86f, base = 12;
    auto ring0 = [&](float r, float dy = 0) { return outline(SpriteCx, SpriteCy + dy, r, r * k, false, 64); };
    flat(outline(SpriteCx + 4, SpriteCy + base + 6, R, R * k, false, 64), {0, 0, 0, 130}); // shadow
    extrude(ring0(R), base, {170, 176, 188, 255}, {40, 42, 48, 255});
    fan(ring0(R), {SpriteCx, SpriteCy - R * k * .6f}, {236, 240, 246, 255}, {96, 102, 114, 255}); // chrome rim
    ring(ring0(R * .9f), ring0(R * .74f), shade(c, .7f), mix(c, {255, 255, 255, 255}, .35f)); // glass ring
    ring(ring0(R * .74f), ring0(R * .66f), shade(c, .45f), shade(c, .3f));
    flat(ring0(R * .66f), {10, 10, 14, 255}); // the well
    ring(ring0(R * .66f), ring0(R * .56f, 4), {44, 44, 54, 255}, {10, 10, 14, 255});
    // The button: a chrome cylinder that sits low, or stands up when pressed.
    const float r = R * .44f, rise = pressed ? 22.0f : 4.0f, top = SpriteCy + 6 - rise;
    if (pressed)
        extrude(ring0(r, 6 - rise), rise, {200, 206, 216, 255}, {70, 74, 84, 255});
    fan(ring0(r, 6 - rise), {SpriteCx, top - r * k * .5f}, pressed ? mix(c, {255, 255, 255, 255}, .55f) : SDL_Color{214, 220, 228, 255},
        pressed ? c : SDL_Color{78, 84, 96, 255});
    // A hard highlight on the cap, as on the printed buttons.
    flat(outline(SpriteCx - r * .3f, top - r * k * .35f, r * .32f, r * k * .2f, false, 24), {255, 255, 255, pressed ? Uint8(220) : Uint8(170)});
}
// ---------------------------------------------------------------- 3D gems
// Gems are rendered, not drawn: each sprite pixel is ray-marched once at start
// up against a signed distance field of the gem, lit by one key light and the
// room, with soft shadows and ambient occlusion, then flattened into a texture.
// Each gem is a cut jewel in a gunmetal bezel: eight crown facets rising to a
// flat table. Star notes are cut stars; hammer-ons light the table up white,
// which stays readable at play size where a small mark would not.
namespace gem3d {
struct V3 {
    float x, y, z;
};
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 norm(V3 a) { return a * (1 / std::sqrt(std::max(1e-12f, dot(a, a)))); }
enum Material { Bezel, Table, Jewel, Base, Groove };
// The view matches the sprite: the top face reads as an ellipse Ry/Rx tall, so
// the board is seen from asin(Ry/Rx) above; one unit is SpriteRx pixels.
const float SinView = SpriteRy / SpriteRx, CosView = std::sqrt(1 - SinView * SinView);
const V3 ToCamera{0, SinView, CosView};
const V3 KeyLight = norm({-.55f, .85f, .5f});
constexpr float Anchor = .44f; // height that lands on the sprite's anchor point
// Profiles in the board plane (x, z); negative inside.
float roundProfile(float x, float z, float r) { return std::sqrt(x * x + z * z) - r; }
float starProfile(float x, float z, float r) {
    // Five-point star pointing down the highway (-z), after Inigo Quilez.
    const float k1x = .809016994f, k1y = -.587785252f, rf = .5f;
    float px = std::abs(x), py = -z;
    float d = std::max(k1x * px + k1y * py, 0.0f);
    px -= 2 * d * k1x, py -= 2 * d * k1y;
    d = std::max(-k1x * px + k1y * py, 0.0f);
    px -= 2 * d * -k1x, py -= 2 * d * k1y;
    px = std::abs(px);
    py -= r;
    const float bax = rf * -k1y, bay = rf * k1x - 1;
    const float h = std::clamp((px * bax + py * bay) / (bax * bax + bay * bay), 0.0f, r);
    const float ex = px - bax * h, ey = py - bay * h;
    return std::sqrt(ex * ex + ey * ey) * ((py * bax - px * bay) > 0 ? 1.0f : -1.0f);
}
// A profile extruded between two heights with its edges rounded by `r`.
float extrude(float profile, float y, float y0, float y1, float r) {
    const float wx = profile + r, wy = std::abs(y - (y0 + y1) / 2) - (y1 - y0) / 2 + r;
    return std::min(std::max(wx, wy), 0.0f) + std::sqrt(std::max(wx, 0.0f) * std::max(wx, 0.0f) +
                                                         std::max(wy, 0.0f) * std::max(wy, 0.0f)) - r;
}
// A stadium (a capsule seen from above) running across the lane: half as long
// as `hx`, `rz` deep, so the ends are full half circles.
float stadiumProfile(float x, float z, float hx, float rz) {
    const float qx = std::max(std::abs(x) - (hx - rz), 0.0f);
    return std::sqrt(qx * qx + z * z) - rz;
}
// A round profile whose radius runs from r0 at y0 to r1 at y1: a frustum.
float frustum(float x, float z, float y, float y0, float y1, float r0, float r1, float round) {
    const float k = std::clamp((y - y0) / (y1 - y0), 0.0f, 1.0f);
    return extrude(roundProfile(x, z, r0 + (r1 - r0) * k), y, y0, y1, round) * .92f;
}
struct Shape {
    bool star, hammer;
    // Vinyl Edition notes are round, after the classic five-fret gem, in
    // glass: a white base ring on the board, a tapered body of coloured glass,
    // a dark groove and a chrome dome in the middle. Star notes keep the star
    // outline so they read apart at a glance; hammer-ons light the dome white.
    float map(V3 p, Material *m = nullptr) const {
        float base, body, groove, cap;
        if (star) {
            base = extrude(starProfile(p.x, p.z, 1.02f), p.y, 0, .08f, .03f);
            body = extrude(starProfile(p.x, p.z, .94f), p.y, .05f, .30f, .07f);
            groove = extrude(roundProfile(p.x, p.z, .34f), p.y, .26f, .33f, .03f);
            cap = std::max(std::sqrt(p.x * p.x + (p.y - .14f) * (p.y - .14f) + p.z * p.z) - .27f, .30f - p.y);
        } else {
            base = extrude(roundProfile(p.x, p.z, .86f), p.y, 0, .09f, .035f);
            body = frustum(p.x, p.z, p.y, .06f, .32f, .82f, .62f, .05f);
            groove = extrude(roundProfile(p.x, p.z, .47f), p.y, .26f, .33f, .03f);
            cap = std::max(std::sqrt(p.x * p.x + (p.y - .12f) * (p.y - .12f) + p.z * p.z) - .34f, .30f - p.y);
        }
        const float d = std::min(std::min(base, body), std::min(groove, cap));
        if (m)
            *m = d == cap ? (hammer ? Table : Bezel) : d == groove ? Groove : d == base ? Base : Jewel;
        return d;
    }
    V3 normal(V3 p) const {
        const float e = .0015f;
        const V3 a{1, -1, -1}, b{-1, -1, 1}, c{-1, 1, -1}, d{1, 1, 1};
        return norm(a * map(p + a * e) + b * map(p + b * e) + c * map(p + c * e) + d * map(p + d * e));
    }
    float occlusion(V3 p, V3 n) const {
        float o = 0, weight = 1;
        for (int i = 1; i <= 5; ++i) {
            const float h = .03f * float(i);
            o += (h - map(p + n * h)) * weight;
            weight *= .6f;
        }
        return std::clamp(1 - 2.2f * o, 0.0f, 1.0f);
    }
    float shadow(V3 p) const {
        float lit = 1, t = .02f;
        for (int i = 0; i < 32 && t < 2.5f; ++i) {
            const float h = map(p + KeyLight * t);
            if (h < .0005f)
                return 0;
            lit = std::min(lit, 10 * h / t);
            t += std::clamp(h, .01f, .2f);
        }
        return std::clamp(lit, 0.0f, 1.0f);
    }
};
// What the gems reflect: a dim room with a lighter ceiling, a bright stage
// softbox up the highway behind them (it is what puts a highlight on the tops),
// and a weaker fill off to the right. Reflections are what make lacquer read as
// lacquer and metal as metal; direct lights alone gave plastic toys.
float environment(V3 r) {
    float e = r.y > 0 ? .06f + .45f * std::pow(r.y, .7f) : .015f;
    const V3 softbox = norm({-.18f, .45f, -.87f}), fill = norm({.85f, .35f, .2f});
    e += std::pow(std::max(0.0f, dot(r, softbox)), 70.0f) * 7;
    e += std::pow(std::max(0.0f, dot(r, fill)), 16.0f) * .6f;
    return e;
}
// Per pixel, lighting kept as terms so one render serves every lane colour:
// colour = laneColour * cap + rest + white * spec, all in linear light.
struct Texel {
    float cap = 0, rest[3] = {0, 0, 0}, spec = 0, cover = 0, shadow = 0;
};
constexpr int Super = 2; // 2x2 samples per pixel for clean edges
std::vector<Texel> render(bool star, bool hammer) {
    const Shape shape{star, hammer};
    std::vector<Texel> out(size_t(SpriteW) * SpriteH);
    const V3 right{1, 0, 0}, up{0, CosView, -SinView}, dir = ToCamera * -1;
    for (int py = 0; py < SpriteH; ++py)
        for (int px = 0; px < SpriteW; ++px) {
            Texel t;
            int hits = 0, misses = 0;
            float shadowSum = 0;
            for (int sy = 0; sy < Super; ++sy)
                for (int sx = 0; sx < Super; ++sx) {
                    const float u = (px + (sx + .5f) / Super - SpriteCx) / SpriteRx;
                    const float v = -(py + (sy + .5f) / Super - SpriteCy) / SpriteRx;
                    // Start well in front of the gem and march back along the view.
                    V3 p = right * u + up * v + V3{0, Anchor, 0} + ToCamera * 3;
                    float travelled = 0;
                    bool hit = false;
                    if (std::abs(u) < 1.2f)
                        for (int i = 0; i < 96 && travelled < 6; ++i) {
                            const float d = shape.map(p);
                            if (d < .0008f) {
                                hit = true;
                                break;
                            }
                            p = p + dir * (d * .85f), travelled += d * .85f;
                        }
                    if (!hit) {
                        // The board: where the ray meets y = 0, shade it by the
                        // gem's shadow and by how close the gem sits (contact).
                        V3 q = right * u + up * v + V3{0, Anchor, 0} + ToCamera * 3;
                        const float tGround = q.y / SinView;
                        q = q + dir * tGround;
                        float a = 0;
                        if (std::abs(q.x) < 1.8f && std::abs(q.z) < 1.8f) {
                            const float contact = 1 - std::clamp(shape.map(q) / .35f, 0.0f, 1.0f);
                            const float cast = 1 - shape.shadow(q + V3{0, .002f, 0});
                            a = std::max(cast * .45f, contact * contact * .6f);
                        }
                        shadowSum += a, ++misses;
                        continue;
                    }
                    ++hits;
                    Material m;
                    shape.map(p, &m);
                    const V3 n = shape.normal(p);
                    const float ao = shape.occlusion(p, n);
                    const float lit = shape.shadow(p + n * .004f);
                    const float nl = std::max(0.0f, dot(n, KeyLight));
                    const V3 h = norm(KeyLight + ToCamera);
                    const float nh = std::max(0.0f, dot(n, h)), nv = std::max(0.0f, dot(n, ToCamera));
                    const float sky = .5f + .5f * n.y; // hemisphere ambient
                    const float ambient = (.12f + .38f * sky) * ao;
                    const float diffuse = ambient + nl * lit * .95f;
                    const V3 r = n * (2 * nv) - ToCamera; // the view reflected off the surface
                    const float reflected = environment(r) * (.35f + .65f * ao);
                    // Schlick's approximation: reflections strengthen at grazing angles.
                    const float schlick = std::pow(1 - nv, 5.0f);
                    if (m == Jewel) {
                        // Coloured glass: lit through (a glow of its own that is
                        // brightest where the glass is thickest, facing you), a
                        // touch of key light, and a mirror finish that catches the
                        // stage softbox and brightens at the rim.
                        t.cap += diffuse * .34f + .2f + .42f * nv * nv;
                        t.spec += std::min(reflected, 3.5f) * (.14f + .9f * schlick) + std::pow(nh, 90.0f) * 1.6f * lit;
                    } else if (m == Base) {
                        // The white ring the gem sits in.
                        const float w = diffuse * .78f + .12f;
                        for (float &c : t.rest)
                            c += w;
                        t.spec += std::min(reflected, 2.0f) * (.04f + .4f * schlick);
                    } else if (m == Groove) {
                        for (float &c : t.rest)
                            c += .02f + .04f * diffuse;
                        t.spec += std::min(reflected, 2.0f) * (.03f + .3f * schlick);
                    } else if (m == Table) {
                        const float w = diffuse * .8f + .16f; // a little glow of its own
                        for (float &c : t.rest)
                            c += w;
                        t.spec += reflected * (.04f + .5f * schlick);
                    } else {
                        // Polished chrome: mostly reflection, a touch cool.
                        const float tint[3] = {.80f, .83f, .88f};
                        for (int c = 0; c < 3; ++c)
                            t.rest[c] += tint[c] * (reflected * .55f + .22f * diffuse);
                        t.spec += std::pow(nh, 40.0f) * .5f * lit;
                    }
                }
            if (hits) {
                t.cap /= hits, t.spec /= hits;
                for (float &c : t.rest)
                    c /= hits;
            }
            t.cover = float(hits) / (Super * Super);
            t.shadow = misses ? shadowSum / misses : 0;
            out[size_t(py) * SpriteW + px] = t;
        }
    return out;
}
using Renders = std::array<std::vector<Texel>, GemStyles>;
Renders renderAll(bool background) {
    Renders out;
    std::array<std::thread, GemStyles> workers;
    for (int style = 0; style < GemStyles; ++style)
        workers[size_t(style)] = std::thread([&out, style, background] {
            if (background)
                runInBackground(Work::Bulk); // off the render core, behind any chart load
            out[size_t(style)] = render(style == GemStar || style == GemStarHopo, style == GemHopo || style == GemStarHopo);
        });
    for (auto &w : workers)
        w.join();
    return out;
}

// The renders ship pre-baked in assets/gems.bin: ray-marching them took about
// three CPU-seconds on a desktop, over ten on the console, at every launch.
// Bump RenderVersion whenever render() changes, and rebake with
// `switch-hero --bake-gems assets/gems.bin`; the gems test fails until then.
//
// Format, little endian: "GEMS", u32 RenderVersion, u16 width, u16 height,
// u16 styles; per style, a min and max float for each of the seven channels,
// then runs of u32 empty-texel count, u32 filled count, and that many texels
// of seven u16 channels, each quantized between its min and max.
constexpr uint32_t RenderVersion = 3; // 3: round glass gems
constexpr int Channels = 7;
float &channel(Texel &t, int c) {
    return c == 0 ? t.cap : c < 4 ? t.rest[c - 1] : c == 4 ? t.spec : c == 5 ? t.cover : t.shadow;
}
bool empty(const Texel &t) {
    Texel copy = t;
    for (int c = 0; c < Channels; ++c)
        if (channel(copy, c) != 0)
            return false;
    return true;
}
std::vector<Uint8> encode(const Renders &renders) {
    std::vector<Uint8> out;
    auto put = [&](uint64_t v, int bytes) {
        for (int i = 0; i < bytes; ++i)
            out.push_back(Uint8(v >> (8 * i)));
    };
    auto putFloat = [&](float f) {
        uint32_t bits;
        std::memcpy(&bits, &f, 4);
        put(bits, 4);
    };
    out.insert(out.end(), {'G', 'E', 'M', 'S'});
    put(RenderVersion, 4), put(SpriteW, 2), put(SpriteH, 2), put(GemStyles, 2);
    for (const auto &texels : renders) {
        std::array<float, Channels> lo, hi;
        lo.fill(0), hi.fill(0);
        for (Texel t : texels)
            for (int c = 0; c < Channels; ++c)
                lo[size_t(c)] = std::min(lo[size_t(c)], channel(t, c)), hi[size_t(c)] = std::max(hi[size_t(c)], channel(t, c));
        for (int c = 0; c < Channels; ++c)
            putFloat(lo[size_t(c)]), putFloat(hi[size_t(c)]);
        for (size_t i = 0; i < texels.size();) {
            size_t gap = 0, run = 0;
            while (i + gap < texels.size() && empty(texels[i + gap]))
                ++gap;
            while (i + gap + run < texels.size() && !empty(texels[i + gap + run]))
                ++run;
            put(gap, 4), put(run, 4);
            for (size_t k = 0; k < run; ++k) {
                Texel t = texels[i + gap + k];
                for (int c = 0; c < Channels; ++c) {
                    const float span = hi[size_t(c)] - lo[size_t(c)];
                    const float q = span > 0 ? (channel(t, c) - lo[size_t(c)]) / span : 0;
                    put(uint16_t(std::lround(std::clamp(q, 0.0f, 1.0f) * 65535)), 2);
                }
            }
            i += gap + run;
        }
    }
    return out;
}
// False when the data is missing, damaged or from another RenderVersion.
bool decode(const std::vector<Uint8> &data, Renders &out) {
    size_t at = 0;
    auto get = [&](int bytes, uint64_t &v) {
        if (at + size_t(bytes) > data.size())
            return false;
        v = 0;
        for (int i = 0; i < bytes; ++i)
            v |= uint64_t(data[at + size_t(i)]) << (8 * i);
        at += size_t(bytes);
        return true;
    };
    uint64_t version, w, h, styles;
    if (data.size() < 4 || std::memcmp(data.data(), "GEMS", 4) != 0)
        return false;
    at = 4;
    if (!get(4, version) || !get(2, w) || !get(2, h) || !get(2, styles) || version != RenderVersion ||
        w != SpriteW || h != SpriteH || styles != GemStyles)
        return false;
    Renders result;
    for (auto &texels : result) {
        std::array<float, Channels> lo, hi;
        for (int c = 0; c < Channels; ++c) {
            uint64_t a, b;
            if (!get(4, a) || !get(4, b))
                return false;
            const uint32_t la = uint32_t(a), lb = uint32_t(b);
            std::memcpy(&lo[size_t(c)], &la, 4), std::memcpy(&hi[size_t(c)], &lb, 4);
        }
        texels.assign(size_t(SpriteW) * SpriteH, Texel{});
        for (size_t i = 0; i < texels.size();) {
            uint64_t gap, run;
            if (!get(4, gap) || !get(4, run) || gap + run == 0 || i + gap + run > texels.size())
                return false;
            i += size_t(gap);
            for (uint64_t k = 0; k < run; ++k, ++i)
                for (int c = 0; c < Channels; ++c) {
                    uint64_t q;
                    if (!get(2, q))
                        return false;
                    channel(texels[i], c) = lo[size_t(c)] + (hi[size_t(c)] - lo[size_t(c)]) * float(q) / 65535;
                }
        }
    }
    if (at != data.size())
        return false;
    out = std::move(result);
    return true;
}

// Loaded from the baked file; rendered here only if it is missing or stale.
// A render device reset only uploads them again. start() kicks this off at
// launch, and the first gem drawn waits for it if it is somehow not done.
Renders &renders() {
    static Renders cache;
    static std::once_flag once;
    std::call_once(once, [] {
        if (decode(readAsset("gems.bin"), cache))
            return;
        SDL_Log("Switch Hero: assets/gems.bin missing or out of date; rendering the gems (slow)");
        cache = renderAll(true);
    });
    return cache;
}
void start() {
    static std::future<void> job = std::async(std::launch::async, [] { renders(); });
}
float toLinear(Uint8 c) { return std::pow(c / 255.0f, 2.2f); }
Uint8 toSrgb(float c) { return u8(std::pow(std::clamp(c, 0.0f, 1.0f), 1 / 2.2f) * 255); }
SDL_Texture *texture(SDL_Color lane, GemStyle style) {
    const auto &texels = renders()[size_t(style)];
    const float lin[3] = {toLinear(lane.r), toLinear(lane.g), toLinear(lane.b)};
    return upload(paint(SpriteW, SpriteH,
                        [&](int x, int y) {
                            const Texel &t = texels[size_t(y) * SpriteW + x];
                            const float alphaOut = t.cover + (1 - t.cover) * t.shadow;
                            if (alphaOut <= 0)
                                return SDL_Color{0, 0, 0, 0};
                            // Straight alpha: covered samples carry the gem colour,
                            // uncovered ones only darken (the shadow is black).
                            const float k = t.cover / alphaOut;
                            SDL_Color c;
                            c.r = toSrgb((lin[0] * t.cap + t.rest[0] + t.spec) * k);
                            c.g = toSrgb((lin[1] * t.cap + t.rest[1] + t.spec) * k);
                            c.b = toSrgb((lin[2] * t.cap + t.rest[2] + t.spec) * k);
                            c.a = u8(alphaOut * 255);
                            return c;
                        }),
                  SDL_BLENDMODE_BLEND);
}
} // namespace gem3d
SDL_Texture *bakeTarget(const std::function<void()> &draw) {
    SDL_Texture *t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, SpriteW, SpriteH);
    if (!t)
        return nullptr;
    flushBatch();
    auto *previous = SDL_GetRenderTarget(renderer);
    if (SDL_SetRenderTarget(renderer, t)) {
        SDL_DestroyTexture(t);
        return nullptr;
    }
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    draw();
    flushBatch();
    SDL_SetRenderTarget(renderer, previous);
    return t;
}

void destroyAll() {
    for (auto &f : fonts) {
        SDL_DestroyTexture(f.alphaTexture);
        SDL_DestroyTexture(f.haloTexture);
        f.alphaTexture = f.haloTexture = nullptr;
    }
    for (auto *&t : boardTex)
        SDL_DestroyTexture(t), t = nullptr;
    for (auto **t : {&shadowTex, &glowTex, &wallTex, &vignetteTex, &scanTex, &tapeTex, &metalTex, &grainTex, &ringTex, &sparkTex,
                     &flareTex}) {
        SDL_DestroyTexture(*t);
        *t = nullptr;
    }
    for (auto &set : flameTex)
        for (auto *&t : set)
            SDL_DestroyTexture(t), t = nullptr;
    for (auto &set : paletteSets)
        set.destroy();
    paletteSets.clear();
    for (auto &[name, t] : assetImages)
        SDL_DestroyTexture(t);
    assetImages.clear();
    texturesReady = false;
}
// A highway surface, 256 px square. Each tiles top to bottom, since it scrolls
// down the board: every noise period and pattern cell divides 256. Nothing
// needs to tile across, as the board shows it once wide.
Canvas paintBoard(Board surface) {
    auto ridge = [](float n, float sharp) { return std::pow(1 - std::abs(n * 2 - 1), sharp); };
    auto spark = [](int x, int y, uint32_t seed, float odds) { return hash01(uint32_t(x * 7331 + y * 2711) ^ seed) > odds; };
    switch (surface) {
    case Board::Rosewood:
        // Grain running along the neck, with open pores.
        return paint(256, 256, [&](int x, int y) {
            const float lines = valueNoise(x / 3.0f, 0, 4096, 41) * .55f + valueNoise(x / 11.0f, 0, 4096, 43) * .45f;
            const float figure = fbm(x / 32.0f, y / 32.0f, 8, 47, 4);
            const float grain = std::clamp(lines * .7f + figure * .5f - .1f, 0.0f, 1.0f);
            const float k = spark(x, y, 0, .985f) ? .55f : 1;
            return SDL_Color{u8((52 + grain * 46) * k), u8((26 + grain * 20) * k), u8((20 + grain * 12) * k), 255};
        });
    case Board::Synthwave:
        // Deep violet with a faint haze and a few stars; the grid goes on top.
        return paint(256, 256, [&](int x, int y) {
            const float n = fbm(x / 32.0f, y / 32.0f, 8, 53, 3);
            const float star = spark(x, y, 5, .997f) ? 60 : 0;
            return SDL_Color{u8(18 + n * 16 + star), u8(8 + n * 6 + star), u8(34 + n * 24 + star), 255};
        });
    case Board::Pastel:
        // Drifting lilac, pink and baby-blue clouds with the odd sparkle.
        return paint(256, 256, [&](int x, int y) {
            const float a = fbm(x / 64.0f, y / 64.0f, 4, 61, 4), b = fbm(x / 48.0f, y / 64.0f + 7, 4, 67, 3);
            const SDL_Color lilac{222, 206, 246, 255}, pink{250, 212, 232, 255}, blue{206, 226, 252, 255};
            const SDL_Color c = mix(mix(lilac, pink, smooth(std::clamp(a * 1.8f - .4f, 0.0f, 1.0f))), blue,
                                    smooth(std::clamp(b * 1.8f - .5f, 0.0f, 1.0f)));
            return spark(x, y, 9, .996f) ? SDL_Color{255, 255, 255, 255} : c;
        });
    case Board::Hellfire:
        // Charred rock split by glowing lava veins, white-hot at their cores.
        return paint(256, 256, [&](int x, int y) {
            const float rock = fbm(x / 16.0f, y / 16.0f, 16, 71, 3);
            const float vein = ridge(fbm(x / 32.0f, y / 32.0f, 8, 73, 4), 14);
            const float heat = std::clamp(vein * 1.3f, 0.0f, 1.0f);
            const SDL_Color base{u8(22 + rock * 22), u8(12 + rock * 10), u8(10 + rock * 8), 255};
            return mix(mix(base, {230, 60, 10, 255}, heat), {255, 214, 120, 255}, std::clamp(heat * 2 - 1.2f, 0.0f, 1.0f));
        });
    case Board::DiamondPlate:
        // Industrial tread plate: brushed steel with raised diamonds that
        // alternate direction from cell to cell.
        return paint(256, 256, [&](int x, int y) {
            const float brush = valueNoise(x / 2.0f, y / 64.0f, 4096, 79) * 14 + fbm(x / 32.0f, y / 32.0f, 8, 83, 3) * 16;
            SDL_Color c{u8(78 + brush), u8(82 + brush), u8(90 + brush), 255};
            const int cx = x % 32, cy = y % 32;
            const bool flip = ((x / 32) + (y / 32)) % 2;
            const float u = (cx - 15.5f) / 16, v = (cy - 15.5f) / 16;
            const float a = flip ? u + v : u - v, b = flip ? u - v : u + v; // rotated 45 degrees
            const float d = std::abs(a) * .35f + std::abs(b);
            if (d < .32f) {
                const float lit = std::clamp(.5f - (a + b) * .9f, 0.0f, 1.0f); // light from the top left
                c = mix(mix(c, {40, 42, 48, 255}, .5f), {220, 224, 232, 255}, lit * (1 - d / .32f) + .15f);
            }
            return c;
        });
    case Board::CarbonFiber:
        // A 2x2 twill weave: tows of fibre crossing over and under, each with
        // a sheen across its width.
        return paint(256, 256, [&](int x, int y) {
            const int tx = x / 8, ty = y / 8;
            const bool across = ((tx + ty) / 2) % 2 == 0;
            const float t = across ? (y % 8) / 7.0f : (x % 8) / 7.0f;
            const float sheen = std::pow(std::sin(t * 3.14159f), 2.0f);
            const float v = 16 + sheen * (across ? 44 : 30);
            return SDL_Color{u8(v), u8(v), u8(v * 1.1f + 2), 255};
        });
    case Board::Thunderstorm:
        // Slate storm clouds with faint electric veins.
        return paint(256, 256, [&](int x, int y) {
            const float cloud = fbm(x / 64.0f, y / 64.0f, 4, 89, 5);
            const float charge = ridge(fbm(x / 32.0f, y / 32.0f, 8, 97, 3), 20) * .6f;
            return mix(SDL_Color{u8(18 + cloud * 34), u8(22 + cloud * 38), u8(32 + cloud * 48), 255},
                       {150, 200, 255, 255}, charge);
        });
    case Board::ToxicWaste:
        // Black sludge with glowing green seams and bubbles.
        return paint(256, 256, [&](int x, int y) {
            const float sludge = fbm(x / 32.0f, y / 32.0f, 8, 101, 4);
            const float seam = ridge(fbm(x / 64.0f, y / 64.0f, 4, 103, 3), 24) * .75f;
            const int cx = x % 32, cy = y % 32;
            const float bx = 6 + hash01(uint32_t(x / 32 * 31 + y / 32 * 17)) * 20, by = 6 + hash01(uint32_t(x / 32 * 13 + y / 32 * 41)) * 20;
            const float bubble = std::hypot(cx - bx, cy - by);
            const bool rim = bubble > 3 && bubble < 4.5f && hash01(uint32_t(x / 32 * 7 + y / 32 * 3)) > .5f;
            SDL_Color c{u8(8 + sludge * 14), u8(20 + sludge * 30), u8(8 + sludge * 10), 255};
            c = mix(c, {120, 255, 40, 255}, std::clamp(seam * 1.2f, 0.0f, 1.0f));
            return rim ? mix(c, {170, 255, 90, 255}, .8f) : c;
        });
    case Board::Zebra:
        // Wavy black stripes on off-white, the way a zebra hide runs.
        return paint(256, 256, [&](int x, int y) {
            const float warp = fbm(x / 32.0f, y / 32.0f, 8, 107, 3) * 7;
            const float stripe = std::sin(x * .085f + y * 3.14159f * 4 / 256 + warp);
            const float grain = fbm(x / 16.0f, y / 16.0f, 16, 109, 2) * 18;
            return stripe > .1f ? SDL_Color{u8(14 + grain * .4f), u8(14 + grain * .4f), u8(16 + grain * .4f), 255}
                                : SDL_Color{u8(222 - grain), u8(220 - grain), u8(210 - grain), 255};
        });
    case Board::Checkerboard:
        // Scuffed punk checkers, the kind painted on a stage floor.
        return paint(256, 256, [&](int x, int y) {
            const bool light = ((x / 32) + (y / 32)) % 2;
            const float wear = fbm(x / 32.0f, y / 32.0f, 8, 113, 4);
            const bool scratch = ridge(fbm(x / 16.0f, y / 64.0f, 16, 127, 2), 40) > .6f;
            const float v = light ? 214 - wear * 70 : 20 + wear * 22;
            return scratch ? SDL_Color{u8(v * .7f + 40), u8(v * .7f + 40), u8(v * .7f + 44), 255}
                           : SDL_Color{u8(v), u8(v), u8(v * .98f), 255};
        });
    case Board::Nebula:
        // Deep space: violet and teal gas clouds and a field of stars.
        return paint(256, 256, [&](int x, int y) {
            const float a = fbm(x / 64.0f, y / 64.0f, 4, 131, 5), b = fbm(x / 32.0f, y / 32.0f, 8, 137, 4);
            SDL_Color c{6, 6, 16, 255};
            c = mix(c, {120, 40, 170, 255}, smooth(std::clamp(a * 2 - .7f, 0.0f, 1.0f)) * .8f);
            c = mix(c, {20, 150, 170, 255}, smooth(std::clamp(b * 2 - .9f, 0.0f, 1.0f)) * .6f);
            if (spark(x, y, 11, .994f))
                c = mix(c, {255, 255, 255, 255}, .5f + hash01(uint32_t(x * 17 + y)) * .5f);
            return c;
        });
    case Board::Frostbite:
        // Blue ice cracked with white frost.
        return paint(256, 256, [&](int x, int y) {
            const float depth = fbm(x / 64.0f, y / 64.0f, 4, 139, 4);
            const float crack = ridge(fbm(x / 32.0f, y / 32.0f, 8, 149, 4), 30);
            SDL_Color c = mix(SDL_Color{28, 70, 120, 255}, {120, 190, 230, 255}, depth);
            c = mix(c, {196, 232, 255, 255}, std::clamp(crack * .8f, 0.0f, 1.0f));
            return spark(x, y, 13, .993f) ? SDL_Color{255, 255, 255, 255} : c;
        });
    case Board::GripTape:
    default:
        // Skateboard grip tape: near-black grit.
        return paint(256, 256, [&](int x, int y) {
            const float g = hash01(uint32_t(x * 5471 + y * 9133));
            const float v = 20 + (g > .82f ? (g - .82f) * 160 : 0) + fbm(x / 32.0f, y / 32.0f, 8, 3, 3) * 10;
            return SDL_Color{u8(v), u8(v), u8(v + 2), 255};
        });
    }
}
void bakeReceptors(); // the fret buttons, in the current palette
void createAll() {
    destroyAll();
    for (auto &f : fonts) {
        f.alphaTexture = alphaTexture(f.alpha, f.atlasW, f.atlasH);
        f.haloTexture = alphaTexture(f.halo, f.atlasW, f.atlasH);
    }
    glowTex = upload(paint(64, 64,
                           [](int x, int y) {
                               float d = std::hypot((x + .5f) / 32 - 1, (y + .5f) / 32 - 1);
                               return SDL_Color{255, 255, 255, u8(std::pow(std::clamp(1 - d, 0.0f, 1.0f), 2.2f) * 255)};
                           }),
                     SDL_BLENDMODE_ADD);
    // The same falloff blended normally, for soft dark shadows under panels.
    shadowTex = upload(paint(64, 64,
                             [](int x, int y) {
                                 float d = std::hypot((x + .5f) / 32 - 1, (y + .5f) / 32 - 1);
                                 return SDL_Color{0, 0, 0, u8(std::pow(std::clamp(1 - d, 0.0f, 1.0f), 1.6f) * 255)};
                             }),
                       SDL_BLENDMODE_BLEND);
    // Mixtape: a warm, nearly flat dark ground with a faint paper-fibre mottle.
    wallTex = upload(paint(640, 360,
                           [](int x, int y) {
                               float n = fbm(x / 80.0f, y / 80.0f, 8, 7, 4);
                               float grit = hash01(uint32_t(x * 7919 + y * 104729)) * 4;
                               float v = 22 + n * 9 + grit;
                               return SDL_Color{u8(v + 4), u8(v + 1), u8(v - 2), 255};
                           }),
                      SDL_BLENDMODE_BLEND);
    vignetteTex = upload(paint(160, 90,
                               [](int x, int y) {
                                   float dx = (x + .5f) / 80 - 1, dy = (y + .5f) / 45 - 1;
                                   float d = std::sqrt(dx * dx * .8f + dy * dy);
                                   return SDL_Color{0, 0, 0, u8(std::pow(std::clamp(d, 0.0f, 1.3f), 2.4f) * 190)};
                               }),
                         SDL_BLENDMODE_BLEND);
    scanTex = upload(paint(2, 360, [](int, int y) { return SDL_Color{0, 0, 0, Uint8(y % 2 ? 10 : 0)}; }),
                     SDL_BLENDMODE_BLEND, SDL_ScaleModeNearest);
    // Film grain for the grade pass. Sparse and slightly warm, so it reads as
    // emulsion and old CRT noise rather than as a uniform static wash.
    grainTex = upload(paint(256, 256,
                            [](int x, int y) {
                                float g = hash01(uint32_t(x * 6151 + y * 31337));
                                float s = g > .70f ? (g - .70f) / .30f : 0;
                                return SDL_Color{255, 244, 228, u8(std::pow(s, 1.7f) * 255)};
                            }),
                      SDL_BLENDMODE_ADD, SDL_ScaleModeNearest);
    // Mixtape: a strip of cream J-card paper with a faint fibre and a soft edge.
    tapeTex = upload(paint(320, 72,
                           [](int x, int y) {
                               float n = fbm(x / 30.0f, y / 12.0f, 11, 11, 3) * 8;
                               float fibre = hash01(uint32_t(x * 31 + y * 131)) * 5;
                               float edge = (y < 1 || y > 70 || x < 1 || x > 318) ? -40 : 0;
                               float v = n + fibre + edge;
                               return SDL_Color{u8(234 + v), u8(225 + v), u8(205 + v), 255};
                           }),
                      SDL_BLENDMODE_BLEND);
    metalTex = upload(paint(320, 160,
                            [](int x, int y) {
                                float n = fbm(x / 60.0f, y / 40.0f, 4, 23, 3) * 5;
                                float v = 40 + n + hash01(uint32_t(x * 13 + y * 7177)) * 3;
                                return SDL_Color{u8(v + 3), u8(v - 1), u8(v - 5), 255};
                            }),
                      SDL_BLENDMODE_BLEND);
    // Highway surfaces are painted when first shown (see board()): a dozen of
    // them at start-up would cost the console over a second.
    // Flames: a tapering tongue whose edge is torn by noise that scrolls up
    // through the frames. The noise tiles vertically over the whole cycle, so
    // the last frame runs straight back into the first.
    for (int set = 0; set < 2; ++set)
        for (int frame = 0; frame < FlameFrames; ++frame) {
            const float scroll = frame * 6.0f / FlameFrames;
            flameTex[set][frame] = upload(
                paint(64, 128,
                      [&](int px, int py) {
                          const float u = (px + .5f) / 64, v = (py + .5f) / 128; // v = 0 at the tip
                          const float n = fbm(u * 3, v * 3 + scroll, 6, 71, 4);
                          const float lick = fbm(u * 6 + 11, v * 6 + scroll * 2, 12, 17, 3);
                          const float body = .5f * std::pow(v, .8f);
                          const float bend = (n - .5f) * .3f * (1.1f - v);
                          const float d = std::abs(u - .5f - bend) / std::max(body, .001f);
                          float heat = (1 - d * d) * (.7f + .6f * lick);
                          heat -= (1 - v) * .22f;                         // thins out towards the tip
                          heat *= std::clamp((1 - v) * 9, 0.0f, 1.0f);    // soft base
                          heat = std::clamp(heat, 0.0f, 1.0f);
                          // Classic ramp: deep red edge, orange, yellow, white-hot core.
                          static const SDL_Color fireRamp[] = {{120, 12, 0, 255}, {255, 96, 6, 255}, {255, 196, 46, 255},
                                                               {255, 250, 226, 255}};
                          static const SDL_Color powerRamp[] = {{10, 30, 150, 255}, {40, 130, 255, 255}, {150, 220, 255, 255},
                                                                {240, 252, 255, 255}};
                          const SDL_Color *ramp = set ? powerRamp : fireRamp;
                          const float k = std::min(heat * 2.7f, 2.999f);
                          const SDL_Color c = mix(ramp[int(k)], ramp[int(k) + 1], k - int(k));
                          return SDL_Color{c.r, c.g, c.b, u8(std::min(1.0f, heat * 2.0f) * 255)};
                      }),
                SDL_BLENDMODE_ADD);
        }
    // A soft annulus for shockwaves and the fret buttons' hit flash.
    ringTex = upload(paint(128, 128,
                           [](int x, int y) {
                               const float d = std::hypot((x + .5f) / 64 - 1, (y + .5f) / 64 - 1);
                               return SDL_Color{255, 255, 255, u8(std::exp(-std::pow((d - .78f) / .09f, 2.0f)) * 255)};
                           }),
                     SDL_BLENDMODE_ADD);
    // A spark streak, head at the right, for blitting along its velocity.
    sparkTex = upload(paint(64, 16,
                            [](int x, int y) {
                                const float along = (x + .5f) / 64, across = (y + .5f - 8) / 3.2f;
                                const float head = std::exp(-std::pow((along - .88f) / .08f, 2.0f));
                                const float a = (std::pow(along, 1.6f) * .7f + head) * std::exp(-across * across);
                                return SDL_Color{255, 255, 255, u8(std::min(1.0f, a) * 255)};
                            }),
                      SDL_BLENDMODE_ADD);
    // A four-point star glint for perfect hits.
    flareTex = upload(paint(128, 128,
                            [](int x, int y) {
                                const float dx = std::abs((x + .5f) / 64 - 1), dy = std::abs((y + .5f) / 64 - 1);
                                const float rays = std::exp(-dx * 26) * std::exp(-dy * 2.6f) + std::exp(-dy * 26) * std::exp(-dx * 2.6f);
                                const float core = std::exp(-std::hypot(dx, dy) * 7);
                                return SDL_Color{255, 255, 255, u8(std::min(1.0f, rays + core) * 255)};
                            }),
                      SDL_BLENDMODE_ADD);
    // Gem textures are uploaded on first use (see gem()); only start rendering.
    gem3d::start();
    texturesReady = true;
    bakeReceptors();
}
// The current palette's fret buttons. This switches render targets, so it
// must not run while a split-screen pane's viewport is set.
void bakeReceptors() {
    for (size_t i = 0; i < 5; ++i)
        for (int pressed = 0; pressed < 2; ++pressed) {
            auto &slot = paletteSet().receptors[i][size_t(pressed)];
            SDL_DestroyTexture(slot);
            SDL_Texture *t = bakeTarget([&] { bakeReceptor(lanes[i], pressed); });
            paletteSet().receptors[i][size_t(pressed)] = t;
        }
}
// Sprites go through the batch too, tinted by vertex colour rather than the
// texture's colour mod, so a run of the same sprite (flames, sparks, glows)
// is one draw call.
void blit(SDL_Texture *t, float x, float y, float w, float h, SDL_Color c = {255, 255, 255, 255}) {
    if (!t)
        return;
    const SDL_FPoint p[4] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
    texturedQuad(t, p, c);
}
void blitRotated(SDL_Texture *t, float cx, float cy, float w, float h, float angleDeg, SDL_Color c) {
    if (!t)
        return;
    const float a = angleDeg * Tau / 360;
    const SDL_FPoint centre{cx, cy};
    const SDL_FPoint p[4] = {rotate({cx - w / 2, cy - h / 2}, centre, a), rotate({cx + w / 2, cy - h / 2}, centre, a),
                             rotate({cx + w / 2, cy + h / 2}, centre, a), rotate({cx - w / 2, cy + h / 2}, centre, a)};
    texturedQuad(t, p, c);
}
} // namespace

// ------------------------------------------------------------- split screen
SDL_FRect paneRect(size_t player, size_t players) {
    if (players <= 1)
        return {0, 0, float(W), float(H)};
    if (players == 2)
        // Side by side. A highway is a tall shape, so splitting the width
        // suits it far better than stacking two 1280x360 letterbox slots.
        return {float(player) * W / 2, 0, float(W) / 2, float(H)};
    // Three or four share quadrants; with three, the fourth is left empty.
    return {float(player % 2) * W / 2, float(player / 2) * H / 2, float(W) / 2, float(H) / 2};
}

void flush() { flushBatch(); }
void mesh(SDL_Texture *t, const std::vector<SDL_Vertex> &v, const std::vector<int> &idx) { geometry(t, v, idx); }
void clearViewport() {
    flushBatch(); // what is queued belongs to the pane it was drawn for
    SDL_RenderSetClipRect(renderer, nullptr);
    SDL_RenderSetViewport(renderer, nullptr);
    // Re-asserting the logical size makes SDL recompute the letterbox scale
    // from the window's *current* size. Caching that scale instead would go
    // stale the moment the window is resized or the console changes output
    // resolution on its way into the dock - which is exactly when multiplayer
    // starts.
    SDL_RenderSetLogicalSize(renderer, W, H);
}

void setViewportTall(size_t player) {
    clearViewport();
    float baseScale = 1, ignored = 1;
    SDL_RenderGetScale(renderer, &baseScale, &ignored);
    if (!(baseScale > 0))
        baseScale = 1;
    const SDL_FRect pane = paneRect(player, 2);
    const float s = pane.h / H; // 1 at the normal 1280x720 logical size
    const float ox = pane.x + (pane.w - W * s) / 2, oy = pane.y;
    SDL_RenderSetScale(renderer, baseScale * s, baseScale * s);
    const SDL_Rect vp{int(std::lround(ox / s)), int(std::lround(oy / s)), W, H};
    SDL_RenderSetViewport(renderer, &vp);
    // The frame overhangs the pane on both sides: keep it out of the neighbour's.
    const SDL_Rect clip{int(std::lround((pane.x - ox) / s)), 0, int(std::lround(pane.w / s)), H};
    SDL_RenderSetClipRect(renderer, &clip);
}
void setViewport(size_t player, size_t players) {
    clearViewport(); // flushes, then starts from a known full-screen scale
    float baseScale = 1, ignored = 1;
    SDL_RenderGetScale(renderer, &baseScale, &ignored);
    if (!(baseScale > 0))
        baseScale = 1;
    const SDL_FRect pane = paneRect(player, players);
    // Fit 1280x720 inside the pane without distorting it, then centre it.
    const float s = std::min(pane.w / W, pane.h / H);
    const float ox = pane.x + (pane.w - W * s) / 2, oy = pane.y + (pane.h - H * s) / 2;
    SDL_RenderSetScale(renderer, baseScale * s, baseScale * s);
    // Viewport units are pre-scale, so the offset divides by the same scale.
    const SDL_Rect vp{int(std::lround(ox / s)), int(std::lround(oy / s)), W, H};
    SDL_RenderSetViewport(renderer, &vp);
}

// ---------------------------------------------------------------- lifetime
void bakeGems(const std::string &path) {
    const auto data = gem3d::encode(gem3d::renderAll(false));
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(data.data()), std::streamsize(data.size()));
    if (!out)
        throw std::runtime_error("Cannot write " + path);
}
bool checkGems(std::string &problem) {
    gem3d::Renders baked;
    if (!gem3d::decode(readAsset("gems.bin"), baked)) {
        problem = "assets/gems.bin is missing or from another RenderVersion";
        return false;
    }
    const auto fresh = gem3d::renderAll(false);
    for (size_t style = 0; style < fresh.size(); ++style) {
        std::array<float, gem3d::Channels> lo{}, hi{};
        for (auto t : fresh[style])
            for (int c = 0; c < gem3d::Channels; ++c)
                lo[size_t(c)] = std::min(lo[size_t(c)], gem3d::channel(t, c)),
                hi[size_t(c)] = std::max(hi[size_t(c)], gem3d::channel(t, c));
        for (size_t i = 0; i < fresh[style].size(); ++i) {
            auto a = fresh[style][i], b = baked[style][i];
            for (int c = 0; c < gem3d::Channels; ++c) {
                // Within a few quantization steps: the file is 16-bit, and
                // another compiler may round the last float bit differently.
                const float step = (hi[size_t(c)] - lo[size_t(c)]) / 65535;
                if (std::abs(gem3d::channel(a, c) - gem3d::channel(b, c)) > step * 4 + 1e-6f) {
                    problem = "assets/gems.bin no longer matches the gem renderer; rebake it with "
                              "switch-hero --bake-gems assets/gems.bin";
                    return false;
                }
            }
        }
    }
    return true;
}
void setPalette(size_t index) {
    index = std::min(index, palettes().size() - 1);
    activePalette = index;
    lanes = palettes()[index].lanes;
    // Switching back to a palette already shown costs nothing. A new one has
    // its fret buttons baked now; its gems are made on first draw.
    if (renderer && texturesReady && !paletteSet().receptors[0][0])
        bakeReceptors();
}
size_t currentPalette() { return activePalette; }
void preparePalette(size_t index) {
    setPalette(index);
    prepareGems();
}
void prepareBoard(Board surface) {
    auto &texture = boardTex[size_t(std::clamp(int(surface), 0, BoardCount - 1))];
    if (!texture)
        texture = upload(paintBoard(surface), SDL_BLENDMODE_BLEND);
}
void init(SDL_Renderer *r) {
    renderer = r;
    // A missing font must never take the game down: it draws without text.
    const std::array<std::pair<Face, const char *>, 3> files = {
        std::pair{Face::Stencil, "stencil.font"}, {Face::Marker, "marker.font"}, {Face::Body, "body.font"}};
    for (auto [face, name] : files)
        try {
            loadFont(fonts[int(face)], name);
        } catch (const std::exception &e) {
            SDL_Log("Switch Hero: %s", e.what());
            fonts[int(face)] = Font{};
        }
    createAll();
}
void rebuild() { createAll(); }
void shutdown() { destroyAll(); }

// ---------------------------------------------------------------- helpers
float hash01(uint32_t v) {
    v ^= v >> 16, v *= 0x7feb352d, v ^= v >> 15, v *= 0x846ca68b, v ^= v >> 16;
    return float(v & 0xffffff) / float(0x1000000);
}
SDL_Color mix(SDL_Color a, SDL_Color b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto l = [&](Uint8 x, Uint8 y) { return Uint8(x + (y - x) * t); };
    return {l(a.r, b.r), l(a.g, b.g), l(a.b, b.b), l(a.a, b.a)};
}
SDL_Color alpha(SDL_Color c, float a) { return {c.r, c.g, c.b, u8(c.a * a)}; }
void rect(float x, float y, float w, float h, SDL_Color c) {
    // A flat quad in the batch, not a fill call of its own.
    const SDL_Vertex v[4] = {{{x, y}, c, {0, 0}}, {{x + w, y}, c, {0, 0}}, {{x + w, y + h}, c, {0, 0}}, {{x, y + h}, c, {0, 0}}};
    static const int idx[6] = {0, 1, 2, 0, 2, 3};
    geometry(nullptr, v, 4, idx, 6);
}
void quad(SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FPoint d, SDL_Color ca, SDL_Color cb, SDL_Color cc,
          SDL_Color cd) {
    geometry(nullptr, {{a, ca, {0, 0}}, {b, cb, {0, 0}}, {c, cc, {0, 0}}, {d, cd, {0, 0}}}, {0, 1, 2, 0, 2, 3});
}
void quad(SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FPoint d, SDL_Color col) { quad(a, b, c, d, col, col, col, col); }
void thickLine(float x1, float y1, float x2, float y2, float width, SDL_Color c) {
    float dx = x2 - x1, dy = y2 - y1, len = std::max(.001f, std::hypot(dx, dy));
    float nx = -dy / len * width / 2, ny = dx / len * width / 2;
    quad({x1 + nx, y1 + ny}, {x2 + nx, y2 + ny}, {x2 - nx, y2 - ny}, {x1 - nx, y1 - ny}, c);
}
void disc(float cx, float cy, float rx, float ry, SDL_Color inner, SDL_Color outer, int segments) {
    fan(outline(cx, cy, rx, ry, false, segments), {cx, cy}, inner, outer);
}
void glow(float x, float y, float w, float h, SDL_Color c) { blit(glowTex, x - w / 2, y - h / 2, w, h, c); }
void softShadow(float x, float y, float w, float h, float a) { blit(shadowTex, x - w / 2, y - h / 2, w, h, {255, 255, 255, u8(255 * a)}); }

// ---------------------------------------------------------------- text
// Width of text already through sanitize(): Latin-1, one byte per glyph. It
// must not be sanitized twice, since Latin-1 bytes are not valid UTF-8.
float measureClean(const std::string &clean, Face face, float size, float tracking) {
    const Font &f = fonts[int(face)];
    if (f.glyphs.empty())
        return 0;
    float scale = size / f.px, width = 0;
    for (unsigned char ch : clean)
        width += glyphFor(f, ch)->advance / 16.0f * scale + tracking;
    return clean.empty() ? 0 : width - tracking;
}
float measure(const std::string &s, Face face, float size, float tracking) {
    return measureClean(sanitize(s), face, size, tracking);
}
void text(float x, float y, const std::string &raw, const Style &st) {
    const Font &f = fonts[int(st.face)];
    if (!f.alphaTexture || f.glyphs.empty())
        return;
    const float scale = st.size / f.px;
    std::string s = sanitize(raw);
    if (st.maxWidth > 0 && measureClean(s, st.face, st.size, st.tracking) > st.maxWidth) {
        while (!s.empty() && measureClean(s + "...", st.face, st.size, st.tracking) > st.maxWidth)
            s.pop_back();
        s += "...";
    }
    const float width = measureClean(s, st.face, st.size, st.tracking);
    const float startX = st.align == Align::Center ? -width / 2 : st.align == Align::Right ? -width : 0;
    const float lineH = f.line * scale, baseline = f.ascent * scale;
    const float angle = st.angle * Tau / 360;

    // Every pass is appended to one reused buffer and drawn in a single call per
    // texture. A stencil string with an outline used to be fourteen separate
    // draws; now it is two (halo, then outline and fill together, in order).
    static std::vector<SDL_Vertex> v;
    static std::vector<int> idx;
    v.clear(), idx.clear();
    auto pass = [&](bool halo, float ox, float oy, bool gradient, SDL_Color flat) {
        float pen = startX;
        uint32_t i = 0;
        for (unsigned char ch : s) {
            const Glyph &g = *glyphFor(f, ch);
            float advance = g.advance / 16.0f * scale + st.tracking;
            if (g.w > 0 && g.h > 0) {
                const float grow = halo ? f.pad : 0;
                float ax = g.x - grow, ay = g.y - grow, aw = g.w + grow * 2, ah = g.h + grow * 2;
                float lx = pen + (g.xoff - grow) * scale, ly = (g.yoff - grow) * scale;
                float w = aw * scale, h = ah * scale;
                std::array<SDL_FPoint, 4> p = {SDL_FPoint{lx, ly}, {lx + w, ly}, {lx + w, ly + h}, {lx, ly + h}};
                SDL_FPoint centre{lx + w / 2, ly + h / 2};
                for (auto &q : p) {
                    if (halo && st.glowSpread != 1)
                        q = {centre.x + (q.x - centre.x) * st.glowSpread, centre.y + (q.y - centre.y) * st.glowSpread};
                    if (st.wobble != 0)
                        q = rotate(q, centre, (hash01(i * 2654435761u + uint32_t(ch)) - .5f) * 2 * st.wobble * Tau / 360);
                    q.x -= (q.y - baseline) * st.shear;
                    q.x += ox, q.y += oy;
                    q = rotate(q, {0, 0}, angle);
                    q.x += x, q.y += y;
                }
                const float uvx[4] = {ax, ax + aw, ax + aw, ax}, uvy[4] = {ay, ay, ay + ah, ay + ah};
                const float ly4[4] = {ly, ly, ly + h, ly + h};
                const int base = int(v.size());
                for (int k = 0; k < 4; ++k) {
                    SDL_Color c = gradient ? mix(st.top, st.bottom, ly4[k] / lineH) : flat;
                    v.push_back({p[k], c, {uvx[k] / f.atlasW, uvy[k] / f.atlasH}});
                }
                idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
            }
            pen += advance;
            ++i;
        }
    };
    if (st.glow.a) {
        pass(true, 0, 0, false, st.glow);
        geometry(f.haloTexture, v, idx);
        v.clear(), idx.clear();
    }
    if (st.outline.a && st.outlineWidth > 0) {
        const int steps = st.outlineWidth > 2.5f ? 12 : 8;
        for (int k = 0; k < steps; ++k) {
            float a = k * Tau / steps;
            pass(false, std::cos(a) * st.outlineWidth, std::sin(a) * st.outlineWidth, false, st.outline);
        }
    }
    pass(false, 0, 0, true, {});
    geometry(f.alphaTexture, v, idx);
}

// ---------------------------------------------------------------- set pieces
void setEntrance(float dx, float alpha) { motionDx = dx, motionAlpha = std::clamp(alpha, 0.f, 1.f); }
StillScope::StillScope() { ++motionHold; }
StillScope::~StillScope() { --motionHold; }
void wall(double time, SDL_Color light) {
    StillScope still;
    // Vinyl Edition: every menu stands in the same dark hall of blurred
    // stage lights, a few motes of dust drifting up through it.
    (void)light;
    flushBatch();
    SDL_SetRenderDrawColor(renderer, 8, 7, 12, 255);
    SDL_RenderClear(renderer);
    picture("menu/backdrop-stage.jpg", 0, 0, W, H);
    for (uint32_t i = 0; i < 12; ++i) {
        float speed = 6 + hash01(i * 3) * 10;
        float px = hash01(i * 7 + 1) * W + std::sin(float(time) * .3f + i) * 30;
        float py = H + 20 - float(std::fmod(time * speed + hash01(i * 11) * (H + 40), H + 40));
        float sz = 3 + hash01(i * 13) * 4;
        glow(px, py, sz, sz, {255, 230, 200, Uint8(20 + hash01(i * 17) * 30)});
    }
}
// The song backdrop: soft bokeh lights over a deep gradient, and when the
// song has album art, that art blurred and dimmed underneath, the lights in
// its colours. Each song gets one of a few scenes and its own light layout.
namespace {
void bokeh(const std::array<SDL_Color, 3> &palette, uint32_t seed, float strength, double time, float pulse) {
    for (uint32_t i = 0; i < 14; ++i) {
        const uint32_t k = seed * 97u + i;
        const float hx = hash01(k * 3 + 1), hy = hash01(k * 3 + 2), hs = hash01(k * 3 + 3);
        const float speed = .008f + .018f * hash01(k * 7 + 5);
        const float x = std::fmod(hx * W + float(time) * speed * W * (i % 2 ? 1 : -1) + W * 4, float(W) + 400) - 200;
        const float y = hy * H + std::sin(float(time) * .3f + float(i)) * 30;
        const float r = 90 + 220 * hs * hs;
        const SDL_Color c = palette[i % 3];
        glow(x, y, r * 2, r * 2, alpha(c, strength * (.2f + .14f * hash01(k * 11) + .08f * pulse)));
        if (r < 160) // the small ones are crisp discs of light, as out of focus bulbs
            glow(x, y, r * .9f, r * .9f, alpha(mix(c, {255, 255, 255, 255}, .3f), strength * .22f));
    }
}
void blurredArt(SDL_Texture *art, double time, Uint8 level) {
    // The art comes pre-blurred and tiny (see blurredArtwork): one stretched
    // draw, smoothed by the texture filter, instead of dozens of full-screen
    // passes that cost the console its frame rate.
    const float size = W * 1.15f, drift = std::sin(float(time) * .1f) * 30;
    texture(art, (W - size) / 2 + drift, (H - size) / 2, size, size, {level, level, Uint8(level + 10), 255});
}
} // namespace
void songBackdrop(int scene, SDL_Texture *art, const std::array<SDL_Color, 3> &palette, uint32_t seed, double time,
                  double beat) {
    const float pulse = float(std::pow(1 - (beat - std::floor(beat)), 3.0));
    const SDL_Color deep = mix(palette[0], {6, 4, 12, 255}, .86f), deeper = mix(palette[1], {4, 3, 8, 255}, .9f);
    quad({0, 0}, {float(W), 0}, {float(W), float(H)}, {0, float(H)}, deep, deep, deeper, deeper);
    if (!art)
        scene = 1; // lights only
    if (scene == 0) { // the art, with the lights drifting over it
        blurredArt(art, time, 150);
        rect(0, 0, W, H, {8, 6, 14, Uint8(110 - 20 * pulse)});
        bokeh(palette, seed, 1.0f, time, pulse);
    } else if (scene == 1) { // lights only, in the art's colours
        bokeh(palette, seed, 1.7f, time, pulse);
    } else { // the art up front, a few lights
        blurredArt(art, time, 175);
        rect(0, 0, W, H, {8, 6, 14, Uint8(90 - 20 * pulse)});
        bokeh(palette, seed, .4f, time, pulse);
    }
    // Darker at the top and bottom, so the cards and the boards' ends read.
    quad({0, 0}, {float(W), 0}, {float(W), 200}, {0, 200}, {0, 0, 0, 140}, {0, 0, 0, 140}, {0, 0, 0, 0}, {0, 0, 0, 0});
    quad({0, float(H) - 220}, {float(W), float(H) - 220}, {float(W), float(H)}, {0, float(H)}, {0, 0, 0, 0},
         {0, 0, 0, 0}, {0, 0, 0, 160}, {0, 0, 0, 160});
}
SDL_Texture *blurredArtwork(const Image &img) {
    if (img.w <= 0 || img.h <= 0)
        return nullptr;
    // Averaged down to 32x32, then box blurred twice: drawn full screen with
    // linear filtering it reads as a deep, smooth blur.
    constexpr int N = 32;
    std::vector<float> px(size_t(N * N * 3), 0);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const int x0 = x * img.w / N, x1 = std::max(x0 + 1, (x + 1) * img.w / N);
            const int y0 = y * img.h / N, y1 = std::max(y0 + 1, (y + 1) * img.h / N);
            float acc[3] = {0, 0, 0};
            int n = 0;
            for (int yy = y0; yy < y1; yy += 2)
                for (int xx = x0; xx < x1; xx += 2, ++n)
                    for (int c = 0; c < 3; ++c)
                        acc[c] += img.rgba[size_t(yy * img.w + xx) * 4 + size_t(c)];
            for (int c = 0; c < 3; ++c)
                px[size_t((y * N + x) * 3 + c)] = acc[c] / float(std::max(1, n));
        }
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<float> out(px.size());
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x)
                for (int c = 0; c < 3; ++c) {
                    float acc = 0;
                    int n = 0;
                    for (int dy = -2; dy <= 2; ++dy)
                        for (int dx = -2; dx <= 2; ++dx) {
                            const int xx = std::clamp(x + dx, 0, N - 1), yy = std::clamp(y + dy, 0, N - 1);
                            acc += px[size_t((yy * N + xx) * 3 + c)], ++n;
                        }
                    out[size_t((y * N + x) * 3 + c)] = acc / float(n);
                }
        px.swap(out);
    }
    Image small;
    small.w = small.h = N;
    small.rgba.resize(size_t(N * N * 4));
    for (int i = 0; i < N * N; ++i) {
        for (int c = 0; c < 3; ++c)
            small.rgba[size_t(i * 4 + c)] = u8(px[size_t(i * 3 + c)]);
        small.rgba[size_t(i * 4 + 3)] = 255;
    }
    SDL_Texture *t = uploadArtwork(small);
    if (t)
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    return t;
}
std::array<SDL_Color, 3> artPalette(const Image &img, uint32_t seed) {
    static const std::array<std::array<SDL_Color, 3>, 3> presets{{
        {{{236, 62, 170, 255}, {140, 80, 255, 255}, {60, 190, 255, 255}}},
        {{{40, 200, 220, 255}, {60, 110, 255, 255}, {150, 90, 255, 255}}},
        {{{255, 150, 60, 255}, {255, 70, 110, 255}, {200, 60, 200, 255}}},
    }};
    if (img.w <= 0 || img.h <= 0)
        return presets[seed % presets.size()];
    // Hue buckets weighted by how colourful each pixel is; the three heaviest
    // give the lights, brightened so they glow rather than muddy.
    constexpr int Bins = 12;
    std::array<double, Bins> weight{};
    std::array<std::array<double, 3>, Bins> sum{};
    const int step = std::max(1, std::max(img.w, img.h) / 64);
    for (int y = 0; y < img.h; y += step)
        for (int x = 0; x < img.w; x += step) {
            const Uint8 *p = &img.rgba[size_t(y * img.w + x) * 4];
            const float r = p[0] / 255.0f, g = p[1] / 255.0f, b = p[2] / 255.0f;
            const float mx = std::max({r, g, b}), mn = std::min({r, g, b}), c = mx - mn;
            if (c < .12f || mx < .15f)
                continue;
            float h = mx == r ? std::fmod((g - b) / c, 6.0f) : mx == g ? (b - r) / c + 2 : (r - g) / c + 4;
            if (h < 0)
                h += 6;
            const int bin = std::min(Bins - 1, int(h / 6 * Bins));
            const double w = c * mx;
            weight[size_t(bin)] += w;
            sum[size_t(bin)][0] += r * w, sum[size_t(bin)][1] += g * w, sum[size_t(bin)][2] += b * w;
        }
    std::array<int, Bins> order;
    for (int i = 0; i < Bins; ++i)
        order[size_t(i)] = i;
    std::sort(order.begin(), order.end(), [&](int a, int b) { return weight[size_t(a)] > weight[size_t(b)]; });
    std::array<SDL_Color, 3> out = presets[seed % presets.size()];
    int got = 0;
    for (int i = 0; i < Bins && got < 3; ++i) {
        const size_t b = size_t(order[size_t(i)]);
        if (weight[b] <= 0)
            break;
        float r = float(sum[b][0] / weight[b]), g = float(sum[b][1] / weight[b]), bl = float(sum[b][2] / weight[b]);
        const float mx = std::max({r, g, bl, .01f});
        r /= mx, g /= mx, bl /= mx; // full brightness
        out[size_t(got++)] = {u8(r * 255), u8(g * 255), u8(bl * 255), 255};
    }
    // One or two colours: add a neighbouring hue (a third of the way round
    // the wheel) so the lights still come in a combination.
    for (int i = got; i < 3 && got > 0; ++i) {
        const SDL_Color c = out[0];
        out[size_t(i)] = mix(i == 1 ? SDL_Color{c.b, c.r, c.g, 255} : SDL_Color{c.g, c.b, c.r, 255}, c, .45f);
    }
    return out;
}
void concertHall(double time, double beat, bool crowd) {
    flushBatch();
    SDL_SetRenderDrawColor(renderer, 18, 12, 28, 255);
    SDL_RenderClear(renderer);
    const float t = float(time), b = float(beat);
    const float kick = std::pow(1 - float(std::fmod(beat, 1.0)), 3.0f);
    quad({0, 0}, {float(W), 0}, {float(W), float(H)}, {0, float(H)}, {22, 12, 38, 255}, {22, 12, 38, 255}, {84, 26, 62, 255},
         {84, 26, 62, 255});
    // LED wall: a field of dots that ripple with the beat.
    const int cols = 40, rows = 9;
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < cols; ++x) {
            const float wave = .5f + .5f * std::sin(x * .45f - b * 1.6f + y * .7f);
            const float v = .18f + .55f * wave * (.6f + .4f * kick);
            const SDL_Color c = mix({255, 70, 160, 255}, {255, 190, 90, 255}, float(y) / rows);
            rect(40 + x * 30.5f, 70 + y * 26, 18, 14, alpha(c, v * .55f));
        }
    // Beams from the rig, sweeping slowly.
    for (int i = 0; i < 5; ++i) {
        const float base = 160 + i * 240.f, sway = std::sin(t * .5f + i * 1.3f) * 220;
        const SDL_Color c = i % 2 ? SDL_Color{120, 200, 255, 255} : SDL_Color{255, 120, 200, 255};
        quad({base - 14, 0}, {base + 14, 0}, {base + sway + 120, float(H)}, {base + sway - 120, float(H)}, alpha(c, .22f),
             alpha(c, .22f), alpha(c, 0), alpha(c, 0));
    }
    glow(640, 760, 1500, 520, {255, 150, 90, Uint8(60 + 40 * kick)});
    // The crowd: two rows of silhouettes bobbing on the beat.
    for (int row = 0; row < (crowd ? 2 : 0); ++row)
        for (int i = 0; i < 26; ++i) {
            const float x = 20 + i * 50.f + (row ? 25 : 0) + hash01(uint32_t(i * 7 + row)) * 14;
            const float bob = kick * (6 + 6 * hash01(uint32_t(i * 13 + row))) * (i % 3 == row ? 1.f : .4f);
            const float y = (row ? 680 : 650) - bob;
            const SDL_Color c = row ? SDL_Color{10, 6, 14, 255} : SDL_Color{26, 14, 30, 255};
            disc(x, y, 17, 19, c, c, 14);
            rect(x - 26, y + 14, 52, 80, c);
            if (hash01(uint32_t(i * 31 + row)) > .7f) // a raised hand
                thickLine(x + 18, y + 18, x + 30, y - 40 - bob, 9, c);
        }
}
// The grade, over the finished frame. This used to be blitted as part of the
// wall, which put it *behind* the highway, the gems and the HUD: every layer
// then carried its own separate lighting and the image read as pasted-together
// parts. Run last, the same vignette, scanlines and grain fall across all of it
// at once, which is most of what makes a frame look photographed rather than
// assembled.
void grade(double time) {
    // Softer than when this sat behind the scene: over the HUD a heavy vignette
    // eats the controller hints along the bottom edge.
    blit(vignetteTex, 0, 0, W, H, {255, 255, 255, 110});
    // Scanlines and grain are the optional old TV filter now; the clean
    // picture is the Vinyl Edition look.
    if (!grainOn) {
        flushBatch();
        return;
    }
    blit(scanTex, 0, 0, W, H);
    // Tile the grain at 1:1. Stretching one tile over the screen turns the noise
    // into visible blocks, which looks like a compression artefact rather than
    // emulsion. Jump a whole tile each frame so it never sits still, and keep it
    // faint: grain should be felt, not seen.
    // The grain is ~15 tiled fullscreen blits every frame. It is free on desktop
    // and has never been measured on console, so it is the one effect that can
    // be turned off on its own when frames are tight - split-screen above all.
    const auto step = uint32_t(time * 24);
    const float ox = hash01(step * 2 + 1) * 256, oy = hash01(step * 2 + 7) * 256;
    for (float ty = -oy; ty < H; ty += 256)
        for (float tx = -ox; tx < W; tx += 256)
            blit(grainTex, tx, ty, 256, 256, {255, 255, 255, 22});
    flushBatch(); // the frame is complete: everything must reach the screen
}
void setGrain(bool on) { grainOn = on; }
void tape(float cx, float cy, float w, float h, float angleDeg, float shade) {
    // A strip of dark glass at the given tilt, lit along its top edge.
    const float a = angleDeg * Tau / 360;
    auto at = [&](float dx, float dy) { return rotate({cx + dx, cy + dy}, {cx, cy}, a); };
    const float hw = w / 2, hh = h / 2;
    const Uint8 k = u8(255 * (.55f + .45f * shade));
    softShadow(cx, cy + 10, w + 50, h + 50, .5f);
    quad(at(-hw - 1, -hh - 1), at(hw + 1, -hh - 1), at(hw + 1, hh + 1), at(-hw - 1, hh + 1), {239, 230, 210, Uint8(40 * k / 255)});
    quad(at(-hw, -hh), at(hw, -hh), at(hw, hh), at(-hw, hh), {Uint8(22 * k / 255), Uint8(20 * k / 255), Uint8(30 * k / 255), 235});
}
void plate(float x, float y, float w, float h) { panel(x, y, w, h, 12); }
void card(float x, float y, float w, float h, SDL_Color paper) {
    (void)paper; // the old paper cards are glass panels now
    panel(x, y, w, h, 12);
}
void highlight(float x, float y, float w, float h, SDL_Color c) {
    // The selected row: a gold wash fading to the right and a bar on its left.
    const SDL_Color a0 = alpha(c, .32f), a1 = alpha(c, .08f), a2 = alpha(c, 0);
    quad({x, y}, {x + w * .7f, y}, {x + w * .7f, y + h}, {x, y + h}, a0, a1, a1, a0);
    quad({x + w * .7f, y}, {x + w, y}, {x + w, y + h}, {x + w * .7f, y + h}, a1, a2, a2, a1);
    rect(x, y, 4, h, c);
}
void burnedCd(float cx, float cy, float r, double time) {
    disc(cx + 10, cy + 14, r * 1.04f, r * 1.04f, {0, 0, 0, 160}, {0, 0, 0, 0}, 64);
    disc(cx, cy, r, r, {210, 212, 222, 255}, {168, 170, 182, 255}, 64);
    // Recordable dye with a rainbow sheen that sweeps as the disc spins.
    const int n = 96;
    const float rot = float(time) * .9f, outer = r * .965f, inner = r * .34f;
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    for (int i = 0; i <= n; ++i) {
        float a = i * Tau / n;
        float sheen = std::pow(std::abs(std::cos(a - rot)), 6.0f);
        float hue = a * 2 + rot * 2;
        SDL_Color rainbow{u8(127 + 127 * std::sin(hue)), u8(127 + 127 * std::sin(hue + 2.1f)),
                          u8(127 + 127 * std::sin(hue + 4.2f)), 255};
        SDL_Color dye = mix({92, 70, 118, 255}, {150, 172, 190, 255}, .35f + .3f * std::sin(a * 3 + rot));
        SDL_Color c = mix(dye, rainbow, sheen * .55f);
        c = mix(c, {255, 255, 255, 255}, sheen * sheen * .45f);
        v.push_back({{cx + std::cos(a) * outer, cy + std::sin(a) * outer}, c, {0, 0}});
        v.push_back({{cx + std::cos(a) * inner, cy + std::sin(a) * inner}, shade(c, .8f), {0, 0}});
        if (i < n) {
            int b = i * 2;
            idx.insert(idx.end(), {b, b + 1, b + 2, b + 2, b + 1, b + 3});
        }
    }
    geometry(nullptr, v, idx);
    // Burn line where the data stops.
    for (int ring = 0; ring < 2; ++ring) {
        float rr = r * (.74f + ring * .005f);
        std::vector<SDL_FPoint> pts = outline(cx, cy, rr, rr, false, 96);
        for (size_t i = 0; i < pts.size(); ++i)
            thickLine(pts[i].x, pts[i].y, pts[(i + 1) % pts.size()].x, pts[(i + 1) % pts.size()].y, 1.5f, {40, 30, 60, 70});
    }
    disc(cx, cy, inner, inner, {226, 228, 236, 235}, {196, 198, 210, 235}, 48);
    disc(cx, cy, r * .2f, r * .2f, {120, 122, 134, 255}, {176, 178, 190, 255}, 40);
    disc(cx, cy, r * .085f, r * .085f, {8, 8, 10, 255}, {16, 16, 20, 255}, 32);
}
Image decodeArtwork(const fs::path &folder) {
    // Clone Hero folders keep cover art next to the chart under a handful of
    // names. One listing answers all of them; a stat per name is slow on the SD card.
    const auto files = FolderFiles::list(folder);
    for (const char *name : {"album.png", "album.jpg", "album.jpeg", "cover.png", "cover.jpg", "cover.jpeg"}) {
        const fs::path file = files.find(name);
        if (file.empty())
            continue;
        SDL_RWops *rw = SDL_RWFromFile(file.string().c_str(), "rb");
        if (!rw)
            continue;
        std::vector<Uint8> data(size_t(std::max<Sint64>(0, SDL_RWsize(rw))));
        const size_t got = data.empty() ? 0 : SDL_RWread(rw, data.data(), 1, data.size());
        SDL_RWclose(rw);
        if (got != data.size() || data.empty())
            continue;
        Image image = decodeImage(std::string(data.begin(), data.end()));
        if (!image.rgba.empty())
            return image;
    }
    return {};
}
Image decodeImage(const std::string &bytes, int maxSide) {
    if (bytes.empty() || bytes.size() > (16u << 20))
        return {};
    int w = 0, h = 0, channels = 0;
    Uint8 *pixels = stbi_load_from_memory(reinterpret_cast<const Uint8 *>(bytes.data()), int(bytes.size()), &w, &h,
                                          &channels, 4);
    if (!pixels)
        return {};
    // Covers are drawn at a few hundred pixels at most; a 3000 px scan would
    // only cost upload time and texture memory. Box-filter it down.
    const int factor = std::max(1, (std::max(w, h) + maxSide - 1) / maxSide);
    Image image;
    image.w = w / factor, image.h = h / factor;
    image.rgba.resize(size_t(image.w) * size_t(image.h) * 4);
    for (int y = 0; y < image.h; ++y)
        for (int x = 0; x < image.w; ++x)
            for (int c = 0; c < 4; ++c) {
                unsigned sum = 0;
                for (int dy = 0; dy < factor; ++dy)
                    for (int dx = 0; dx < factor; ++dx)
                        sum += pixels[(size_t(y * factor + dy) * size_t(w) + size_t(x * factor + dx)) * 4 + size_t(c)];
                image.rgba[(size_t(y) * size_t(image.w) + size_t(x)) * 4 + size_t(c)] = Uint8(sum / unsigned(factor * factor));
            }
    stbi_image_free(pixels);
    if (image.w <= 0 || image.h <= 0)
        return {};
    return image;
}
SDL_Texture *uploadArtwork(const Image &image) {
    if (image.rgba.empty())
        return nullptr;
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormatFrom(const_cast<Uint8 *>(image.rgba.data()), image.w, image.h, 32,
                                                              image.w * 4, SDL_PIXELFORMAT_RGBA32);
    SDL_Texture *t = surface ? SDL_CreateTextureFromSurface(renderer, surface) : nullptr;
    SDL_FreeSurface(surface);
    if (t) {
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    }
    return t;
}
SDL_Texture *assetImage(const std::string &relative) {
    auto found = assetImages.find(relative);
    if (found != assetImages.end())
        return found->second;
    const auto bytes = readAsset(relative);
    SDL_Texture *t = uploadArtwork(decodeImage(std::string(bytes.begin(), bytes.end()), 2048));
    if (!t)
        SDL_Log("Switch Hero: missing picture %s", relative.c_str());
    assetImages[relative] = t;
    return t;
}
void dropPicture(const std::string &relative) {
    auto found = assetImages.find(relative);
    if (found == assetImages.end())
        return;
    if (found->second)
        SDL_DestroyTexture(found->second);
    assetImages.erase(found);
}
void texture(SDL_Texture *t, float x, float y, float w, float h, SDL_Color mod) { blit(t, x, y, w, h, mod); }
std::vector<Uint8> assetBytes(const std::string &relative) { return readAsset(relative); }
void picture(const std::string &relative, float x, float y, float w, float h, SDL_Color mod) {
    const bool backdrop = relative.rfind("menu/backdrop", 0) == 0;
    if (backdrop)
        ++motionHold; // backdrops stay put while a page slides in over them
    struct Release {
        bool on;
        ~Release() {
            if (on)
                --motionHold;
        }
    } release{backdrop};
    SDL_Texture *t = assetImage(relative);
    if (!t)
        return;
    if (w < 0 || h < 0) {
        int tw = 0, th = 0;
        SDL_QueryTexture(t, nullptr, nullptr, &tw, &th);
        w = float(tw), h = float(th);
    }
    blit(t, x, y, w, h, mod);
}
namespace deck {
float liftY = 0, liftX = 0; // the whole turntable moved by this much (the menu's entrance and layout)
// The turntable was drawn flat (540 x 420 units) and tilted isometrically with
// a CSS 3D transform; this is that transform, so flat layers (the record, the arm)
// land exactly on the pre-tilted body. Matches tools/menu art.
SDL_FPoint project(float x, float y, float z = 0) {
    // Isometric: rotateX(56deg) rotateZ(-32deg) scale(.9), no perspective;
    // z is height above the turntable's top, in the same units.
    float px = (x - 270) * .9f, py = (y - 210) * .9f;
    const float a = -32 * Tau / 360, b = 56 * Tau / 360;
    const float rx = px * std::cos(a) - py * std::sin(a), ry = px * std::sin(a) + py * std::cos(a);
    return {900 + liftX + rx, 322 + liftY + ry * std::cos(b) - z * .9f * std::sin(b)};
}
// Smooth in-out between keyframes, as CSS ease-in-out does it.
float ease(float t) { return t * t * (3 - 2 * t); }
struct ArmKey {
    float at, angle, scale, lift; // lift 1 = raised (shadow further away)
};
// The stylus meets the lead-in groove at about 4.5 degrees and reaches the
// run-out near the label at about 23; between, it tracks slowly inward.
constexpr ArmKey armKeys[] = {{0, -8, 1.03f, 1},      {.07f, -8, 1.03f, 1},   {.17f, 4, 1.03f, 1},   {.21f, 4.5f, 1, 0},
                              {.40f, 10, 1, 0},       {.41f, 9.7f, 1, 0},     {.60f, 16, 1, 0},      {.61f, 15.7f, 1, 0},
                              {.80f, 22.5f, 1, 0},    {.84f, 22.5f, 1.03f, 1}, {.96f, -8, 1.03f, 1}, {1, -8, 1.03f, 1}};
ArmKey armAt(double time) {
    const float t = float(std::fmod(time, 18.0) / 18.0);
    for (size_t i = 0; i + 1 < std::size(armKeys); ++i)
        if (t <= armKeys[i + 1].at) {
            const ArmKey &a = armKeys[i], &b = armKeys[i + 1];
            const float f = ease((t - a.at) / std::max(1e-4f, b.at - a.at));
            return {t, a.angle + (b.angle - a.angle) * f, a.scale + (b.scale - a.scale) * f, a.lift + (b.lift - a.lift) * f};
        }
    return armKeys[0];
}
// A flat picture covering the rectangle (x0, y0)-(x1, y1) of the drawing,
// turned by `angle` degrees and scaled around (px, py), then shifted by
// (dx, dy), drawn through the tilt as a grid so it bends with the perspective.
void flatLayer(SDL_Texture *t, float x0, float y0, float x1, float y1, float px, float py, float angle, float scale,
               float dx, float dy, SDL_Color c) {
    if (!t)
        return;
    constexpr int nx = 4, ny = 10;
    const float a = angle * Tau / 360, ca = std::cos(a) * scale, sa = std::sin(a) * scale;
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    for (int j = 0; j <= ny; ++j)
        for (int i = 0; i <= nx; ++i) {
            const float u = float(i) / nx, w = float(j) / ny;
            const float x = x0 + (x1 - x0) * u - px, y = y0 + (y1 - y0) * w - py;
            v.push_back({project(px + x * ca - y * sa + dx, py + x * sa + y * ca + dy), c, {u, w}});
            if (i < nx && j < ny) {
                const int k = j * (nx + 1) + i;
                idx.insert(idx.end(), {k, k + 1, k + nx + 1, k + 1, k + nx + 2, k + nx + 1});
            }
        }
    mesh(t, v, idx);
}
// The tonearm, built in 3D over the turntable rather than painted flat: a
// chrome pillar, a counterweight, an S-curved tube held level above the
// record, a headshell and a cartridge whose stylus reaches down to the vinyl.
// Its shadow falls on the record below and slides away as the arm lifts.
void tonearm(const ArmKey &k) {
    const float px = 468, py = 86;                   // pivot
    const float pillar = 40, level = 34;             // heights of the bearing and the tube
    const float lift = 16 * k.lift;                  // how far the head end rises when lifted
    const float a = k.angle * Tau / 360, ca = std::cos(a), sa = std::sin(a);
    auto turn = [&](float x, float y) { return SDL_FPoint{px + (x - px) * ca - (y - py) * sa, py + (x - px) * sa + (y - py) * ca}; };
    // The tube's path in the flat drawing: down from the pivot, then curving to the head.
    std::vector<SDL_FPoint> path;
    for (int i = 0; i <= 6; ++i) // straight run
        path.push_back(turn(px - 8 * i / 6.0f, py + 120 * i / 6.0f));
    for (int i = 1; i <= 10; ++i) { // quadratic bend to the headshell
        const float t = i / 10.0f, u = 1 - t;
        const float x = u * u * (px - 8) + 2 * u * t * (px - 14) + t * t * (px - 60);
        const float y = u * u * (py + 120) + 2 * u * t * (py + 170) + t * t * (py + 214);
        path.push_back(turn(x, y));
    }
    const size_t n = path.size();
    auto heightAt = [&](size_t i) { return level + lift * float(i) / float(n - 1); };
    // Shadow on the record, offset away from the light, softer when lifted.
    const float sx = 10 + 14 * k.lift, sy = 16 + 20 * k.lift;
    for (size_t i = 0; i < n; i += 2) {
        const SDL_FPoint s0 = project(path[i].x + sx, path[i].y + sy);
        softShadow(s0.x, s0.y, 28 + 10 * k.lift, 20 + 8 * k.lift, .45f - .15f * k.lift);
    }
    const SDL_FPoint hs = project(path[n - 1].x + sx, path[n - 1].y + sy);
    softShadow(hs.x, hs.y, 60, 36, .45f - .15f * k.lift);
    // Counterweight behind the pivot, along the arm's line.
    const SDL_FPoint back0 = turn(px + 2, py - 22), back1 = turn(px + 5, py - 54);
    {
        const SDL_FPoint c0 = project(back0.x, back0.y, level), c1 = project(back1.x, back1.y, level);
        thickLine(c0.x, c0.y + 2, c1.x, c1.y + 2, 24, {24, 26, 31, 255});
        thickLine(c0.x, c0.y, c1.x, c1.y, 22, {58, 62, 70, 255});
        thickLine(c0.x, c0.y - 4, c1.x, c1.y - 4, 8, {150, 156, 166, 255});
        disc(c1.x, c1.y, 11, 11, {120, 126, 136, 255}, {40, 42, 48, 255}, 24);
        const SDL_FPoint t0 = project(px, py, level);
        thickLine(t0.x, t0.y, c0.x, c0.y, 7, {120, 126, 136, 255});
    }
    // The pillar: a chrome cylinder standing on the bearing plate.
    {
        const SDL_FPoint b0 = project(px, py, 0), b1 = project(px, py, pillar);
        const float r = 15;
        quad({b0.x - r, b0.y}, {b0.x + r, b0.y}, {b1.x + r, b1.y}, {b1.x - r, b1.y}, {70, 74, 82, 255}, {200, 206, 214, 255},
             {200, 206, 214, 255}, {70, 74, 82, 255});
        disc(b0.x, b0.y, r, r * .56f, {70, 74, 82, 255}, {120, 126, 136, 255}, 28);
        quad({b0.x - r, b0.y}, {b0.x + r, b0.y}, {b1.x + r, b1.y}, {b1.x - r, b1.y}, {60, 64, 72, 255}, {214, 220, 228, 255},
             {214, 220, 228, 255}, {60, 64, 72, 255});
        disc(b1.x, b1.y, r, r * .56f, {236, 240, 246, 255}, {150, 156, 166, 255}, 28);
    }
    // The tube: a dark edge, the chrome body and a running highlight on top.
    std::vector<SDL_FPoint> tube;
    for (size_t i = 0; i < n; ++i)
        tube.push_back(project(path[i].x, path[i].y, heightAt(i)));
    auto stroke = [&](float w, float dy, SDL_Color c) {
        for (size_t i = 0; i + 1 < n; ++i)
            thickLine(tube[i].x, tube[i].y + dy, tube[i + 1].x, tube[i + 1].y + dy, w, c);
        for (size_t i = 1; i + 1 < n; ++i)
            disc(tube[i].x, tube[i].y + dy, w / 2, w / 2, c, c, 12);
    };
    stroke(10, 1.5f, {30, 32, 38, 255});
    stroke(8, 0, {150, 156, 168, 255});
    stroke(3, -2, {246, 248, 252, 255});
    // The headshell: a small chrome plate at the end of the tube, turned to the
    // groove, with its front edge showing thickness; the cartridge hangs under it.
    const SDL_FPoint head = path[n - 1];
    const float hz = heightAt(n - 1);
    const float ha = a + 42 * Tau / 360, hc = std::cos(ha), hsn = std::sin(ha);
    auto shell = [&](float u, float v, float z) {
        return project(head.x + u * hc - v * hsn, head.y + u * hsn + v * hc, z);
    };
    const float u0 = -20, u1 = 26, v0 = -12, v1 = 12;
    // Cartridge and stylus first, so the shell sits over them.
    const float stylusTip = 3 + lift; // touches the record when lowered
    {
        const SDL_FPoint c0 = shell(0, 0, hz - 4), c1 = shell(0, 0, std::max(stylusTip + 8, hz - 16));
        thickLine(c0.x, c0.y, c1.x, c1.y, 15, {22, 21, 26, 255});
        thickLine(c0.x - 4, c0.y, c1.x - 4, c1.y, 3, {70, 68, 80, 255});
        const SDL_FPoint tip = shell(0, 0, stylusTip);
        thickLine(c1.x, c1.y, tip.x, tip.y, 3, {255, 138, 42, 255});
        if (k.lift < .5f)
            glow(tip.x, tip.y, 18, 10, {255, 160, 80, 90});
    }
    const SDL_FPoint t00 = shell(u0, v0, hz), t10 = shell(u1, v0, hz), t11 = shell(u1, v1, hz), t01 = shell(u0, v1, hz);
    const SDL_FPoint d10 = shell(u1, v0, hz - 5), d11 = shell(u1, v1, hz - 5), d01 = shell(u0, v1, hz - 5);
    quad(t01, t11, d11, d01, {70, 74, 82, 255});  // front edge
    quad(t10, t11, d11, d10, {96, 100, 110, 255}); // side edge
    quad(t00, t10, t11, t01, {226, 230, 236, 255}, {170, 176, 186, 255}, {120, 126, 136, 255}, {190, 196, 204, 255});
    // The finger lift sticking out to the side.
    const SDL_FPoint f0 = shell(6, v1, hz), f1 = shell(10, v1 + 14, hz + 4);
    thickLine(f0.x, f0.y, f1.x, f1.y, 3, {200, 206, 214, 255});
}
} // namespace deck
void turntable(double time, float dy, float dx, float recordDy, double spinAngle) {
    deck::liftY = dy, deck::liftX = dx;
    picture("menu/turntable-body.png", 565 + dx, 160 + dy);
    // The record: rings of a fan whose texture turns at 33 1/3 rpm (or as told).
    if (SDL_Texture *rec = assetImage("menu/record.png")) {
        const float spin = spinAngle >= 0 ? float(std::fmod(spinAngle, double(Tau))) : float(std::fmod(time, 1.8) / 1.8) * Tau;
        constexpr int seg = 72;
        constexpr float radii[] = {0, .18f, .4f, .7f, 1};
        std::vector<SDL_Vertex> v;
        std::vector<int> idx;
        for (float r : radii)
            for (int i = 0; i < seg; ++i) {
                const float a = float(i) * Tau / seg;
                SDL_FPoint at = deck::project(232 + std::cos(a) * 180 * r, 212 + std::sin(a) * 180 * r);
                at.y += recordDy;
                v.push_back({at, {255, 255, 255, 255}, {.5f + .5f * r * std::cos(a - spin), .5f + .5f * r * std::sin(a - spin)}});
            }
        for (int ring = 0; ring + 1 < int(std::size(radii)); ++ring)
            for (int i = 0; i < seg; ++i) {
                const int a0 = ring * seg + i, a1 = ring * seg + (i + 1) % seg, b0 = a0 + seg, b1 = a1 + seg;
                idx.insert(idx.end(), {a0, b0, a1, a1, b0, b1});
            }
        mesh(rec, v, idx);
    }
    picture("menu/turntable-sheen.png", 774 + dx, 240 + dy + recordDy);
    deck::tonearm(deck::armAt(time));
    deck::liftY = 0, deck::liftX = 0;
}
SDL_Texture *loadArtwork(const fs::path &folder) { return uploadArtwork(decodeArtwork(folder)); }
// Album art as a printed square, the way a cover sits in a CD case.
void photo(SDL_Texture *art, float cx, float cy, float size, float angleDeg, float shade) {
    if (!art)
        return;
    const float border = std::max(6.0f, size * .05f), outer = size + border * 2;
    const float a = angleDeg * Tau / 360;
    auto corner = [&](float dx, float dy) { return rotate({cx + dx, cy + dy}, {cx, cy}, a); };
    const float half = outer / 2;
    quad(corner(-half + 5, -half + 9), corner(half + 5, -half + 9), corner(half + 5, half + 9),
         corner(-half + 5, half + 9), {0, 0, 0, 150});
    quad(corner(-half, -half), corner(half, -half), corner(half, half), corner(-half, half),
         {242, 242, 236, 255}, {242, 242, 236, 255}, {206, 206, 200, 255}, {214, 214, 208, 255});
    // Through the batch like every other sprite, so it lands after its border
    // rather than under it (a direct draw here went out before the queued
    // border and was painted over white).
    const Uint8 v = u8(255 * shade);
    blitRotated(art, cx, cy, size, size, angleDeg, {v, v, v, 255});
}
std::vector<SDL_FPoint> roundOutline(float x, float y, float w, float h, float r) {
    r = std::clamp(r, 0.0f, std::min(w, h) / 2);
    std::vector<SDL_FPoint> pts;
    const float cx[4] = {x + w - r, x + w - r, x + r, x + r}, cy[4] = {y + r, y + h - r, y + h - r, y + r};
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i <= 6; ++i) {
            const float a = -Tau / 4 + (c + float(i) / 6) * Tau / 4;
            pts.push_back({cx[c] + std::cos(a) * r, cy[c] + std::sin(a) * r});
        }
    return pts;
}
// Vinyl Edition: panels, chips and buttons are near square; corners round
// by this much at most, however round a caller asks for.
constexpr float cornerCap = 3;
void roundRect(float x, float y, float w, float h, float r, SDL_Color fill, SDL_Color edge) {
    if (w <= 0 || h <= 0)
        return;
    r = std::min(r, cornerCap);
    if (edge.a) // a ring, so a translucent fill does not show the border through it
        ring(roundOutline(x - 1, y - 1, w + 2, h + 2, r + 1), roundOutline(x, y, w, h, r), edge, edge);
    flat(roundOutline(x, y, w, h, r), fill);
}
void panel(float x, float y, float w, float h, float r) {
    // A soft shadow, then the border as a ring and the glass inside it.
    r = std::min(r, cornerCap);
    blit(shadowTex, x - 30, y - 10, w + 60, h + 60, {255, 255, 255, 150});
    ring(roundOutline(x - 1, y - 1, w + 2, h + 2, r + 1), roundOutline(x, y, w, h, r), ink::panelEdge, ink::panelEdge);
    flat(roundOutline(x, y, w, h, r), ink::panelFill);
}
void arc(float cx, float cy, float r0, float r1, float a0, float a1, SDL_Color c) {
    if (a1 <= a0)
        return;
    const int n = std::max(2, int((a1 - a0) / Tau * 64));
    std::vector<SDL_FPoint> outer, inner;
    for (int i = 0; i <= n; ++i) {
        const float a = a0 + (a1 - a0) * float(i) / n;
        outer.push_back({cx + std::cos(a) * r1, cy + std::sin(a) * r1});
        inner.push_back({cx + std::cos(a) * r0, cy + std::sin(a) * r0});
    }
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    for (size_t i = 0; i < outer.size(); ++i) {
        v.push_back({outer[i], c, {0, 0}});
        v.push_back({inner[i], c, {0, 0}});
        if (i + 1 < outer.size()) {
            const int b = int(i * 2);
            idx.insert(idx.end(), {b, b + 1, b + 2, b + 2, b + 1, b + 3});
        }
    }
    geometry(nullptr, v, idx);
}
void progressBar(float x, float y, float w, float h, float fill, SDL_Color c, SDL_Color c2) {
    roundRect(x, y, w, h, h / 2, {255, 255, 255, 30});
    fill = std::clamp(fill, 0.0f, 1.0f);
    if (fill <= 0)
        return;
    const float fw = std::max(h, w * fill);
    glow(x + fw / 2, y + h / 2, fw + 24, h * 5, alpha(c, .35f));
    if (c2.a) {
        // A left-to-right gradient: a dark start fading up to the full colour.
        const auto pts = roundOutline(x, y, fw, h, h / 2);
        std::vector<SDL_Vertex> v;
        std::vector<int> idx;
        v.push_back({{x + fw / 2, y + h / 2}, mix(c2, c, .5f), {0, 0}});
        for (size_t i = 0; i < pts.size(); ++i) {
            v.push_back({pts[i], mix(c2, c, (pts[i].x - x) / fw), {0, 0}});
            idx.insert(idx.end(), {0, int(i + 1), int((i + 1) % pts.size() + 1)});
        }
        geometry(nullptr, v, idx);
    } else
        roundRect(x, y, fw, h, h / 2, c);
}
void star(float cx, float cy, float r, float angleDeg, SDL_Color fill, SDL_Color edge) {
    auto pts = [&](float s) {
        std::vector<SDL_FPoint> p;
        for (int i = 0; i < 10; ++i) {
            float a = -Tau / 4 + i * Tau / 10 + angleDeg * Tau / 360;
            float rr = (i % 2 ? .45f : 1) * r * s;
            p.push_back({cx + std::cos(a) * rr, cy + std::sin(a) * rr});
        }
        return p;
    };
    // Flat and clean: a soft drop shadow and one solid fill. `edge` only
    // tints the shadow when it is lighter than black.
    (void)edge;
    std::vector<SDL_FPoint> sh = pts(1.05f);
    for (auto &q : sh)
        q.x += r * .08f, q.y += r * .14f;
    fan(sh, {cx + r * .08f, cy + r * .14f}, {0, 0, 0, 70}, {0, 0, 0, 70});
    fan(pts(1), {cx, cy}, fill, fill);
}
void sticker(float cx, float cy, float r, float angleDeg, SDL_Color fill, const std::string &label) {
    // A round badge: the colour in a thin bright ring, the label upright.
    (void)angleDeg;
    glow(cx, cy, r * 3, r * 3, alpha(fill, .35f));
    disc(cx, cy, r, r, mix(fill, {255, 255, 255, 255}, .5f), mix(fill, {255, 255, 255, 255}, .5f), 40);
    disc(cx, cy, r * .9f, r * .9f, mix(fill, {255, 255, 255, 255}, .1f), shade(fill, .7f), 40);
    Style s;
    s.face = Face::Stencil, s.size = r * .78f, s.align = Align::Center;
    s.top = s.bottom = {255, 255, 255, 255};
    s.maxWidth = r * 1.8f;
    text(cx, cy - s.size * .6f, label, s);
}
void button(float x, float y, const std::string &glyph, const std::string &label) {
    disc(x + 13, y + 13, 13, 13, {239, 230, 210, 255}, {226, 216, 194, 255}, 24);
    Style g;
    g.face = Face::Body, g.size = glyph.size() > 1 ? 11 : 15, g.align = Align::Center;
    g.top = g.bottom = {27, 24, 21, 255};
    // Centred on the disc by the glyph's ink, measured off screenshots of
    // Barlow Condensed: capitals sit .33 of the size below the text's top and
    // stand .73 of it tall; '+' and '-' are maths signs centred lower still.
    const bool sign = glyph == "+" || glyph == "-";
    text(x + 13, y + 13 - g.size * (sign ? .73f : .7f), glyph, g);
    Style l;
    l.face = Face::Body, l.size = 17, l.top = l.bottom = {207, 198, 180, 255}, l.tracking = 1.2f;
    text(x + 34, y + 1, label, l);
}
void fretButton(float x, float y, size_t lane, const std::string &label) {
    const SDL_Color c = lanes[std::min(lane, lanes.size() - 1)];
    disc(x + 14, y + 15, 15, 15, {0, 0, 0, 160}, {0, 0, 0, 0}, 20);
    disc(x + 13, y + 13, 14, 14, {210, 212, 222, 255}, {90, 92, 104, 255}, 20);
    disc(x + 13, y + 13, 11, 11, mix(c, {255, 255, 255, 255}, .25f), mix(c, {0, 0, 0, 255}, .45f), 20);
    disc(x + 11, y + 9, 5, 3, {255, 255, 255, 110}, {255, 255, 255, 0}, 12);
    if (!label.empty()) {
        Style l;
        l.face = Face::Body, l.size = 17, l.top = l.bottom = ink::dim;
        text(x + 34, y + 1, label, l); // capitals centred on the button
    }
}
void ledMeter(float x, float y, float w, float h, int segments, float fill, bool active, double time) {
    // A slim track with a solid fill, notched into segments.
    const SDL_Color track = {43, 39, 35, 235}, border = {68, 62, 54, 255};
    rect(x - 3, y - 3, w + 6, h + 6, track);
    rect(x - 3, y - 3, w + 6, 1, border), rect(x - 3, y + h + 2, w + 6, 1, border);
    rect(x - 3, y - 3, 1, h + 6, border), rect(x + w + 2, y - 3, 1, h + 6, border);
    const float pulse = active ? .78f + .22f * std::sin(float(time) * 10) : 1;
    const float f = std::clamp(fill, 0.0f, 1.0f);
    const SDL_Color c = active ? mix(ink::power, {255, 255, 255, 255}, .25f) : ink::power;
    if (f > 0) {
        if (active)
            glow(x + w * f / 2, y + h / 2, w * f + 40, h * 4, alpha(c, .35f * pulse));
        rect(x, y, w * f, h, alpha(c, pulse));
        rect(x, y, w * f, std::max(1.0f, h * .3f), {255, 255, 255, 50});
    }
    // Segment notches; a filled-up segment reads at a glance.
    for (int i = 1; i < segments; ++i)
        rect(x + w * float(i) / segments - 1, y, 2, h, track);
}

void rockMeter(float x, float y, float w, float h, float value, double time, bool danger) {
    const float pulse = danger ? .5f + .5f * std::sin(float(time) * 12) : 0;
    const SDL_Color red = {232, 72, 60, 255}, yellow = ink::acid, green = {122, 211, 168, 255};
    const SDL_Color track = {43, 39, 35, 235};
    const SDL_Color border = danger ? mix({68, 62, 54, 255}, red, pulse) : SDL_Color{68, 62, 54, 255};
    rect(x - 4, y - 4, w + 8, h + 8, track);
    rect(x - 4, y - 4, w + 8, 2, border), rect(x - 4, y + h + 2, w + 8, 2, border);
    rect(x - 4, y - 4, 2, h + 8, border), rect(x + w + 2, y - 4, 2, h + 8, border);
    // Faint zones: red at the bottom, yellow in the middle, green on top.
    rect(x, y, w, h * .38f, alpha(green, .14f));
    rect(x, y + h * .38f, w, h * .34f, alpha(yellow, .12f));
    rect(x, y + h * .72f, w, h * .28f, alpha(red, .16f));
    // Solid fill up to the value, in the colour of the zone it reaches.
    const float v = std::clamp(value, 0.0f, 1.0f);
    const SDL_Color c = v < .28f ? red : v < .62f ? yellow : green;
    const float fh = h * v;
    if (danger)
        glow(x + w / 2, y + h - fh / 2, w * 3, fh + 40, alpha(red, .25f * pulse));
    rect(x, y + h - fh, w, fh, c);
    rect(x, y + h - fh, w * .3f, fh, {255, 255, 255, 40});
    for (int i = 1; i < 10; ++i)
        rect(x, y + h * float(i) / 10 - 1, w, 2, track);
    // The marker: a cream bar across the track with notches either side.
    const float ny = y + h - fh;
    rect(x - 8, ny - 2, w + 16, 4, ink::paper);
    quad({x - 16, ny - 7}, {x - 8, ny}, {x - 16, ny + 7}, {x - 16, ny}, ink::paper);
    quad({x + w + 16, ny - 7}, {x + w + 8, ny}, {x + w + 16, ny + 7}, {x + w + 16, ny}, ink::paper);
}
// ---------------------------------------------------------------- highway
void prepareGems() {
    auto &gems = paletteSet().gems;
    for (size_t i = 0; i < gems.size(); ++i)
        for (int style = 0; style < GemStyles; ++style)
            if (!gems[i][size_t(style)])
                gems[i][size_t(style)] = gem3d::texture(i == PowerColor ? ink::power : lanes[i], GemStyle(style));
}
void gem(size_t color, GemStyle style, float x, float y, float w, Uint8 a, float squash) {
    auto &tex = paletteSet().gems[color][size_t(style)];
    if (!tex)
        tex = gem3d::texture(color == PowerColor ? ink::power : lanes[color], style);
    const float scale = w / (SpriteRx * 2);
    blit(tex, x - SpriteCx * scale, y - SpriteCy * scale * squash, SpriteW * scale, SpriteH * scale * squash,
         {255, 255, 255, a});
}
void receptor(size_t lane, float x, float y, float w, bool pressed, bool power, float hitFlash) {
    const float scale = w / (SpriteRx * 2);
    SDL_Color c = power ? ink::power : lanes[lane];
    if (pressed)
        glow(x, y + 10, w * 1.9f, w * .75f, alpha(c, .8f)); // neon underglow
    blit(paletteSet().receptors[lane][pressed ? 1 : 0], x - SpriteCx * scale, y - SpriteCy * scale, SpriteW * scale,
         SpriteH * scale);
    if (hitFlash > 0) {
        // A hit, not just a press: the neon lining flares white-hot.
        const float ring = w * (.95f + .25f * (1 - hitFlash));
        blit(ringTex, x - ring / 2, y - ring * .215f, ring, ring * .43f, {255, 255, 255, u8(255 * hitFlash)});
        glow(x, y, w * 1.7f, w * .7f, alpha(c, .9f * hitFlash));
    }
}
void board(Board surface, const std::array<SDL_FPoint, 4> &p, float v0, float v1, SDL_Color tint) {
    auto &texture = boardTex[size_t(std::clamp(int(surface), 0, BoardCount - 1))];
    if (!texture)
        texture = upload(paintBoard(surface), SDL_BLENDMODE_BLEND);
    geometry(texture,
             {{p[0], tint, {0, v0}}, {p[1], tint, {1, v0}}, {p[2], tint, {1, v1}}, {p[3], tint, {0, v1}}},
             {0, 1, 2, 0, 2, 3});
}
void fire(const Fire &f, float strike, double time, bool power) {
    const auto &flames = flameTex[power ? 1 : 0];
    const SDL_Color laneGlow = power ? ink::power : lanes[size_t(f.lane)];
    const SDL_Color spark = power ? SDL_Color{190, 236, 255, 255} : SDL_Color{255, 196, 84, 255};
    const int frame = int(time * 30 + f.seed % FlameFrames) % FlameFrames;
    if (f.sustain) {
        const float flicker = .88f + .12f * std::sin(float(time) * 37 + float(f.seed));
        glow(f.x, strike, 170, 90, alpha(laneGlow, .55f * flicker));
        glow(f.x, strike, 64, 30, {255, 255, 255, 150});
        const float h = 70 * flicker;
        blit(flames[frame], f.x - 55, strike - h * .9f, 110, h, {255, 255, 255, 235});
        blit(flames[(frame + 3) % FlameFrames], f.x - 38, strike - h * .8f, 76, h * .78f, {255, 255, 255, 170});
        // Sparks streaming up off the held note.
        for (int i = 0; i < 4; ++i) {
            const double cycle = time * 1.9 + hash01(f.seed + uint32_t(i) * 7);
            const float life = float(cycle - std::floor(cycle));
            const uint32_t id = uint32_t(std::floor(cycle)) * 17 + uint32_t(i);
            const float lean = (hash01(f.seed * 3 + id) - .5f) * 40;
            const float sx = f.x + (hash01(f.seed * 5 + id) - .5f) * 50 + lean * life;
            const float sy = strike - 10 - life * 95;
            blitRotated(sparkTex, sx, sy, 24, 6, -90 + lean * .6f, alpha(spark, 1 - life));
        }
        return;
    }
    const float t = float(f.age / .42);
    if (t >= 1)
        return;
    const float fade = 1 - t, rise = 1 - fade * fade * fade;
    // Tighter hits burn bigger.
    const float boost = f.tier == 3 ? 1.25f : f.tier == 2 ? 1.1f : 1;
    // Shockwave rolling out across the board.
    const float rw = (50 + 130 * rise) * boost;
    blit(ringTex, f.x - rw / 2, strike - rw * .175f, rw, rw * .35f, alpha(laneGlow, fade * .9f));
    glow(f.x, strike, 140 + 100 * rise, 70 + 40 * rise, alpha(laneGlow, fade * .9f));
    glow(f.x, strike, 80 * fade, 40 * fade, {255, 255, 255, u8(255 * fade)});
    const float h = (40 + 62 * rise) * boost, w = 132 - 24 * rise; // kept low: a burst, not a bonfire
    blit(flames[frame], f.x - w / 2, strike - h * .92f, w, h, {255, 255, 255, u8(255 * fade)});
    const float h2 = (30 + 78 * rise) * boost;
    blit(flames[(frame + 4) % FlameFrames], f.x - 40, strike - h2 * .95f - 5 * rise, 80, h2,
         {255, 255, 255, u8(190 * fade)});
    if (f.tier == 3) {
        const float fs = 170 * (1 - t * .5f);
        blitRotated(flareTex, f.x, strike - 6, fs, fs, float(f.seed % 30) + t * 25, {255, 250, 230, u8(255 * fade)});
    }
    // Sparks thrown up and falling back, drawn as streaks along their path.
    const float age = float(f.age);
    for (int i = 0; i < 12; ++i) {
        const float angle = -Tau / 4 + (hash01(f.seed + uint32_t(i) * 13) - .5f) * 2.4f;
        const float speed = 140 + 220 * hash01(f.seed * 7 + uint32_t(i));
        const float vx = std::cos(angle) * speed, vy = std::sin(angle) * speed + 900 * age;
        const float sx = f.x + std::cos(angle) * speed * age;
        const float sy = strike + std::sin(angle) * speed * age + 450 * age * age;
        const float len = 14 + std::hypot(vx, vy) * .045f;
        blitRotated(sparkTex, sx, sy, len, 6, std::atan2(vy, vx) * 360 / Tau, alpha(spark, fade));
    }
    // A few slow embers drifting up after the burst.
    for (int i = 0; i < 4; ++i) {
        const float ex = f.x + (hash01(f.seed * 11 + uint32_t(i)) - .5f) * 70 + std::sin(age * 9 + float(i)) * 8;
        const float ey = strike - 16 - age * 110 * (.6f + hash01(f.seed * 13 + uint32_t(i)));
        glow(ex, ey, 8, 8, alpha(spark, fade));
    }
}
} // namespace fret::look
