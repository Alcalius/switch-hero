// Bakes the chibi guitarist into assets/chibi.bin (see include/chibi.hpp).
// Every piece is ray-marched on its own against signed distance fields, lit in
// white so the game can paint it any colour, and kept with its depth so the
// pieces stack correctly whatever the player combines.
//
//   g++ -O3 -pthread -Iinclude tools/chibi_bake.cpp src/chibi.cpp -o chibi_bake
//   ./chibi_bake assets/chibi.bin
//   ./chibi_bake --preview assets/chibi.bin out.rgba frame "body=0 hair=0 ..."
#include "chibi.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

using namespace fret;
using chibi::Slot;

namespace {
struct V {
    float x, y, z;
};
V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V operator*(V a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float len(V a) { return std::sqrt(dot(a, a)); }
V norm(V a) { return a * (1 / std::max(1e-9f, len(a))); }
V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float clampf(float v, float a, float b) { return std::max(a, std::min(b, v)); }
float mixf(float a, float b, float t) { return a + (b - a) * t; }
float smin(float a, float b, float k) {
    const float h = clampf(.5f + .5f * (b - a) / k, 0, 1);
    return mixf(b, a, h) - k * h * (1 - h);
}
constexpr float TAU = 6.2831853f;

float sphere(V p, V c, float r) { return len(p - c) - r; }
float ellipsoid(V p, V c, V r) {
    const V q = p - c;
    const V a{q.x / r.x, q.y / r.y, q.z / r.z}, b{q.x / (r.x * r.x), q.y / (r.y * r.y), q.z / (r.z * r.z)};
    const float k0 = len(a), k1 = len(b);
    return k0 * (k0 - 1) / std::max(k1, 1e-6f);
}
float capsule(V p, V a, V b, float r) {
    const V pa = p - a, ba = b - a;
    const float h = clampf(dot(pa, ba) / dot(ba, ba), 0, 1);
    return len(pa - ba * h) - r;
}
float capsule2(V p, V a, V b, float ra, float rb) {
    const V pa = p - a, ba = b - a;
    const float h = clampf(dot(pa, ba) / dot(ba, ba), 0, 1);
    return len(pa - ba * h) - mixf(ra, rb, h);
}
float rbox(V p, V c, V b, float r) {
    const V q{std::fabs(p.x - c.x) - b.x + r, std::fabs(p.y - c.y) - b.y + r, std::fabs(p.z - c.z) - b.z + r};
    const V m{std::max(q.x, 0.f), std::max(q.y, 0.f), std::max(q.z, 0.f)};
    return len(m) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.f) - r;
}
float torus(V p, V c, float R, float r) {
    const V q = p - c;
    const float a = std::sqrt(q.x * q.x + q.z * q.z) - R;
    return std::sqrt(a * a + q.y * q.y) - r;
}
float arcXY(V q, float ang, float ra, float rb) {
    q.x = std::fabs(q.x);
    const float sx = std::sin(ang), sy = std::cos(ang);
    const float k = (sy * q.x > sx * q.y) ? q.x * sx + q.y * sy : std::sqrt(q.x * q.x + q.y * q.y);
    return std::sqrt(std::max(0.f, q.x * q.x + q.y * q.y + q.z * q.z + ra * ra - 2 * ra * k)) - rb;
}
// A flat 2D shape (distance d2 in its plane) given thickness along z, edges rounded.
float extrude(float d2, float z, float half, float round) {
    const float wx = d2 + round, wz = std::fabs(z) - half + round;
    return std::min(std::max(wx, wz), 0.f) + std::sqrt(std::max(wx, 0.f) * std::max(wx, 0.f) + std::max(wz, 0.f) * std::max(wz, 0.f)) -
           round;
}

// A surface hit: distance, slot, and two extra bytes (guitar coordinates or blush).
struct Hit {
    float d = 1e9f;
    int slot = 0;
    float u = 0, v = 0;
};
void take(Hit &h, float d, int slot, float u = 0, float v = 0) {
    if (d < h.d)
        h = {d, slot, u, v};
}

// --- the figure ---------------------------------------------------------
const V headC{0, 2.28f, 0}, headR{.8f, .75f, .72f};
float animT = 0;

// The guitar's own frame.
const V gC{-.08f, 1.0f, .5f};
constexpr float GScale = 1.1f;
V gX, gY, gZ;
V toG(V p) {
    const V q = (p - gC) * (1 / GScale);
    return {dot(q, gX), dot(q, gY), dot(q, gZ)};
}
V fromG(float x, float y, float z) { return gC + (gX * x + gY * y + gZ * z) * GScale; }

float circle(float x, float y, float cx, float cy, float r) { return std::hypot(x - cx, y - cy) - r; }
float tri(float px, float py, float ax, float ay, float bx, float by, float cx, float cy) {
    // Signed distance to a triangle (2D).
    auto seg = [&](float x0, float y0, float x1, float y1, float &s) {
        const float ex = x1 - x0, ey = y1 - y0, wx = px - x0, wy = py - y0;
        const float t = clampf((wx * ex + wy * ey) / (ex * ex + ey * ey), 0, 1);
        const float dx = wx - ex * t, dy = wy - ey * t;
        const float c = ex * wy - ey * wx;
        s = c;
        return dx * dx + dy * dy;
    };
    float s0, s1, s2;
    const float d = std::min({seg(ax, ay, bx, by, s0), seg(bx, by, cx, cy, s1), seg(cx, cy, ax, ay, s2)});
    const bool inside = (s0 >= 0 && s1 >= 0 && s2 >= 0) || (s0 <= 0 && s1 <= 0 && s2 <= 0);
    return std::sqrt(d) * (inside ? -1 : 1);
}
float star2(float x, float y, float r, float inner, int points) {
    // A rounded star: distance to a polygon of alternating radii.
    float best = 1e9f;
    bool in = false;
    const int n = points * 2;
    for (int i = 0; i < n; ++i) {
        const float a0 = TAU * i / n + TAU / 4, a1 = TAU * (i + 1) / n + TAU / 4;
        const float r0 = i % 2 ? inner : r, r1 = (i + 1) % 2 ? inner : r;
        const float x0 = std::cos(a0) * r0, y0 = std::sin(a0) * r0, x1 = std::cos(a1) * r1, y1 = std::sin(a1) * r1;
        const float ex = x1 - x0, ey = y1 - y0, wx = x - x0, wy = y - y0;
        const float t = clampf((wx * ex + wy * ey) / (ex * ex + ey * ey), 0, 1);
        best = std::min(best, std::hypot(wx - ex * t, wy - ey * t));
        if (((y0 > y) != (y1 > y)) && x < (x1 - x0) * (y - y0) / (y1 - y0) + x0)
            in = !in;
    }
    return in ? -best : best;
}
// Body outlines in the guitar's plane: x along the neck, y across it.
float bodyShape(int shape, float x, float y) {
    switch (shape) {
    case 1: { // single-cut
        float d = smin(circle(x, y, -.1f, 0, .47f), circle(x, y, .24f, .04f, .35f), .14f);
        d = smin(d, circle(x, y, .47f, .2f, .13f), .1f);
        return std::max(d, -circle(x, y, .52f, -.3f, .2f));
    }
    case 2: { // double-cut, symmetric horns
        float d = smin(circle(x, y, -.1f, 0, .46f), std::hypot(x - .25f, y * 1.1f) - .34f, .12f);
        d = smin(d, circle(x, y, .5f, .22f, .12f), .1f);
        d = smin(d, circle(x, y, .5f, -.22f, .12f), .1f);
        return std::max(d, -(std::hypot(x - .63f, y * 1.4f) - .14f));
    }
    case 3: { // arrow: a V with its point toward the neck
        float d = tri(x, y, .42f, 0, -.72f, .46f, -.72f, -.46f) - .06f;
        return std::max(d, -(std::hypot((x + .78f) * .9f, y) - .3f));
    }
    case 4: // star
        return star2(x + .08f, y, .62f, .3f, 5) - .05f;
    default: { // offset
        const float lower = std::sqrt((x + .1f) * (x + .1f) + y * y * 1.1f) - .46f;
        const float upper = std::sqrt((x - .26f) * (x - .26f) + y * y * 1.25f) - .34f;
        float d = smin(lower, upper, .12f);
        d = smin(d, circle(x, y, .5f, .22f, .13f), .1f);
        d = smin(d, circle(x, y, .42f, -.25f, .11f), .1f);
        return std::max(d, -(std::sqrt((x - .62f) * (x - .62f) + y * y * 1.6f) - .13f));
    }
    }
}
void guitar(V p, Hit &world, int shape) {
    Hit h;
    const V q = toG(p);
    const float thick = .085f;
    const float body = extrude(bodyShape(shape, q.x, q.y), q.z, thick, .04f);
    take(h, body, Slot::GuitarBody, clampf((q.x + .75f) / 1.45f, 0, 1), clampf((q.y + .6f) / 1.2f, 0, 1));
    if (shape <= 2) {
        float g2 = std::max(bodyShape(shape, q.x * 1.12f + .02f, q.y * 1.12f), -(q.x + .38f));
        g2 = std::max(g2, q.y - .05f);
        take(h, std::max(g2, std::fabs(q.z - thick) - .012f), Slot::Guard);
    }
    take(h, rbox(q, {1.0f, 0, 0}, {.62f, .065f, .04f}, .03f), Slot::Wood);
    take(h, rbox(q, {1.0f, 0, .045f}, {.6f, .06f, .015f}, .008f), Slot::Fretboard);
    take(h, rbox(q, {1.72f, .02f, 0}, {.13f, .1f, .03f}, .05f), Slot::Wood);
    for (int i = 0; i < 3; ++i) {
        take(h, sphere(q, {1.64f + .09f * i, .13f, 0}, .035f), Slot::Metal);
        take(h, sphere(q, {1.64f + .09f * i, -.09f, 0}, .035f), Slot::Metal);
    }
    take(h, rbox(q, {.1f, 0, thick + .01f}, {.05f, .1f, .02f}, .015f), Slot::Dark);
    take(h, rbox(q, {-.12f, 0, thick + .01f}, {.05f, .1f, .02f}, .015f), Slot::Dark);
    take(h, rbox(q, {-.32f, 0, thick + .015f}, {.04f, .11f, .025f}, .015f), Slot::Metal);
    for (int s = -1; s <= 1; ++s) {
        const float sy = s * .035f;
        take(h, capsule(q, {-.32f, sy, thick + .045f}, {1.6f, sy * .8f, .065f}, .009f), Slot::Metal);
    }
    take(h, sphere(q, {-.3f, -.25f, thick}, .045f), Slot::Guard);
    take(h, sphere(q, {-.18f, -.3f, thick}, .045f), Slot::Guard);
    take(world, h.d * GScale, h.slot, h.u, h.v);
}

float torso(V p, int body) {
    const float w = body ? .9f : 1;
    float t = capsule2(p, {0, .82f, 0}, {0, 1.42f, 0}, .5f * w, .44f * w);
    t = smin(t, sphere(p, {-.4f * w, 1.44f, 0}, .2f), .15f);
    return smin(t, sphere(p, {.4f * w, 1.44f, 0}, .2f), .15f);
}
// Shoes: 0 sneakers, 1 high-tops, 2 boots, 3 cowboy boots, 4 platforms.
void shoesPiece(V p, Hit &h, int style) {
    for (int s = -1; s <= 1; s += 2) {
        const float fx = s * .25f * 1.06f;
        const float lift = style == 4 ? .13f : 0; // platforms stand on a tall sole
        const V q = p - V{0, lift, 0};
        const float sx = std::fabs(p.x - fx);
        if (style == 2 || style == 3) {
            // Boots: a shaft up the shin, a rounded (or pointed) foot, a dark sole and heel.
            const bool cowboy = style == 3;
            float foot = cowboy ? smin(ellipsoid(p, {fx, .13f, .1f}, {.13f, .1f, .28f}), sphere(p, {fx, .2f, -.08f}, .14f), .12f)
                                : smin(ellipsoid(p, {fx, .13f, .13f}, {.14f, .11f, .22f}), sphere(p, {fx, .2f, -.08f}, .14f), .12f);
            foot = std::max(foot, .05f - p.y);
            const float shaft = capsule2(p, {fx, .16f, -.05f}, {fx, cowboy ? .56f : .5f, -.04f}, .145f, cowboy ? .175f : .158f);
            take(h, std::min(smin(foot, std::max(shaft, .05f - p.y), .06f), 1e9f), Slot::Shoes);
            const float zc = clampf(p.z, -.12f, cowboy ? .3f : .25f);
            const float out2 = std::sqrt(sx * sx + (p.z - zc) * (p.z - zc)) - (cowboy ? .11f : .135f);
            const float sy = std::fabs(p.y - .03f) - .03f;
            take(h, std::min(std::max(out2, sy), 0.f) + len(V{std::max(out2, 0.f), std::max(sy, 0.f), 0}) - .012f, Slot::Dark);
            if (cowboy) {
                take(h, rbox(p, {fx, .05f, -.13f}, {.09f, .05f, .07f}, .02f), Slot::Dark); // the heel
                // Stitching swirls on the shaft.
                const float shell = std::fabs(capsule2(p, {fx, .16f, -.05f}, {fx, .56f, -.04f}, .145f, .175f) + .004f) - .006f;
                take(h, std::max(shell, std::fabs(std::sin((p.y - .2f) * 30 + p.x * 8) * .03f) - .008f) + (p.y < .25f ? 1.f : 0.f),
                     Slot::Gold);
            } else
                take(h, std::max(std::fabs(capsule2(p, {fx, .16f, -.05f}, {fx, .5f, -.04f}, .145f, .158f)) - .006f,
                                 std::fabs(p.y - .48f) - .025f),
                     Slot::Dark); // a band at the top
            continue;
        }
        // Sneakers, high-tops and platforms share the sneaker.
        float upper = smin(sphere(q, {fx, .21f, -.09f}, .135f), ellipsoid(q, {fx, .12f, .14f}, {.135f, .11f, .21f}), .12f);
        if (style == 1)
            upper = smin(upper, capsule2(q, {fx, .2f, -.07f}, {fx, .44f, -.05f}, .14f, .15f), .06f);
        upper = std::max(upper, .06f - q.y);
        const float zc = clampf(p.z, -.11f, .2f);
        const float out2 = std::sqrt(sx * sx + (p.z - zc) * (p.z - zc)) - .127f;
        const float soleH = style == 4 ? .1f : .03f;
        const float sy = std::fabs(p.y - (.01f + soleH)) - soleH;
        const float sole = std::min(std::max(out2, sy), 0.f) + len(V{std::max(out2, 0.f), std::max(sy, 0.f), 0}) - .015f;
        const float side = (p.x - fx) * s;
        float stripe = std::max(std::max(upper - .008f, .075f - side), std::fabs(q.y - .135f + (p.z - .02f) * .3f) - .022f);
        stripe = std::max(stripe, std::max(p.z - .22f, -.17f - p.z));
        take(h, upper, Slot::Shoes);
        take(h, stripe, Slot::White);
        take(h, std::max(std::max(upper - .006f, .24f - p.z), q.y - .12f), Slot::Sole);
        take(h, sole, Slot::Sole);
        take(h, std::max(std::max(upper - .007f, p.z + .1f), q.y - .2f - (p.z + .1f) * -.6f), Slot::White);
        if (style == 1) // a white patch on the ankle
            take(h, std::max(sphere(q, {fx + s * .1f, .33f, -.06f}, .07f), -(side - .1f)), Slot::White);
        // Laces sit on the shoe's top: its height at each lace, found once.
        static const std::array<float, 3> laceY = [] {
            std::array<float, 3> ys{};
            const float fx0 = .25f * 1.06f;
            for (int k = 0; k < 3; ++k) {
                const float z = .06f * k;
                float y = .45f;
                while (y > .05f && std::max(smin(sphere({fx0, y, z}, {fx0, .21f, -.09f}, .135f),
                                                 ellipsoid({fx0, y, z}, {fx0, .12f, .14f}, {.135f, .11f, .21f}), .12f),
                                            .06f - y) > 0)
                    y -= .004f;
                ys[size_t(k)] = y + .004f;
            }
            return ys;
        }();
        for (int k = 0; k < 3; ++k) {
            const float z = .06f * k;
            take(h, capsule(p, {fx - .055f, laceY[size_t(k)] + lift, z}, {fx + .055f, laceY[size_t(k)] + lift, z}, .019f), Slot::Lace);
        }
    }
}
void bodyPiece(V p, Hit &h, int body, bool withShoes = true) {
    const float v = clampf(p.y / 1.8f, 0, 1); // height, for striped tees
    take(h, torso(p, body), Slot::Top, 0, v);
    take(h, torus(p, {0, 1.6f, -.1f}, .34f, .12f), Slot::Top, 0, v);
    take(h, torus(p, {0, .78f, 0}, body ? .43f : .47f, .07f), Slot::Top, 0, v);
    for (int s = -1; s <= 1; s += 2) {
        const float x = s * .25f;
        // Pants carry their height (v) and how far round to the outside of the leg (u),
        // for shorts, rips and a track stripe.
        const float side = clampf(.5f + s * (p.x - x) * 3.f, 0, 1), hv = clampf(p.y / 1.8f, 0, 1);
        take(h, capsule2(p, {x, .72f, 0}, {x * 1.05f, .34f, -.02f}, .17f, .155f), Slot::Pants, side, hv);
        take(h, torus(p, {x * 1.05f, .33f, -.02f}, .14f, .05f), Slot::Pants, side, hv);
    }
    if (withShoes)
        shoesPiece(p, h, 0);
}
// A skirt over the hips, flaring out to above the knees.
void skirtPiece(V p, Hit &h, int body) {
    const float top = .98f, bottom = .5f, r0 = body ? .46f : .5f;
    const float y = clampf((top - p.y) / (top - bottom), 0, 1);
    const float r = r0 + .2f * y + .015f * std::sin(std::atan2(p.x, p.z) * 9) * y; // soft folds
    const float d = std::max(std::hypot(p.x, p.z + .01f) - r, std::fabs(p.y - (top + bottom) / 2) - (top - bottom) / 2);
    take(h, d - .02f, Slot::Skirt, 0, clampf(p.y / 1.8f, 0, 1));
}
// A hoodie: the hood behind the neck, a front pocket, drawstrings.
void hoodiePiece(V p, Hit &h, int body) {
    const float v = clampf(p.y / 1.8f, 0, 1);
    take(h, smin(torus(p, {0, 1.62f, -.16f}, .38f, .17f), ellipsoid(p, {0, 1.78f, -.42f}, {.42f, .32f, .2f}), .1f), Slot::Top, 0, v);
    const float shell = torso(p, body) - .025f;
    take(h, std::max(std::max(shell, std::fabs(p.x) - .3f + (1.1f - p.y) * .15f), std::max(std::fabs(p.y - .98f) - .13f, .2f - p.z)),
         Slot::Top, 0, v);
    for (int s = -1; s <= 1; s += 2)
        take(h, capsule(p, {s * .1f, 1.56f, .4f}, {s * .12f, 1.28f, .49f}, .02f), Slot::Lace);
}
// Studs on the leather jacket's shoulders and lapels.
void studsPiece(V p, Hit &h, int body) {
    const float w = body ? .9f : 1;
    for (int s = -1; s <= 1; s += 2) {
        for (int k = 0; k < 4; ++k)
            take(h, sphere(p, {s * (.3f + .07f * k) * w, 1.6f - .03f * k, .12f + .02f * k}, .03f), Slot::Metal);
        for (int k = 0; k < 4; ++k)
            take(h, sphere(p, {s * (.17f + .015f * k), 1.45f - .14f * k, .47f + .01f * k}, .028f), Slot::Metal);
    }
}
// Round the neck: 1 headphones, 2 a chain, 3 a scarf, 4 a gold star pendant.
void neckPiece(V p, Hit &h, int style) {
    switch (style) {
    case 1:
        take(h, torus(p, {0, 1.6f, -.04f}, .4f, .04f), Slot::Dark);
        for (int s = -1; s <= 1; s += 2) {
            take(h, ellipsoid(p, {s * .36f, 1.55f, .24f}, {.11f, .13f, .08f}), Slot::Dark);
            take(h, torus(V{p.x - s * .36f, p.z - .3f, p.y - 1.55f}, {0, 0, 0}, .08f, .02f), Slot::Metal);
        }
        break;
    case 2:
    case 4: {
        float chain = 1e9f;
        for (int i = 0; i <= 18; ++i) {
            const float t = i / 9.f - 1, sag = 1 - t * t;
            chain = std::min(chain, sphere(p, {t * .3f, 1.56f - .3f * sag, .3f + .2f * sag}, .022f));
        }
        take(h, chain, style == 4 ? Slot::Gold : Slot::Metal);
        if (style == 4)
            take(h, extrude(star2(p.x, p.y - 1.2f, .12f, .055f, 5), p.z - .53f, .02f, .01f), Slot::Gold);
        break;
    }
    case 3:
        take(h, torus(p, {0, 1.58f, 0}, .36f, .13f), Slot::Accent);
        take(h, capsule2(p, {.3f, 1.5f, .36f}, {.36f, 1.2f, .4f}, .1f, .08f), Slot::Accent);
        break;
    }
}
float headSolid(V p) { return ellipsoid(p, headC, headR); }
void headPiece(V p, Hit &h) {
    const float blushA = clampf(1 - len(p - V{-.44f, 2.05f, .56f}) / .16f, 0, 1),
                blushB = clampf(1 - len(p - V{.44f, 2.05f, .56f}) / .16f, 0, 1);
    take(h, headSolid(p), Slot::Skin, std::max(blushA, blushB));
    take(h, sphere(p, {-.79f, 2.22f, -.02f}, .14f), Slot::Skin);
    take(h, sphere(p, {.79f, 2.22f, -.02f}, .14f), Slot::Skin);
}
void lashes(V p, Hit &h) {
    // One flick at the outer corner of each eye.
    for (int s = -1; s <= 1; s += 2)
        take(h, capsule(p, {s * .355f, 2.255f, .645f}, {s * .44f, 2.3f, .6f}, .02f), Slot::Ink);
}
void earrings(V p, Hit &h) {
    take(h, sphere(p, {-.82f, 2.06f, .02f}, .045f), Slot::Gold);
    take(h, sphere(p, {.82f, 2.06f, .02f}, .045f), Slot::Gold);
}

// Hair: a cap of hair over the head, a hairline, and the style's own volume.
float faceCut(V p) { return std::max(std::max(.3f - p.z, std::fabs(p.x) - .62f), p.y - 2.5f); }
float closeShell(V p, float grow) {
    const float shell = ellipsoid(p, headC + V{0, .03f, -.02f}, headR + V{grow, grow, grow});
    const float line = 2.5f - p.y - .7f * clampf(-p.z + .1f, 0, 1);
    return std::max(shell, line);
}
float hairStyle(int style, V p) {
    switch (style) {
    case 1: { // long, close on top and falling behind the shoulders
        float d = closeShell(p, .05f);
        d = smin(d, ellipsoid(p, {0, 1.98f, -.4f}, {.8f, .62f, .36f}), .16f);
        for (int s = -1; s <= 1; s += 2)
            d = smin(d, capsule2(p, {s * .74f, 2.3f, -.05f}, {s * .7f, 1.58f, -.12f}, .13f, .11f), .14f);
        d += .012f * std::sin(std::atan2(p.x, p.z) * 16) * clampf((2.3f - p.y) * 2, 0, 1); // strands
        d = std::max(d, -faceCut(p));
        return std::max(d, 1.5f - p.y);
    }
    case 3: { // bob with straight bangs
        float d = ellipsoid(p, {0, 2.36f, -.04f}, {.92f, .82f, .86f});
        d = std::max(d, 1.86f - p.y);
        d = std::max(d, -faceCut(p));
        return std::max(d, std::min(2.48f - p.y, .1f - p.z)); // straight bangs above the brow
    }
    case 4: { // mohawk: a crest of tufts, the sides close
        float d = closeShell(p, .02f);
        d = std::max(d, 2.48f - p.y);
        for (int k = 0; k < 6; ++k) {
            const float z = .5f - k * .25f;
            const float y = 2.28f + std::sqrt(std::max(0.f, 1 - (z * z) / (.72f * .72f))) * .75f + .12f;
            d = smin(d, ellipsoid(p, {0, y + .06f, z}, {.11f, .24f, .16f}), .1f);
        }
        return d;
    }
    case 5: { // ponytail
        float d = closeShell(p, .05f);
        d = smin(d, capsule2(p, {0, 2.55f, -.82f}, {0, 1.9f, -1.0f}, .19f, .08f), .1f);
        return d;
    }
    case 6: { // bun on top
        float d = closeShell(p, .05f);
        return smin(d, sphere(p, {0, 3.08f, -.22f}, .3f), .12f);
    }
    case 7: // buzz cut
        return closeShell(p, .025f);
    default: { // spiky crop: the fluffy one from the prototype
        const float shell = ellipsoid(p, {0, 2.36f, -.05f}, {.86f, .8f, .8f});
        const float fringe = 2.5f - p.y - .7f * clampf(-p.z - .05f, 0, 1) + .12f * std::sin(p.x * 9) * clampf(p.z + .2f, 0, 1);
        float hair = std::max(shell, fringe);
        const V lumps[] = {{-.4f, 2.95f, .2f}, {.15f, 3.05f, .25f}, {.5f, 2.85f, .05f}, {-.1f, 3.0f, -.3f},
                           {-.6f, 2.7f, -.25f}, {.6f, 2.6f, -.35f}, {.25f, 2.9f, .45f}, {-.3f, 2.75f, .5f}};
        for (V l : lumps)
            hair = smin(hair, sphere(p, l, .28f), .14f);
        return hair;
    }
    }
}
// Headwear, and the room it takes so hair does not poke through.
float hatShape(int hw, V p, int *slot) {
    *slot = Slot::HeadColor;
    switch (hw) {
    case 1: { // beanie with a rolled cuff
        const float b = std::max(ellipsoid(p, {0, 2.5f, -.02f}, {.87f, .8f, .83f}), 2.38f - p.y);
        return std::min(b, torus(p, {0, 2.42f, -.02f}, .83f, .1f));
    }
    case 2: { // cap with the peak forward
        float d = std::max(ellipsoid(p, {0, 2.45f, -.03f}, {.86f, .76f, .82f}), 2.43f - p.y);
        const float peak = std::max(ellipsoid(p, {0, 2.48f, .55f}, {.58f, .05f, .55f}), .25f - p.z);
        d = std::min(d, peak);
        return std::min(d, sphere(p, {0, 3.21f, -.03f}, .06f));
    }
    case 3: { // cowboy hat: a dented crown on a brim curled up at the sides, sized to sit over the head
        float crown = std::max(ellipsoid(p, {0, 2.74f, -.03f}, {.92f, .66f, .87f}), 2.5f - p.y);
        crown = std::max(crown, -ellipsoid(p, {0, 3.42f, -.03f}, {.14f, .14f, .5f}));
        const float lift = .3f * (p.x * p.x) / (1.5f * 1.5f);
        const float brim = ellipsoid(p, {0, 2.54f + lift, -.03f}, {1.55f, .055f, 1.32f});
        return smin(crown, brim, .05f);
    }
    case 4: { // bandana knotted at the back
        float band = std::max(ellipsoid(p, headC, headR + V{.04f, .04f, .04f}), std::fabs(p.y - 2.62f + .12f * p.z) - .13f);
        band = std::min(band, sphere(p, {0, 2.68f, -.76f}, .1f));
        band = std::min(band, capsule2(p, {0, 2.66f, -.8f}, {-.12f, 2.35f, -.9f}, .07f, .04f));
        return std::min(band, capsule2(p, {0, 2.66f, -.8f}, {.14f, 2.38f, -.88f}, .07f, .04f));
    }
    }
    return 1e9f;
}
float hatRoom(int hw, V p) {
    int s;
    switch (hw) {
    // Everything above the hat's band goes, buns and crests included: a column
    // as wide as the hat, from the band up.
    case 1:
        return std::max(std::hypot(p.x, p.z + .02f) - 1.0f, 2.36f - p.y);
    case 2:
        return std::max(std::hypot(p.x, p.z + .03f) - 1.0f, 2.41f - p.y);
    case 3:
        return std::max(std::hypot(p.x, p.z + .03f) - 1.6f, 2.48f - .32f * clampf(p.z / .6f, 0, 1) - p.y); // lower at the front: no fringe under the brim
    case 4:
        return hatShape(4, p, &s) - .03f;
    }
    return 1e9f;
}
void glassesPiece(int g, V p, Hit &h) {
    for (int s = -1; s <= 1; s += 2) {
        const V c{s * .27f, 2.22f, .71f};
        const V q = p - c;
        float lens2;
        if (g == 1) // dark shades: wide rounded rectangles
            lens2 = std::max(std::fabs(q.x) - .19f, std::fabs(q.y + .01f) - .12f) + .0f;
        else if (g == 3) // star shades
            lens2 = star2(q.x, q.y, .22f, .11f, 5);
        else
            lens2 = std::hypot(q.x, q.y) - .17f;
        if (g == 4)
            continue;
        const float lens = extrude(lens2, q.z, .022f, .015f);
        take(h, lens, Slot::Lens);
        const float rim = std::sqrt(lens2 * lens2 + q.z * q.z) - .024f;
        take(h, rim, g == 3 ? Slot::Gold : g == 1 ? Slot::Dark : Slot::Metal);
        // Arms of the glasses back to the ears.
        take(h, capsule(p, {s * .46f, 2.25f, .62f}, {s * .78f, 2.27f, .1f}, .02f), g == 1 ? Slot::Dark : Slot::Metal);
    }
    if (g == 4) { // a wraparound visor
        const float shell = ellipsoid(p, headC, headR + V{.07f, .07f, .07f});
        const float band = std::max(std::max(std::fabs(shell + .035f) - .035f, std::fabs(p.y - 2.23f) - .12f), .2f - p.z);
        take(h, band, Slot::Lens);
        return;
    }
    take(h, capsule(p, {-.1f, 2.25f, .73f}, {.1f, 2.25f, .73f}, .02f), g == 1 ? Slot::Dark : Slot::Metal);
}
void jacketPiece(int style, int body, V p, Hit &h) {
    // An open jacket: the torso's shell, opened down the front.
    const float shell = torso(p, body) - .045f;
    float j = std::max(shell, -(torso(p, body) + .0f));
    j = std::max(j, .78f - p.y);
    const float open = std::fabs(p.x) - (.1f + .1f * clampf((1.45f - p.y) / .6f, 0, 1));
    j = std::max(j, -std::max(-open, .1f - p.z));
    take(h, j, Slot::Jacket);
    if (style == 1) // a rolled collar
        take(h, torus(p, {0, 1.58f, -.06f}, .36f, .085f), Slot::Jacket);
}
void armsPiece(V p, Hit &h, float t) {
    const float strum = .11f * std::sin(TAU * t * 2);
    take(h, capsule2(p, {-.48f, 1.42f, .02f}, {-.6f, 1.22f, .55f}, .15f, .13f), Slot::Sleeve, 0, clampf(p.y / 1.8f, 0, 1));
    take(h, capsule2(p, {-.6f, 1.22f, .55f}, {-.2f, 1.06f + strum * .7f, .8f}, .13f, .115f), Slot::Sleeve, 0, clampf(p.y / 1.8f, 0, 1));
    take(h, sphere(p, {-.07f, 1.0f + strum, .83f}, .115f), Slot::Skin);
    const float slide = .05f * std::sin(TAU * t);
    const V palm = fromG(.98f + slide, -.04f, .17f);
    take(h, capsule2(p, {.48f, 1.42f, .02f}, {.8f, 1.16f, .22f}, .15f, .13f), Slot::Sleeve, 0, clampf(p.y / 1.8f, 0, 1));
    take(h, capsule2(p, {.8f, 1.16f, .22f}, palm - V{.02f, .06f, .05f}, .13f, .115f), Slot::Sleeve, 0, clampf(p.y / 1.8f, 0, 1));
    take(h, sphere(p, palm, .115f), Slot::Skin);
}

#include "chibi_cast.inc"

float marchNear = 6, marchFar = 14; // the figure sits 8-10 units from its camera
int marchSteps = 200;
#include "chibi_venue.inc"

// What a layer draws, and what shades it (the default figure).
using Piece = std::function<void(V, Hit &)>;
Piece occluders;

struct Camera {
    V eye, fw, rt, up;
    float fov;
    int w, h;
    float focal = 0, cx = 0, cy = 0; // set: the stage's own pinhole camera (stage.cpp)
    V ray(float px, float py) const {
        if (focal > 0)
            return norm(fw + rt * ((px - cx) / focal) + up * ((cy - py) / focal));
        const float u = (2 * px - w) / h, v = -(2 * py - h) / h;
        return norm(fw + rt * (u * fov * 2.2f) + up * (v * fov * 2.2f));
    }
    // World point to pixel.
    void project(V p, float &x, float &y) const {
        const V d = p - eye;
        const float z = dot(d, fw);
        const float u = dot(d, rt) / z / (fov * 2.2f), v = dot(d, up) / z / (fov * 2.2f);
        x = (u * h + w) / 2, y = (h - v * h) / 2;
    }
};

float mapOf(const Piece &piece, V p) {
    Hit h;
    piece(p, h);
    return h.d;
}

chibi::Layer bake(const std::string &name, int frame, const Piece &piece, const Camera &cam, int ss) {
    const int W = cam.w, H = cam.h;
    std::vector<uint8_t> full(size_t(W) * size_t(H) * 8, 0);
    const V key = norm({-.55f, .8f, .65f}), fill = norm({.8f, .3f, .4f}), rim = norm({.3f, .5f, -.9f});
    auto both = [&](V p) { return std::min(mapOf(piece, p), mapOf(occluders, p)); };
    std::atomic<int> nextRow{0};
    auto work = [&]() {
        for (int y; (y = nextRow++) < H;)
            for (int x = 0; x < W; ++x) {
                int hits = 0;
                float light = 0, spec = 0, u = 0, v = 0, nearT = 1e9f;
                int slot = 0;
                for (int sy = 0; sy < ss; ++sy)
                    for (int sx = 0; sx < ss; ++sx) {
                        const V rd = cam.ray(x + (sx + .5f) / ss, y + (sy + .5f) / ss);
                        float t = marchNear;
                        bool hit = false;
                        V p;
                        for (int i = 0; i < marchSteps && t < marchFar; ++i) {
                            p = cam.eye + rd * t;
                            const float d = mapOf(piece, p);
                            if (d < (marchFar > 20 ? .0005f * t : .0008f)) {
                                hit = true;
                                break;
                            }
                            t += d * .9f;
                        }
                        if (!hit)
                            continue;
                        Hit hh;
                        piece(p, hh);
                        const float e = .0015f;
                        const V a{1, -1, -1}, b{-1, -1, 1}, c{-1, 1, -1}, dd{1, 1, 1};
                        const V n = norm(a * mapOf(piece, p + a * e) + b * mapOf(piece, p + b * e) + c * mapOf(piece, p + c * e) +
                                         dd * mapOf(piece, p + dd * e));
                        float occ = 0, wgt = 1;
                        for (int i = 1; i <= 5; ++i) {
                            const float hh2 = .04f * i;
                            occ += (hh2 - both(p + n * hh2)) * wgt;
                            wgt *= .7f;
                        }
                        const float ao = clampf(1 - 1.8f * occ, 0, 1);
                        float sh = 1, st = .03f;
                        for (int i = 0; i < 40 && st < 5; ++i) {
                            const float hd = both(p + n * .004f + key * st);
                            if (hd < .0008f) {
                                sh = 0;
                                break;
                            }
                            sh = std::min(sh, 8 * hd / st);
                            st += clampf(hd, .02f, .3f);
                        }
                        sh = clampf(sh, 0, 1);
                        static const float matSpec[chibi::Slots] = {.15f, .35f, .12f, .2f, .12f, .1f, .3f, .25f, .7f, .5f, .2f,
                                                                    .25f, .2f, .2f, 1.2f, .4f, 1.0f, .3f, .2f, .3f, 1.3f, .3f, .3f, 0.f, .25f};
                        const float nl = std::max(0.f, dot(n, key));
                        const float sky = .5f + .5f * n.y;
                        const V view = rd * -1;
                        const V hv = norm(key + view);
                        const float sp = std::pow(std::max(0.f, dot(n, hv)), 40) * matSpec[hh.slot] * sh;
                        const float fres = std::pow(1 - std::max(0.f, dot(n, view)), 3);
                        const float rimL = std::pow(std::max(0.f, dot(n, rim)), 2) * .35f + fres * .25f;
                        const float fillL = std::max(0.f, dot(n, fill)) * .25f;
                        const float wrap = std::max(0.f, (dot(n, key) + .35f) / 1.35f);
                        const float diffuse = mixf(nl, wrap, hh.slot == Slot::Skin ? .6f : .35f) * (.25f + .75f * sh);
                        float L = (.28f + .32f * sky) * ao + diffuse * 1.05f + fillL * ao;
                        if (hh.slot == Slot::Skin)
                            L += .08f * (1 - sh) * ao; // warm bounce in the skin's shadow
                        ++hits;
                        light += L, spec += sp + rimL * ao * .5f, u += hh.u, v += hh.v;
                        if (t < nearT)
                            nearT = t, slot = hh.slot;
                    }
                if (!hits)
                    continue;
                uint8_t *o = &full[(size_t(y) * size_t(W) + size_t(x)) * 8];
                const int depth = std::clamp(int((14 - nearT) / 8 * 65535), 1, 65535);
                o[0] = uint8_t(depth & 255), o[1] = uint8_t(depth >> 8);
                o[2] = uint8_t(std::clamp(int(light / hits * 63.75f + .5f), 0, 255));
                o[3] = uint8_t(std::clamp(int(spec / hits * 127 + .5f), 0, 255));
                o[4] = uint8_t(slot);
                o[5] = uint8_t(std::clamp(int(255.f * hits / (ss * ss) + .5f), 1, 255));
                o[6] = uint8_t(std::clamp(int(u / hits * 255 + .5f), 0, 255));
                o[7] = uint8_t(std::clamp(int(v / hits * 255 + .5f), 0, 255));
            }
    };
    std::vector<std::thread> ts;
    const unsigned n = std::max(1u, std::thread::hardware_concurrency());
    for (unsigned i = 0; i < n; ++i)
        ts.emplace_back(work);
    for (auto &t : ts)
        t.join();
    // Keep only the piece's bounding box.
    int x0 = W, y0 = H, x1 = -1, y1 = -1;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            if (full[(size_t(y) * size_t(W) + size_t(x)) * 8 + 5])
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
    chibi::Layer l;
    l.name = name, l.frame = frame;
    if (x1 < 0)
        return l;
    l.x = x0, l.y = y0, l.w = x1 - x0 + 1, l.h = y1 - y0 + 1;
    for (int y = y0; y <= y1; ++y)
        l.px.insert(l.px.end(), full.begin() + long((size_t(y) * size_t(W) + size_t(x0)) * 8),
                    full.begin() + long((size_t(y) * size_t(W) + size_t(x1) + 1) * 8));
    std::cerr << "  " << name << (frame >= 0 ? " #" + std::to_string(frame) : "") << "  " << l.w << "x" << l.h << "\n";
    return l;
}

// One cast member in its own colours, as RGBA8 (straight alpha).
std::vector<uint32_t> renderCast(const CastMember &who, const Camera &cam, int ss) {
    occluders = [&who](V p, Hit &h) { who.piece(p, h); };
    const chibi::Layer l = bake(who.id, -1, [&who](V p, Hit &h) { who.piece(p, h); }, cam, ss);
    unsigned colour[chibi::Slots] = {0xe8b48f, 0x3a2418, 0x9e2429, 0x1a1a1c, 0x9e2429, 0x33425f, 0x1f1a17, 0x1a1a1c, 0x1f9e99,
                                     0x1b1715, 0xf09a8a, 0xf2f0ec, 0xfaf8f4, 0xeeece8, 0xd8dce2, 0x222226, 0xf0c04a, 0xd9a566,
                                     0x5a3522, 0xf4ead6, 0x2a2630, 0x888888, 0x444444, 0xffffff, 0x5a1218};
    for (auto [slot, hex] : who.colours)
        colour[slot] = hex;
    auto lin = [](unsigned v) { return std::pow(float(v & 255) / 255.f, 2.2f); };
    std::vector<uint32_t> out(size_t(cam.w) * size_t(cam.h), 0);
    for (int y = 0; y < l.h; ++y)
        for (int x = 0; x < l.w; ++x) {
            const uint8_t *q = &l.px[(size_t(y) * size_t(l.w) + size_t(x)) * 8];
            if (!q[5])
                continue;
            const float L = q[2] / 63.75f, S = q[3] / 127.f;
            const unsigned hex = colour[q[4]];
            float rgb[3] = {lin(hex >> 16), lin(hex >> 8), lin(hex)};
            if (q[4] == Slot::Skin && q[6])
                for (int i = 0; i < 3; ++i)
                    rgb[i] += (lin(0xf09a8a >> (16 - 8 * i)) - rgb[i]) * q[6] / 255.f * .55f;
            uint32_t px = uint32_t(q[5]) << 24;
            for (int i = 0; i < 3; ++i) {
                float v = q[4] == Slot::Glow ? rgb[i] * 1.7f : rgb[i] * L + S;
                v = v / (1 + v * .25f);
                px |= uint32_t(std::lround(std::pow(clampf(v * 1.08f, 0, 1), 1 / 2.2f) * 255)) << (8 * i);
            }
            out[(size_t(l.y + y) * size_t(cam.w)) + size_t(l.x + x)] = px;
        }
    return out;
}
Camera castCamera(int w, int h) {
    Camera cam;
    cam.w = w, cam.h = h, cam.fov = .112f;
    cam.eye = {2.6f, 2.5f, 8.8f};
    const V target{.25f, 1.86f, 0};
    cam.fw = norm(target - cam.eye), cam.rt = norm(cross(cam.fw, {0, 1, 0})), cam.up = cross(cam.rt, cam.fw);
    return cam;
}

std::vector<uint8_t> readFile(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
} // namespace

int main(int argc, char **argv) {
    gX = norm({.86f, .42f, -.05f});
    gZ = norm({-.12f, .06f, 1});
    gY = norm(cross(gZ, gX));
    gZ = cross(gX, gY);
    if (argc >= 6 && std::string(argv[1]) == "--preview") {
        chibi::Pack pack;
        if (!chibi::decode(readFile(argv[2]), pack))
            return std::cerr << "cannot read " << argv[2] << "\n", 1;
        const avatar::Avatar look = avatar::parse(argv[5]);
        chibi::Colours colours;
        if (argc > 6)
            colours.guitar = unsigned(std::strtoul(argv[6], nullptr, 16));
        if (argc > 7)
            colours.jacket = unsigned(std::strtoul(argv[7], nullptr, 16));
        std::vector<uint32_t> out(size_t(pack.w) * size_t(pack.h));
        chibi::compose(pack, look, colours, std::atoi(argv[4]), out.data());
        std::ofstream(argv[3], std::ios::binary).write(reinterpret_cast<const char *>(out.data()), long(out.size() * 4));
        std::cout << pack.w << " " << pack.h << "\n";
        return 0;
    }
    if (argc >= 7 && std::string(argv[1]) == "--guitar") {
        // One guitar alone, for mockups: chibi_bake --guitar KIND FINISH BASE SECOND OUT.rgba
        //   finishes: 0 solid, 10 wood, 11 glitter, 12 gradient, 13 pearl, 14 tie-dye, 15 stickers, 16 chrome
        const int kind = std::atoi(argv[2]), finish = std::atoi(argv[3]);
        const unsigned base = unsigned(std::strtoul(argv[4], nullptr, 16)), second = unsigned(std::strtoul(argv[5], nullptr, 16));
        Camera cam;
        cam.w = 560, cam.h = 420, cam.fov = .085f;
        const V target = fromG(.68f, 0, 0) * 1.f;
        cam.eye = target + V{.5f, .6f, 9.f};
        cam.fw = norm(target - cam.eye), cam.rt = norm(cross(cam.fw, {0, 1, 0})), cam.up = cross(cam.rt, cam.fw);
        auto piece = [kind](V p, Hit &h) {
            if (kind < 20)
                guitar(p, h, kind);
            else
                castGuitar(p, h, kind);
        };
        occluders = piece;
        const chibi::Layer l = bake("guitar", -1, piece, cam, 2);
        auto lin = [](unsigned v) { return std::pow(float(v & 255) / 255.f, 2.2f); };
        auto rgbOf = [&](unsigned hex, float out[3]) { out[0] = lin(hex >> 16), out[1] = lin(hex >> 8), out[2] = lin(hex); };
        auto hash = [](float a, float b) {
            uint32_t x = uint32_t(a * 7919.f) * 73856093u ^ uint32_t(b * 6151.f) * 19349663u;
            x ^= x >> 13, x *= 0x5bd1e995u, x ^= x >> 15;
            return (x & 0xffff) / 65535.f;
        };
        const unsigned fixedCol[chibi::Slots] = {0xe8b48f, 0x3a2418, 0, 0, 0, 0, 0, 0, 0, 0x1b1715, 0, 0xf2f0ec, 0xfaf8f4, 0xeeece8,
                                                 0xd8dce2, 0x222226, 0xf0c04a, 0xd9a566, 0x5a3522, 0xf4ead6, 0x7fd0ff, 0x888888,
                                                 0x444444, 0xbff0ff, 0x5a1218};
        std::vector<uint32_t> out(size_t(cam.w) * size_t(cam.h), 0);
        for (int y = 0; y < l.h; ++y)
            for (int x = 0; x < l.w; ++x) {
                const uint8_t *q = &l.px[(size_t(y) * size_t(l.w) + size_t(x)) * 8];
                if (!q[5])
                    continue;
                float L = q[2] / 63.75f, S = q[3] / 127.f;
                float c[3];
                const int slot = q[4];
                if (slot == Slot::GuitarBody) {
                    const float u = q[6] / 255.f, v = q[7] / 255.f;
                    float a[3], b[3];
                    rgbOf(base, a), rgbOf(second, b);
                    float t = 0;
                    switch (finish) {
                    case 10: { // wood: rings of grain along the body
                        const float g = std::sin((v * 38 + std::sin(u * 9) * 2.5f + std::sin(u * 31) * .4f)) * .5f + .5f;
                        t = .55f * g * g;
                        break;
                    }
                    case 11: { // glitter: flakes catching the light
                        const float f = hash(float(x + l.x), float(y + l.y));
                        t = .25f * hash(float(x + l.x) * 3, float(y + l.y) * 7);
                        if (f > .9f)
                            S += 1.2f * (f - .9f) * 10 * L;
                        break;
                    }
                    case 12: // gradient
                        t = std::clamp((u - .1f) / .8f, 0.f, 1.f);
                        break;
                    case 13: { // pearl: swirls that shift colour
                        const float w = std::sin(u * 14 + std::sin(v * 11) * 2) * std::sin(v * 13 + std::sin(u * 7) * 2);
                        t = .5f + .5f * w;
                        S += .15f;
                        break;
                    }
                    case 14: { // tie-dye: rings from the middle, three colours
                        const float r = std::hypot(u - .45f, v - .5f) * 9 + std::atan2(v - .5f, u - .45f) * 1.2f;
                        const float k = std::fmod(r, 3.f);
                        unsigned third = 0x2bb5a8;
                        float c3[3];
                        rgbOf(third, c3);
                        for (int i = 0; i < 3; ++i)
                            a[i] = k < 1 ? a[i] : k < 2 ? b[i] : c3[i];
                        t = 0;
                        break;
                    }
                    case 15: { // stickers: round and star decals on a solid body
                        const float cx[4] = {.3f, .52f, .74f, .14f}, cy[4] = {.72f, .8f, .64f, .46f}, cr[4] = {.08f, .07f, .065f, .06f};
                        const unsigned cc[4] = {0xffd23a, 0xff5aa0, 0x2bb5a8, 0xffffff};
                        for (int i = 0; i < 4; ++i)
                            if (std::hypot(u - cx[i], (v - cy[i]) * 1.2f) < cr[i]) {
                                rgbOf(cc[i], b);
                                t = 1;
                            }
                        break;
                    }
                    case 16: { // chrome: a mirror, dark with sharp bright bands
                        const float band = std::sin(v * 9 + u * 3) * .5f + .5f;
                        rgbOf(0xc8ccd4, a);
                        for (int i = 0; i < 3; ++i)
                            a[i] *= .35f + .9f * std::pow(band, 4.f);
                        S *= 2.2f;
                        break;
                    }
                    }
                    for (int i = 0; i < 3; ++i)
                        c[i] = a[i] + (b[i] - a[i]) * t;
                } else
                    rgbOf(fixedCol[slot], c);
                uint32_t px = uint32_t(q[5]) << 24;
                for (int i = 0; i < 3; ++i) {
                    float val = slot == Slot::Glow ? c[i] * 1.7f : c[i] * L + S;
                    val = val / (1 + val * .25f);
                    px |= uint32_t(std::lround(std::pow(clampf(val * 1.08f, 0, 1), 1 / 2.2f) * 255)) << (8 * i);
                }
                out[(size_t(l.y + y) * size_t(cam.w)) + size_t(l.x + x)] = px;
            }
        std::ofstream(argv[6], std::ios::binary).write(reinterpret_cast<const char *>(out.data()), long(out.size() * 4));
        return 0;
    }
    if (argc >= 3 && std::string(argv[1]) == "--venue-meta") {
        // What the game needs to line its live lights up with the baked rooms.
        std::ofstream m(argv[2]);
        m << "# id name riser lamps x y z ...\n";
        for (const auto &c : venueScenes()) {
            const auto lamps = venueLamps(c.id);
            m << c.id << ' ' << c.name << ' ' << c.riser << ' ' << lamps.size();
            for (V l : lamps)
                m << ' ' << l.x << ' ' << l.y << ' ' << l.z;
            m << '\n';
        }
        return 0;
    }
    if (argc >= 4 && std::string(argv[1]) == "--venue") {
        // A venue from one of the gameplay cameras: chibi_bake --venue NAME OUT.rgba [SS] [SHOT]
        //   shots: 0 main, 1 from the left, 2 from the right, 3 steep, 4 low and heroic, 5 the shop's close-up
        const VenueScene *v = nullptr;
        for (const auto &c : venueScenes())
            if (argv[2] == std::string(c.name))
                v = &c;
        if (!v)
            return std::cerr << "no venue " << argv[2] << "\n", 1;
        Camera cam;
        cam.w = 1280, cam.h = 720, cam.fov = .2f;
        cam.focal = 772, cam.cx = 640, cam.cy = 300;
        const int shot = argc > 5 ? std::atoi(argv[5]) : 0;
        // The same cameras as stage.cpp's placeCamera, held at the middle of their drift.
        const V from = venueShotFrom(shot), target = venueShotTo(shot);
        cam.eye = from;
        if (shot == 5)
            cam.cx = 900, cam.cy = 330;
        cam.fw = norm(target - cam.eye), cam.rt = norm(cross(cam.fw, {0, 1, 0})), cam.up = cross(cam.rt, cam.fw);
        marchNear = .3f, marchFar = 60, marchSteps = 300;
        occluders = v->piece;
        const int ss = argc > 4 ? std::atoi(argv[4]) : 2;
        const chibi::Layer l = bake(v->name, -1, v->piece, cam, ss);
        unsigned colour[chibi::Slots] = {0xe8b48f, 0x3a2418, 0x9e2429, 0x1a1a1c, 0x9e2429, 0x33425f, 0x1f1a17, 0x1a1a1c, 0x1f9e99,
                                         0x1b1715, 0xf09a8a, 0xf2f0ec, 0xfaf8f4, 0xeeece8, 0xd8dce2, 0x222226, 0xf0c04a, 0xa8743e,
                                         0x2a2622, 0xf4ead6, 0x2a2630, 0x888888, 0x444444, 0xffffff, 0x5a1218};
        for (auto [slot, hex] : v->colours)
            colour[slot] = hex;
        auto lin = [](unsigned c) { return std::pow(float(c & 255) / 255.f, 2.2f); };
        std::vector<uint32_t> out(size_t(cam.w) * size_t(cam.h));
        for (int y = 0; y < cam.h; ++y)
            for (int x = 0; x < cam.w; ++x) {
                // The sky: a gradient from top to bottom, and stars in orbit.
                const float t = float(y) / cam.h;
                uint32_t px = 0xff000000u;
                for (int i = 0; i < 3; ++i) {
                    const float a = float((v->sky >> (16 - 8 * i)) & 255), b = float((v->skyLow >> (16 - 8 * i)) & 255);
                    px |= uint32_t(a + (b - a) * t) << (8 * i);
                }
                uint32_t hsh = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u;
                hsh ^= hsh >> 13, hsh *= 0x5bd1e995u, hsh ^= hsh >> 15;
                if (v->stars && (hsh & 1023) < 3)
                    px = 0xffffffffu;
                out[size_t(y) * size_t(cam.w) + size_t(x)] = px;
            }
        for (int y = 0; y < l.h; ++y)
            for (int x = 0; x < l.w; ++x) {
                const uint8_t *q = &l.px[(size_t(y) * size_t(l.w) + size_t(x)) * 8];
                if (!q[5])
                    continue;
                const int slot = q[4];
                const bool glow = slot == Slot::Glow || slot == Slot::Lens || slot == Slot::Blush;
                const float L = q[2] / 63.75f * v->ambient, S = q[3] / 127.f * v->ambient;
                const unsigned hex = colour[slot];
                const float cov = q[5] / 255.f;
                uint32_t px = 0xff000000u;
                const uint32_t bg = out[(size_t(l.y + y) * size_t(cam.w)) + size_t(l.x + x)];
                for (int i = 0; i < 3; ++i) {
                    const float c = lin(hex >> (16 - 8 * i));
                    float val = glow ? c * 2.2f : c * L + S;
                    val = val / (1 + val * .25f);
                    const float fg = std::pow(clampf(val * 1.08f, 0, 1), 1 / 2.2f) * 255;
                    const float b = float((bg >> (8 * i)) & 255);
                    px |= uint32_t(std::lround(fg * cov + b * (1 - cov))) << (8 * i);
                }
                out[(size_t(l.y + y) * size_t(cam.w)) + size_t(l.x + x)] = px;
            }
        std::ofstream(argv[3], std::ios::binary).write(reinterpret_cast<const char *>(out.data()), long(out.size() * 4));
        return 0;
    }
    if (argc >= 3 && std::string(argv[1]) == "--cast-frames") {
        // Every cast member's loop and poses, as raw RGBA frames in DIR, plus cast.txt:
        //   chibi_bake --cast-frames DIR [id]
        const std::string dir = argv[2];
        const Camera cam = castCamera(340, 400);
        float fx, fy, hx, hy;
        cam.project({0, 0, .05f}, fx, fy);
        cam.project({0, 1, .05f}, hx, hy);
        float kx, ky;
        cam.project({0, .62f, 1.37f}, kx, ky); // the front of Bento's kick drum
        std::ofstream meta(dir + "/cast.txt", std::ios::app);
        for (const auto &c : cast()) {
            if (argc > 3 && argv[3] != std::string(c.id))
                continue;
            meta << c.id << " " << cam.w << " " << cam.h << " " << fx << " " << fy << " " << 1 / std::fabs(fy - hy) << " " << kx << " "
                 << ky << "\n";
            for (int f = 0; f < 14; ++f) {
                castPose = f < 12 ? 0 : f - 11;
                animT = f < 12 ? f / 12.f : 0;
                const auto out = renderCast(c, cam, 2);
                char name[64];
                std::snprintf(name, sizeof name, "/%s-%02d.rgba", c.id, f);
                std::ofstream(dir + name, std::ios::binary).write(reinterpret_cast<const char *>(out.data()), long(out.size() * 4));
            }
            castPose = 0, animT = 0;
        }
        return 0;
    }
    if (argc >= 3 && std::string(argv[1]) == "--fans") {
        // The crowd, seen from behind and above: chibi_bake --fans DIR -> fanK-P.rgba (P pose 0..2) plus fans.txt
        const std::string dir = argv[2];
        Camera cam;
        cam.w = 300, cam.h = 340, cam.fov = .112f;
        cam.eye = {-.8f, 4.6f, -8.6f};
        const V target{0, 1.5f, 0};
        cam.fw = norm(target - cam.eye), cam.rt = norm(cross(cam.fw, {0, 1, 0})), cam.up = cross(cam.rt, cam.fw);
        float fx, fy, hx, hy;
        cam.project({0, 0, 0}, fx, fy);
        cam.project({0, 1, 0}, hx, hy);
        std::ofstream meta(dir + "/fans.txt");
        meta << "# id w h footX footY worldPerPx\n";
        for (const auto &c : fans()) {
            meta << c.id << " " << cam.w << " " << cam.h << " " << fx << " " << fy << " " << 1 / std::fabs(fy - hy) << "\n";
            for (int pose = 0; pose < 3; ++pose) {
                fanPose = pose, animT = 0;
                const auto out = renderCast(c, cam, 2);
                char name[64];
                std::snprintf(name, sizeof name, "/%s-%d.rgba", c.id, pose);
                std::ofstream(dir + name, std::ios::binary).write(reinterpret_cast<const char *>(out.data()), long(out.size() * 4));
            }
        }
        return 0;
    }
    if (argc >= 4 && std::string(argv[1]) == "--cast") {
        // A whole cast member in one picture, for mockups: chibi_bake --cast ID OUT.rgba [W H]
        const CastMember *who = nullptr;
        for (const auto &c : cast())
            if (argv[2] == std::string(c.id))
                who = &c;
        if (!who)
            return std::cerr << "no cast member " << argv[2] << "\n", 1;
        const Camera cam = castCamera(argc > 5 ? std::atoi(argv[4]) : 420, argc > 5 ? std::atoi(argv[5]) : 560);
        const int ss = std::getenv("CHIBI_SS") ? std::atoi(std::getenv("CHIBI_SS")) : 2;
        const auto out = renderCast(*who, cam, ss);
        std::ofstream(argv[3], std::ios::binary).write(reinterpret_cast<const char *>(out.data()), long(out.size() * 4));
        std::cout << cam.w << " " << cam.h << "\n";
        return 0;
    }
    if (argc < 2)
        return std::cerr << "usage: chibi_bake OUT.bin [only-layer-prefix]\n", 1;
    const std::string only = argc > 2 ? argv[2] : "";
    const int ss = std::getenv("CHIBI_SS") ? std::atoi(std::getenv("CHIBI_SS")) : 2;
    Camera cam;
    cam.w = 460, cam.h = 540, cam.fov = .108f;
    cam.eye = {2.6f, 2.5f, 8.8f};
    const V target{.3f, 1.86f, 0};
    cam.fw = norm(target - cam.eye), cam.rt = norm(cross(cam.fw, {0, 1, 0})), cam.up = cross(cam.rt, cam.fw);

    occluders = [](V p, Hit &h) {
        bodyPiece(p, h, 0);
        headPiece(p, h);
        guitar(p, h, 0);
        armsPiece(p, h, 0);
    };
    chibi::Pack pack;
    pack.w = cam.w, pack.h = cam.h, pack.frames = 14; // 12 in the loop, then the two poses
    float fx, fy, hx, hy;
    cam.project({0, 0, .05f}, fx, fy);
    cam.project({0, 1, .05f}, hx, hy);
    pack.footX = fx, pack.footY = fy, pack.worldPerPx = 1 / std::fabs(fy - hy);
    for (int f = 0; f < pack.frames; ++f) {
        const float t = f < 12 ? float(f) / 12 : 0;
        const float bounce = .02f * std::fabs(std::sin(TAU * t * 2)) - .01f;
        const float bob = .035f * std::sin(TAU * (t * 2 - .15f));
        pack.bodyDy.push_back(-bounce / pack.worldPerPx);
        pack.headDy.push_back(-bob / pack.worldPerPx);
    }
    auto add = [&](const std::string &name, int frame, const Piece &piece) {
        if (!only.empty() && name.rfind(only, 0) != 0)
            return;
        auto l = bake(name, frame, piece, cam, ss);
        if (!l.px.empty())
            pack.layers.push_back(std::move(l));
    };
    for (int b = 0; b < 2; ++b) {
        add("body" + std::to_string(b), -1, [b](V p, Hit &h) { bodyPiece(p, h, b, false); });
        add("hoodie" + std::to_string(b), -1, [b](V p, Hit &h) { hoodiePiece(p, h, b); });
        add("skirt" + std::to_string(b), -1, [b](V p, Hit &h) { skirtPiece(p, h, b); });
        add("studs" + std::to_string(b), -1, [b](V p, Hit &h) { studsPiece(p, h, b); });
    }
    for (int st = 0; st < 5; ++st)
        add("shoes" + std::to_string(st), -1, [st](V p, Hit &h) { shoesPiece(p, h, st); });
    for (int n = 1; n <= 4; ++n)
        add("neck" + std::to_string(n), -1, [n](V p, Hit &h) { neckPiece(p, h, n); });
    for (int e = 0; e < 5; ++e)
        add("eyes" + std::to_string(e), -1, [e](V p, Hit &h) { playerEyes(p, h, e); });
    for (int m = 0; m < 5; ++m)
        add("mouth" + std::to_string(m), -1, [m](V p, Hit &h) { playerMouth(p, h, m); });
    for (int b = 1; b <= 3; ++b)
        add("beard" + std::to_string(b), -1, [b](V p, Hit &h) { playerBeard(p, h, b); });
    add("sad", -1, [](V p, Hit &h) { sadFace(p, h); });
    add("head", -1, [](V p, Hit &h) { headPiece(p, h); });
    add("lashes", -1, [](V p, Hit &h) { lashes(p, h); });
    add("earrings", -1, [](V p, Hit &h) { earrings(p, h); });
    for (int s = 0; s < avatar::Shapes; ++s) {
        static const int castKinds[4] = {FlyingV, Devil, Acoustic, Bass};
        auto piece = [s](V p, Hit &h) {
            if (s < 5)
                guitar(p, h, s);
            else
                castGuitar(p, h, castKinds[s - 5]);
        };
        // Shade each guitar with itself, not with the default guitar's knobs and pickups.
        const Piece saved = occluders;
        occluders = [piece](V p, Hit &h) {
            bodyPiece(p, h, 0);
            headPiece(p, h);
            armsPiece(p, h, 0);
            piece(p, h);
        };
        add("guitar" + std::to_string(s), -1, piece);
        occluders = saved;
    }
    for (int js = 0; js < 2; ++js)
        for (int b = 0; b < 2; ++b)
            add("jacket" + std::to_string(js) + "b" + std::to_string(b), -1, [js, b](V p, Hit &h) { jacketPiece(js, b, p, h); });
    for (int g = 1; g <= 4; ++g)
        add("glasses" + std::to_string(g), -1, [g](V p, Hit &h) { glassesPiece(g, p, h); });
    for (int hw = 1; hw <= 4; ++hw)
        add("hat" + std::to_string(hw), -1, [hw](V p, Hit &h) {
            int slot;
            take(h, hatShape(hw, p, &slot), slot);
        });
    for (int i = 0; i < avatar::HairChoices; ++i) {
        const int style = avatar::hairStyles[i];
        if (style == 8)
            continue;
        add("hair" + std::to_string(style), -1, [style](V p, Hit &h) { take(h, hairStyle(style, p), Slot::Hair); });
        for (int hw = 1; hw <= 4; ++hw)
            add("hair" + std::to_string(style) + "h" + std::to_string(hw), -1,
                [style, hw](V p, Hit &h) { take(h, std::max(hairStyle(style, p), -hatRoom(hw, p)), Slot::Hair); });
    }
    for (int f = 0; f < pack.frames; ++f) {
        // The strumming loop, then a fist up (won a duel) and the arms at rest (lost).
        const float t = f < 12 ? float(f) / 12 : 0;
        const int pose = f < 12 ? 0 : f - 11;
        add("arms", f, [t, pose](V p, Hit &h) {
            castPose = pose, animT = t;
            castArms(p, h);
            castPose = 0;
        });
    }
    const auto bytes = chibi::encode(pack);
    std::ofstream(argv[1], std::ios::binary).write(reinterpret_cast<const char *>(bytes.data()), long(bytes.size()));
    std::cerr << pack.layers.size() << " layers, " << bytes.size() / 1024 << " KB\n";
}
