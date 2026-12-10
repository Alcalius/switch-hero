#include "chibi.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace fret::chibi {
namespace {
void put32(std::vector<uint8_t> &out, uint32_t v) {
    for (int i = 0; i < 4; ++i)
        out.push_back(uint8_t(v >> (8 * i)));
}
void putF(std::vector<uint8_t> &out, float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    put32(out, v);
}
struct Reader {
    const std::vector<uint8_t> &b;
    size_t at = 0;
    bool ok = true;
    uint32_t u32() {
        if (at + 4 > b.size())
            return ok = false, 0;
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i)
            v |= uint32_t(b[at + i]) << (8 * i);
        at += 4;
        return v;
    }
    float f32() {
        const uint32_t v = u32();
        float f;
        std::memcpy(&f, &v, 4);
        return f;
    }
};

struct RGB {
    float r, g, b;
};
RGB linear(unsigned hex) {
    auto c = [](unsigned v) { return std::pow(float(v & 255) / 255.f, 2.2f); };
    return {c(hex >> 16), c(hex >> 8), c(hex)};
}
RGB mix(RGB a, RGB b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}

float hash01(int x, int y) {
    uint32_t h = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u;
    h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
    return (h & 0xffff) / 65535.f;
}
// The guitar's paint job from the body coordinates baked with each pixel; some
// finishes also change the highlight (spec), and glitter sparkles per pixel (x, y).
RGB guitarPaint(int finish, RGB base, RGB second, float u, float v, int x, int y, float light, float &spec) {
    switch (finish) {
    case 6: { // wood: rings of grain
        const float g = std::sin(v * 38 + std::sin(u * 9) * 2.5f + std::sin(u * 31) * .4f) * .5f + .5f;
        return mix(base, mix(base, RGB{base.r * .45f, base.g * .4f, base.b * .35f}, 1.f), .55f * g * g);
    }
    case 7: { // glitter: flakes catching the light
        const float f = hash01(x, y);
        if (f > .9f)
            spec += 12 * (f - .9f) * light;
        return mix(base, second, .25f * hash01(x * 3, y * 7));
    }
    case 8: // gradient along the body
        return mix(base, second, std::clamp((u - .1f) / .8f, 0.f, 1.f));
    case 9: { // pearl: soft swirls
        const float w = std::sin(u * 14 + std::sin(v * 11) * 2) * std::sin(v * 13 + std::sin(u * 7) * 2);
        spec += .15f;
        return mix(base, second, .5f + .5f * w);
    }
    case 10: { // tie-dye: rings in three colours
        const float r = std::hypot(u - .45f, v - .5f) * 9 + std::atan2(v - .5f, u - .45f) * 1.2f;
        const float k = std::fmod(r, 3.f);
        return k < 1 ? base : k < 2 ? second : linear(0x2bb5a8);
    }
    case 11: { // stickers on the upper bout
        static const float cx[4] = {.3f, .52f, .74f, .14f}, cy[4] = {.72f, .8f, .64f, .46f}, cr[4] = {.08f, .07f, .065f, .06f};
        static const unsigned cc[4] = {0xffd23a, 0xff5aa0, 0x2bb5a8, 0xffffff};
        for (int i = 0; i < 4; ++i)
            if (std::hypot(u - cx[i], (v - cy[i]) * 1.2f) < cr[i])
                return linear(cc[i]);
        return base;
    }
    case 12: { // chrome: a dark mirror with bright bands
        const float band = std::pow(std::sin(v * 9 + u * 3) * .5f + .5f, 4.f);
        const RGB silver = linear(0xc8ccd4);
        spec *= 2.2f;
        return {silver.r * (.35f + .9f * band), silver.g * (.35f + .9f * band), silver.b * (.35f + .9f * band)};
    }
    case 1: // two-tone: the upper bout in the second colour
        return mix(base, second, smooth(.56f, .6f, u));
    case 2: { // sunburst: bright in the middle, burnt at the rim
        const float r = std::hypot((u - .4f) * 1.5f, (v - .5f) * 1.7f);
        return mix(mix(base, linear(0xffffff), .25f * (1 - smooth(0, .4f, r))), linear(0x241008), smooth(.38f, .8f, r));
    }
    case 3: { // two racing stripes along the body
        const float d = std::fabs(v - .5f);
        return d > .05f && d < .11f ? second : base;
    }
    case 4: // checkerboard
        return ((int(u * 9) + int(v * 9)) & 1) ? second : base;
    case 5: { // flames licking up from the lower bout
        const float edge = .42f + .1f * std::sin(v * 26) + .06f * std::sin(v * 61 + 1.3f);
        const float f = 1 - smooth(edge - .015f, edge + .015f, u);
        return mix(base, mix(second, linear(0xffd23a), smooth(.3f, .05f, u)), f);
    }
    default:
        return base;
    }
}

std::array<float, 1024> toneCurve() {
    // Same tone mapping the baker previews with: a soft shoulder, then sRGB.
    std::array<float, 1024> t{};
    for (int i = 0; i < 1024; ++i) {
        float x = i / 1023.f * 4;
        x = x / (1 + x * .25f);
        t[size_t(i)] = std::pow(std::clamp(x * 1.08f, 0.f, 1.f), 1 / 2.2f);
    }
    return t;
}
} // namespace

std::vector<uint8_t> encode(const Pack &p) {
    std::vector<uint8_t> out = {'C', 'H', 'B', 'I'};
    put32(out, Pack::Version);
    put32(out, uint32_t(p.w)), put32(out, uint32_t(p.h)), put32(out, uint32_t(p.frames));
    putF(out, p.footX), putF(out, p.footY), putF(out, p.worldPerPx);
    for (int f = 0; f < p.frames; ++f)
        putF(out, p.bodyDy[size_t(f)]), putF(out, p.headDy[size_t(f)]);
    put32(out, uint32_t(p.layers.size()));
    for (const auto &l : p.layers) {
        put32(out, uint32_t(l.name.size()));
        out.insert(out.end(), l.name.begin(), l.name.end());
        put32(out, uint32_t(l.frame)), put32(out, uint32_t(l.x)), put32(out, uint32_t(l.y));
        put32(out, uint32_t(l.w)), put32(out, uint32_t(l.h));
        out.insert(out.end(), l.px.begin(), l.px.end());
    }
    return out;
}

bool decode(const std::vector<uint8_t> &bytes, Pack &p) {
    if (bytes.size() < 8 || std::memcmp(bytes.data(), "CHBI", 4) != 0)
        return false;
    Reader r{bytes, 4};
    if (r.u32() != Pack::Version)
        return false;
    p = Pack{};
    p.w = int(r.u32()), p.h = int(r.u32()), p.frames = int(r.u32());
    if (p.w <= 0 || p.h <= 0 || p.w > 4096 || p.h > 4096 || p.frames <= 0 || p.frames > 256)
        return false;
    p.footX = r.f32(), p.footY = r.f32(), p.worldPerPx = r.f32();
    for (int f = 0; f < p.frames; ++f)
        p.bodyDy.push_back(r.f32()), p.headDy.push_back(r.f32());
    const uint32_t n = r.u32();
    for (uint32_t i = 0; i < n && r.ok; ++i) {
        Layer l;
        const uint32_t len = r.u32();
        if (!r.ok || r.at + len > bytes.size())
            return false;
        l.name.assign(bytes.begin() + long(r.at), bytes.begin() + long(r.at + len));
        r.at += len;
        l.frame = int(r.u32()), l.x = int(r.u32()), l.y = int(r.u32()), l.w = int(r.u32()), l.h = int(r.u32());
        const size_t size = size_t(std::max(0, l.w)) * size_t(std::max(0, l.h)) * 8;
        if (!r.ok || l.w < 0 || l.h < 0 || r.at + size > bytes.size())
            return false;
        l.px.assign(bytes.begin() + long(r.at), bytes.begin() + long(r.at + size));
        r.at += size;
        p.layers.push_back(std::move(l));
    }
    return r.ok;
}

void compose(const Pack &p, const avatar::Avatar &a, const Colours &c, int frame, uint32_t *out) {
    static const std::array<float, 1024> tone = toneCurve();
    frame = ((frame % p.frames) + p.frames) % p.frames;
    // Which pieces this guitarist wears; the head's pieces nod with the head.
    struct Use {
        const Layer *layer;
        int dy;
    };
    std::vector<Use> uses;
    const int bodyDy = int(std::lround(p.bodyDy[size_t(frame)]));
    const int headDy = bodyDy + int(std::lround(p.headDy[size_t(frame)]));
    auto want = [&](const std::string &name, bool head) {
        for (const auto &l : p.layers)
            if (l.name == name && (l.frame < 0 || l.frame == frame)) {
                uses.push_back({&l, head ? headDy : bodyDy});
                return;
            }
    };
    const std::string b = std::to_string(a.body);
    want("body" + b, false);
    want("shoes" + std::to_string(std::clamp(a.shoeStyle, 0, 4)), false);
    want("arms", false);
    want("guitar" + std::to_string(std::clamp(a.shape, 0, avatar::Shapes - 1)), false);
    if (a.topStyle == 1)
        want("hoodie" + b, false);
    if (a.pantsStyle == 4)
        want("skirt" + b, false);
    if (a.jacketStyle == 0 || a.jacketStyle == 1)
        want("jacket" + std::to_string(a.jacketStyle) + "b" + b, false);
    if (a.jacketStyle == 3) // studded leather: the jacket with sleeves, and its studs
        want("jacket1b" + b, false), want("studs" + b, false);
    if (a.neck)
        want("neck" + std::to_string(std::clamp(a.neck, 1, 4)), false);
    want("head", true);
    if (a.body == 1)
        want("lashes", true), want("earrings", true);
    // The face: the avatar's own, a big grin after winning a duel, a sulk after losing.
    if (frame == 13)
        want("sad", true);
    else {
        want("eyes" + std::to_string(frame == 12 ? 0 : std::clamp(a.eyes, 0, avatar::EyeStyles - 1)), true);
        want("mouth" + std::to_string(frame == 12 ? 1 : std::clamp(a.mouth, 0, avatar::MouthStyles - 1)), true);
    }
    if (a.beard)
        want("beard" + std::to_string(std::clamp(a.beard, 1, 3)), true);
    if (a.hair != 8)
        want("hair" + std::to_string(a.hair) + (a.headwear ? "h" + std::to_string(a.headwear) : ""), true);
    if (a.headwear)
        want("hat" + std::to_string(a.headwear), true);
    if (a.glasses)
        want("glasses" + std::to_string(a.glasses), true);

    std::array<RGB, Slots> albedo{};
    albedo[Skin] = linear(avatar::skinTones[std::clamp(a.skin, 0, avatar::Skins - 1)]);
    albedo[Hair] = linear(avatar::hairTones[std::clamp(a.hairColor, 0, avatar::HairColors - 1)]);
    albedo[Top] = linear(a.top), albedo[Jacket] = linear(c.jacket);
    const bool sleeved = a.jacketStyle == 1 || a.jacketStyle == 3;
    // Sleeves: the jacket's when it has them, else the top's; bare arms in a tank
    // top, the second colour on a baseball tee.
    albedo[Sleeve] = sleeved ? albedo[Jacket] : a.topStyle == 3 ? albedo[Skin] : a.topStyle == 5 ? linear(a.top2) : albedo[Top];
    albedo[Pants] = linear(a.pants), albedo[Shoes] = linear(a.shoes), albedo[HeadColor] = linear(a.headColor);
    albedo[GuitarBody] = linear(c.guitar);
    albedo[Ink] = linear(0x1b1715), albedo[Blush] = linear(0xf09a8a), albedo[White] = linear(0xf2f0ec);
    albedo[Sole] = linear(a.shoes2), albedo[Lace] = linear(a.shoes2), albedo[Metal] = linear(0xd8dce2);
    albedo[Skirt] = albedo[Pants];
    const RGB top2 = linear(a.top2), pants2 = linear(a.pants2);
    albedo[Dark] = linear(0x222226), albedo[Gold] = linear(0xf0c04a), albedo[Wood] = linear(0xd9a566);
    albedo[Fretboard] = linear(0x5a3522), albedo[Guard] = linear(0xf4ead6), albedo[Lens] = linear(0x2a2630);
    albedo[Accent] = linear(0xc8322b), albedo[Accent2] = linear(0xe86a7a), albedo[Mouth] = linear(0x5a1218);
    albedo[Glow] = linear(0xffffff);
    const RGB second = linear(a.finish2);

    // The nearest three fragments of each pixel, then blended front to back.
    constexpr int K = 3;
    const size_t n = size_t(p.w) * size_t(p.h);
    struct Frag {
        uint16_t depth;
        uint8_t cover;
        RGB colour;
    };
    // Kept between calls: the shop recomposes on every change of look.
    static std::vector<std::array<Frag, K>> frags;
    static std::vector<uint8_t> count;
    frags.resize(n);
    count.assign(n, 0);
    for (const Use &u : uses) {
        const Layer &l = *u.layer;
        for (int y = 0; y < l.h; ++y) {
            const int oy = l.y + y + u.dy;
            if (oy < 0 || oy >= p.h)
                continue;
            for (int x = 0; x < l.w; ++x) {
                const uint8_t *q = &l.px[(size_t(y) * size_t(l.w) + size_t(x)) * 8];
                if (!q[5])
                    continue;
                const int ox = l.x + x;
                if (ox < 0 || ox >= p.w)
                    continue;
                const uint16_t depth = uint16_t(q[0] | (q[1] << 8));
                const float light = q[2] / 63.75f;
                float spec = q[3] / 127.f;
                const int slot = std::min<int>(q[4], Slots - 1);
                RGB al = albedo[size_t(slot)];
                if (slot == GuitarBody)
                    al = guitarPaint(a.finish, al, second, q[6] / 255.f, q[7] / 255.f, l.x + x, l.y + y, light, spec);
                else if (slot == Skin && q[6])
                    al = mix(al, albedo[Blush], q[6] / 255.f * .55f);
                else if ((slot == Top || (slot == Sleeve && !sleeved && a.topStyle != 3 && a.topStyle != 5)) && a.topStyle >= 2) {
                    const float v = q[7] / 255.f;
                    if (a.topStyle == 2 && (int(v * 22) & 1))
                        al = top2; // the striped tee
                    else if (a.topStyle == 4) {
                        // Flannel: bands of the second colour across and down, darker where they cross.
                        const float fy = v * 13 - std::floor(v * 13), fx = (l.x + x) / 15.f - std::floor((l.x + x) / 15.f);
                        const bool across = fy < .3f, down = fx < .3f;
                        if (across || down)
                            al = mix(al, top2, across && down ? .75f : .5f);
                        if (fy < .05f || fx < .05f)
                            al = mix(al, RGB{0, 0, 0}, .25f);
                    } else if (a.topStyle == 6 && slot == Top && ((v > .655f && v < .69f) || (v > .71f && v < .745f)))
                        al = top2; // the jersey's chest bands
                    else if (a.topStyle == 6 && slot == Sleeve)
                        al = v * 16 - std::floor(v * 16) < .22f ? albedo[Top] : top2; // its sleeves, banded
                } else if (slot == Pants && a.pantsStyle > 0) {
                    const float v = q[7] / 255.f, side = q[6] / 255.f;
                    if (a.pantsStyle == 1 && v < .29f)
                        al = albedo[Skin]; // shorts: bare below the knee
                    else if (a.pantsStyle == 4)
                        al = albedo[Skin]; // under a skirt: bare legs
                    else if (a.pantsStyle == 2 && v > .22f && v < .33f) {
                        // Ripped jeans: little torn slits at the knees, threads showing.
                        const uint32_t hsh = uint32_t((l.x + x) / 4) * 73856093u ^ uint32_t((l.y + y + u.dy) / 3) * 19349663u;
                        if ((hsh >> 7) % 5 == 0)
                            al = mix(albedo[Skin], albedo[White], .2f);
                    } else if (a.pantsStyle == 3 && side > .78f)
                        al = pants2; // track pants: the side stripe
                }
                const RGB col = slot == Glow ? RGB{al.r * 1.7f, al.g * 1.7f, al.b * 1.7f}
                                             : RGB{al.r * light + spec, al.g * light + spec, al.b * light + spec};
                const size_t i = size_t(oy) * size_t(p.w) + size_t(ox);
                auto &f = frags[i];
                const Frag nf{depth, q[5], col};
                if (count[i] < K)
                    f[count[i]++] = nf;
                else {
                    int far = 0;
                    for (int k = 1; k < K; ++k)
                        if (f[size_t(k)].depth < f[size_t(far)].depth)
                            far = k;
                    if (depth > f[size_t(far)].depth)
                        f[size_t(far)] = nf;
                }
            }
        }
    }
    for (size_t i = 0; i < n; ++i) {
        const int m = count[i];
        if (!m) {
            out[i] = 0;
            continue;
        }
        auto &f = frags[i];
        std::sort(f.begin(), f.begin() + m, [](const Frag &x, const Frag &y) { return x.depth > y.depth; });
        float r = 0, g = 0, b = 0, keep = 1;
        for (int k = 0; k < m && keep > .002f; ++k) {
            const float al = f[size_t(k)].cover / 255.f;
            r += f[size_t(k)].colour.r * al * keep, g += f[size_t(k)].colour.g * al * keep,
                b += f[size_t(k)].colour.b * al * keep;
            keep *= 1 - al;
        }
        const float alpha = 1 - keep;
        if (alpha <= .002f) {
            out[i] = 0;
            continue;
        }
        auto tm = [&](float v) {
            const int idx = std::clamp(int(v / alpha / 4 * 1023), 0, 1023);
            return uint32_t(std::lround(tone[size_t(idx)] * 255));
        };
        out[i] = tm(r) | tm(g) << 8 | tm(b) << 16 | uint32_t(std::lround(alpha * 255)) << 24;
    }
}
} // namespace fret::chibi
