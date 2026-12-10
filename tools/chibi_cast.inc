// The band and the rivals as chibi toys, for tools/chibi_bake.cpp (included
// inside its anonymous namespace). Each character is one figure with its own
// palette; slots Accent, Accent2 and Glow carry their particular colours.

// Faces: eyes 0 happy arcs, 1 open, 2 smug half-closed, 3 angry; mouth 0 smile,
// 1 singing O, 2 grin with teeth, 3 flat smirk.
int castPose = 0; // 0 playing, 1 cheering (won), 2 sulking (lost)
// A point on the face's surface (the head of centre c), lifted a hair off it:
// brows and the like sit on the skin instead of sinking into it.
V onFace(V c, float x, float y, float lift = .006f) {
    const float k = 1 - (x / headR.x) * (x / headR.x) - (y / headR.y) * (y / headR.y);
    return c + V{x, y, headR.z * std::sqrt(std::max(0.f, k)) + lift};
}
// An eyebrow over the eye on side s, from the nose outwards; `drop` lowers its
// inner end (angry), `lift` raises its outer end.
void brow(V p, Hit &h, V c, int s, float drop = 0, float lift = 0) {
    take(h, capsule(p, onFace(c, s * .13f, .1f - drop), onFace(c, s * .37f, .13f + lift), .03f), Slot::Ink);
}
void face(V p, Hit &h, int eyes, int mouth, V c = headC, float browTilt = 0) {
    if (castPose == 1)
        eyes = 0, mouth = 2;
    if (castPose == 2) { // eyes shut, sad, and a frown
        for (int s = -1; s <= 1; s += 2) {
            V q = p - (c + V{s * .27f, -.12f, .67f});
            q.y = -q.y;
            take(h, arcXY(q, .9f, .1f, .026f), Slot::Ink);
            take(h, capsule(p, c + V{s * .38f, .1f, .6f}, c + V{s * .14f, .16f, .66f}, .028f), Slot::Ink);
        }
        take(h, arcXY(p - (c + V{0, -.3f, .69f}), .9f, .12f, .028f), Slot::Ink);
        return;
    }
    for (int s = -1; s <= 1 && eyes != 9; s += 2) {
        const V e = c + V{s * .27f, -.08f, .67f};
        if (eyes == 0)
            take(h, arcXY(p - e, .95f, .11f, .028f), Slot::Ink);
        else {
            float eye = ellipsoid(p, e + V{0, 0, -.02f}, {.075f, .1f, .05f});
            if (eyes >= 2) // a lid across the top, tilted down to the nose when angry
                eye = std::max(eye, (p.y - e.y) - .02f + (eyes == 3 ? s * (p.x - e.x) * .55f : 0));
            take(h, eye, Slot::Ink);
            take(h, sphere(p, e + V{s * .02f, eyes >= 2 ? -.02f : .035f, .03f}, .022f), Slot::White);
        }
        brow(p, h, c, s, eyes == 3 ? .06f : 0, eyes == 3 ? .06f : browTilt);
    }
    const V m = c + V{0, -.22f, .69f};
    switch (mouth) {
    case 9:
        break;
    case 1: // singing: a round open mouth
        take(h, ellipsoid(p, m + V{0, -.02f, -.02f}, {.085f, .09f, .05f}), Slot::Mouth);
        break;
    case 2: { // a wide grin full of teeth
        const float lower = std::max(ellipsoid(p, m + V{0, .02f, -.03f}, {.17f, .11f, .06f}), p.y - (m.y + .02f));
        take(h, lower, Slot::Mouth);
        take(h, std::max(std::max(ellipsoid(p, m + V{0, .02f, -.025f}, {.155f, .1f, .06f}), p.y - (m.y + .02f)), (m.y - .035f) - p.y),
             Slot::White);
        break;
    }
    case 3: { // a crooked smirk
        V q = p - (m + V{.04f, .01f, 0});
        q.y = -q.y - q.x * .4f;
        take(h, arcXY(q, .8f, .13f, .026f), Slot::Ink);
        break;
    }
    default: {
        V q = p - m;
        q.y = -q.y;
        take(h, arcXY(q, 1.0f, .15f, .03f), Slot::Ink);
    }
    }
}

// The player's faces: eyes (0 happy, 1 open, 2 smug, 3 wink, 4 stars) and
// mouths (0 smile, 1 grin, 2 shout, 3 smirk, 4 tongue out), as separate pieces.
void playerEyes(V p, Hit &h, int style) {
    if (style <= 2) {
        face(p, h, style, 9);
        return;
    }
    for (int s = -1; s <= 1; s += 2) {
        const V e = headC + V{s * .27f, -.08f, .67f};
        if (style == 4) { // starry: gold stars for eyes
            take(h, extrude(star2(p.x - e.x, p.y - e.y, .12f, .055f, 5), p.z - e.z - .01f, .02f, .012f), Slot::Gold);
        } else if (s < 0) { // the wink: one eye shut
            V q = p - e;
            q.y = -q.y;
            take(h, std::max(capsule(p, e + V{-.1f, 0, 0}, e + V{.1f, .02f, 0}, .028f), -1.f), Slot::Ink);
        } else {
            take(h, ellipsoid(p, e + V{0, 0, -.02f}, {.075f, .1f, .05f}), Slot::Ink);
            take(h, sphere(p, e + V{s * .02f, .035f, .03f}, .022f), Slot::White);
        }
        brow(p, h, headC, s, 0, style == 3 && s < 0 ? -.04f : 0);
    }
}
void playerMouth(V p, Hit &h, int style) {
    static const int asCast[5] = {0, 2, 1, 3, 0};
    face(p, h, 9, asCast[std::clamp(style, 0, 4)]);
    if (style == 2) // a bigger shout
        take(h, ellipsoid(p, headC + V{0, -.27f, .66f}, {.12f, .13f, .06f}), Slot::Mouth);
    if (style == 4) // the tongue out under the smile
        take(h, ellipsoid(p, headC + V{.03f, -.31f, .68f}, {.07f, .08f, .04f}), Slot::Accent2);
}
void playerBeard(V p, Hit &h, int style) {
    const V c = headC;
    if (style == 1 || style == 3)
        take(h, smin(ellipsoid(p, c + V{-.08f, -.16f, .69f}, {.1f, .045f, .04f}), ellipsoid(p, c + V{.08f, -.16f, .69f}, {.1f, .045f, .04f}), .03f),
             Slot::Hair);
    if (style == 2) // a goatee: a tuft on the chin
        take(h, smin(ellipsoid(p, c + V{0, -.47f, .55f}, {.1f, .1f, .07f}), ellipsoid(p, c + V{0, -.58f, .5f}, {.05f, .07f, .05f}), .04f),
             Slot::Hair);
    if (style == 3) { // a full beard round the jaw, the mouth left clear
        const float beard = std::max(ellipsoid(p, c + V{0, -.34f, .24f}, {.62f, .38f, .48f}), p.y - (c.y - .19f));
        take(h, std::max(beard, -ellipsoid(p, c + V{0, -.25f, .74f}, {.17f, .1f, .12f})), Slot::Hair);
    }
}
void sadFace(V p, Hit &h) {
    castPose = 2;
    face(p, h, 0, 0);
    castPose = 0;
}

// Guitars for the cast: kinds beyond the player's shapes.
enum Kind { Bass = 20, Resonator, DoubleNeck, Pitchfork, Ship, IceV, Saucer, MachineV, FlyingV, Explorer, Devil, Acoustic, Ukulele, Keytar };
float kindShape(int kind, float x, float y) {
    switch (kind) {
    case Bass:
        return bodyShape(0, x * .92f, y * .92f) / .92f;
    case Resonator:
    case Ship:
        return bodyShape(1, x, y);
    case DoubleNeck:
        return bodyShape(2, x * .82f, y * .82f) / .82f;
    case Pitchfork: { // a V with spikes along its wings
        float d = bodyShape(3, x, y);
        for (int i = 0; i < 3; ++i)
            for (int s = -1; s <= 1; s += 2)
                d = std::min(d, tri(x, y, -.2f - .2f * i, s * (.2f + .12f * i), -.32f - .2f * i, s * (.28f + .12f * i),
                                    -.1f - .2f * i, s * (.5f + .08f * i)));
        return d;
    }
    case IceV:
    case MachineV:
        return bodyShape(3, x, y);
    case Saucer:
        return std::hypot(x + .05f, y * 1.0f) - .5f;
    case FlyingV: { // two straight wings and the notch between them
        const float v = tri(x, y, .48f, 0, -.82f, .5f, -.82f, -.5f);
        return std::max(v, -tri(x, y, -.95f, .26f, -.95f, -.26f, -.25f, 0)) + .0f - .035f;
    }
    case Explorer: // angular, like a lightning bolt
        return std::min(tri(x, y, .48f, .14f, -.8f, .52f, -.55f, -.3f), tri(x, y, .34f, -.1f, -.22f, -.44f, -.6f, -.28f)) - .035f;
    case Devil: { // two sharp horns, SG style
        float d = smin(std::hypot((x + .1f) * .95f, y) - .44f, std::hypot(x - .2f, y * 1.15f) - .3f, .1f);
        d = std::max(d, -(std::hypot(x - .58f, y * 1.3f) - .2f));
        for (int s = -1; s <= 1; s += 2)
            d = smin(d, tri(x, y * s, .12f, .16f, .66f, .36f, .3f, .03f) - .02f, .06f);
        return d;
    }
    case Acoustic: // toy-sized: no bigger than the electric bodies
        return smin(std::hypot(x + .12f, y) - .44f, std::hypot(x - .3f, y) - .32f, .12f);
    case Ukulele:
        return (smin(std::hypot(x * 1.6f + .3f, y * 1.6f) - .52f, std::hypot(x * 1.6f - .5f, y * 1.6f) - .39f, .14f)) / 1.6f;
    case Keytar:
        return std::max(std::fabs(x + .1f) - .72f, std::fabs(y) - .2f) - .06f;
    }
    return bodyShape(0, x, y);
}
void castGuitar(V p, Hit &world, int kind) {
    Hit h;
    const V q = toG(p);
    const float thick = kind == Saucer ? .07f : kind == Acoustic ? .1f : kind == Ukulele ? .1f : .085f;
    const float neckLen = kind == Bass ? 1.25f : kind == Ukulele ? .55f : kind == Keytar ? .45f : 1.0f;
    if (kind == Acoustic || kind == Ukulele) { // a sound hole with its rosette, a bridge, no pickups
        const float sc = kind == Ukulele ? .62f : .85f, hx = kind == Ukulele ? .12f : .2f;
        take(h, extrude(std::hypot(q.x - hx, q.y) - .13f * sc, q.z - thick, .02f, .006f), Slot::Dark);
        take(h, std::max(std::fabs(std::hypot(q.x - hx, q.y) - .16f * sc) - .018f * sc, std::fabs(q.z - thick) - .008f), Slot::Guard);
        take(h, rbox(q, {kind == Ukulele ? -.18f : -.26f, 0, thick + .01f}, {.035f, .14f * sc, .015f}, .01f), Slot::Fretboard);
    }
    if (kind == Keytar) { // the keys along the body, a grip on the neck
        for (int k = 0; k < 13; ++k) {
            const float kx = -.72f + k * .105f;
            take(h, rbox(q, {kx, -.04f, thick + .01f}, {.045f, .15f, .02f}, .01f), Slot::White);
            if (k % 7 != 2 && k % 7 != 6 && k < 12)
                take(h, rbox(q, {kx + .052f, .04f, thick + .03f}, {.028f, .09f, .02f}, .008f), Slot::Dark);
        }
    }
    take(h, extrude(kindShape(kind, q.x, q.y), q.z, thick, .04f), Slot::GuitarBody,
         clampf((q.x + .75f) / 1.45f, 0, 1), clampf((q.y + .6f) / 1.2f, 0, 1));
    if (kind == Saucer) { // a dome and lights round the rim
        take(h, std::max(sphere(q, {-.05f, 0, 0}, .24f), -q.z + .02f), Slot::Lens);
        for (int i = 0; i < 10; ++i) {
            const float a = TAU * i / 10;
            take(h, sphere(q, {-.05f + std::cos(a) * .46f, std::sin(a) * .46f, thick * .6f}, .035f), Slot::Glow);
        }
    }
    if (kind == Resonator) { // the cone cover and its holes
        take(h, extrude(std::hypot(q.x + .12f, q.y) - .25f, q.z - thick, .02f, .01f), Slot::Metal);
        for (int s = -1; s <= 1; s += 2)
            take(h, extrude(std::hypot(q.x - .25f, q.y - s * .17f) - .06f, q.z - thick, .015f, .008f), Slot::Dark);
    }
    if (kind == Ship) { // a brass anchor on the wood
        const V a{-.12f, 0, thick + .01f};
        take(h, capsule(q, a + V{0, .18f, 0}, a + V{0, -.18f, 0}, .025f), Slot::Gold);
        take(h, capsule(q, a + V{-.08f, .12f, 0}, a + V{.08f, .12f, 0}, .022f), Slot::Gold);
        take(h, std::max(torus(V{q.y - a.y, q.z - a.z, q.x - a.x + .02f}, {0, 0, 0}, .14f, .025f), q.x - a.x), Slot::Gold);
    }
    if (kind == IceV || kind == MachineV) // glowing edges
        take(h, std::max(std::fabs(kindShape(kind, q.x, q.y) + .03f) - .022f, std::fabs(q.z) - thick - .01f), Slot::Glow);
    if (kind == Bass || kind == Resonator || kind == DoubleNeck || kind == Ship) {
        float g2 = std::max(kindShape(kind, q.x * 1.12f + .02f, q.y * 1.12f), -(q.x + .38f));
        g2 = std::max(g2, q.y - .05f);
        if (kind != Resonator)
            take(h, std::max(g2, std::fabs(q.z - thick) - .012f), Slot::Guard);
    }
    auto neck = [&](float y, float len, int strings) {
        take(h, rbox(q, {.38f + len * .62f, y, 0}, {len * .62f, .065f, .04f}, .03f), kind == MachineV ? Slot::Dark : Slot::Wood);
        take(h, rbox(q, {.38f + len * .62f, y, .045f}, {len * .6f, .06f, .015f}, .008f), Slot::Fretboard);
        const float hx = .38f + len * 1.24f + .1f;
        if (kind == Pitchfork) { // a pitchfork for a headstock
            for (int k = -1; k <= 1; ++k)
                take(h, capsule(q, {hx - .05f, y + k * .07f, 0}, {hx + .25f, y + k * .1f, 0}, .025f), Slot::Metal);
            take(h, capsule(q, {hx - .08f, y - .1f, 0}, {hx - .08f, y + .1f, 0}, .03f), Slot::Metal);
        } else
            take(h, rbox(q, {hx, y + .02f, 0}, {.13f, .1f, .03f}, .05f), kind == MachineV ? Slot::Dark : Slot::Wood);
        for (int i = 0; i < (strings > 4 ? 3 : 2); ++i) {
            take(h, sphere(q, {hx - .08f + .09f * i, y + .13f, 0}, .035f), Slot::Metal);
            take(h, sphere(q, {hx - .08f + .09f * i, y - .09f, 0}, .035f), Slot::Metal);
        }
        for (int s = -1; s <= 1; ++s)
            take(h, capsule(q, {kind == Acoustic ? -.26f : kind == Ukulele ? -.18f : -.32f, y + s * .035f, thick + .035f},
                            {hx - .12f, y + s * .028f, .065f}, .009f),
                 Slot::Metal);
    };
    if (kind == DoubleNeck) {
        neck(-.02f, .95f, 6);
        neck(.24f, .8f, 6);
    } else if (kind == Keytar)
        take(h, capsule(q, {.62f, 0, 0}, {1.3f, 0, 0}, .07f), Slot::Dark); // the handle
    else
        neck(0, neckLen, kind == Bass || kind == Ukulele ? 4 : 6);
    if (kind != Acoustic && kind != Ukulele && kind != Keytar) {
        take(h, rbox(q, {.1f, 0, thick + .01f}, {.05f, .1f, .02f}, .015f), Slot::Dark);
        take(h, rbox(q, {-.32f, 0, thick + .015f}, {.04f, .11f, .025f}, .015f), Slot::Metal);
    }
    take(world, h.d * GScale, h.slot, h.u, h.v);
}

// A bigger head of the default ellipsoid plus ears; skin in the Skin slot.
void plainHead(V p, Hit &h, bool ears = true) {
    take(h, headSolid(p), Slot::Skin);
    if (ears)
        for (int s = -1; s <= 1; s += 2)
            take(h, sphere(p, {s * .79f, 2.22f, -.02f}, .14f), Slot::Skin);
}
// Cheap 3D cell noise for patterned cloth (leopard, fur tufts).
float cellNoise(V p, float scale) {
    const V q = p * scale;
    const int ix = int(std::floor(q.x)), iy = int(std::floor(q.y)), iz = int(std::floor(q.z));
    float best = 9;
    for (int z = -1; z <= 1; ++z)
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) {
                const uint32_t hsh = uint32_t((ix + x) * 73856093) ^ uint32_t((iy + y) * 19349663) ^ uint32_t((iz + z) * 83492791);
                const V c{ix + x + (hsh & 255) / 255.f, iy + y + ((hsh >> 8) & 255) / 255.f, iz + z + ((hsh >> 16) & 255) / 255.f};
                best = std::min(best, len(q - c));
            }
    return best;
}
void remap(Hit &h, int from, int to) {
    if (h.slot == from)
        h.slot = to;
}

// Strumming, or the strumming fist up when the character won.
void castArms(V p, Hit &h) {
    if (castPose != 1) {
        armsPiece(p, h, castPose == 2 ? 0 : animT);
        return;
    }
    Hit tmp;
    armsPiece(p, tmp, 0);
    // Keep the fretting arm; raise the other.
    const V palm = fromG(.98f, -.04f, .17f);
    take(h, capsule2(p, {.48f, 1.42f, .02f}, {.8f, 1.16f, .22f}, .15f, .13f), Slot::Sleeve);
    take(h, capsule2(p, {.8f, 1.16f, .22f}, palm - V{.02f, .06f, .05f}, .13f, .115f), Slot::Sleeve);
    take(h, sphere(p, palm, .115f), Slot::Skin);
    take(h, capsule2(p, {-.48f, 1.42f, .02f}, {-.84f, 1.82f, .14f}, .15f, .13f), Slot::Sleeve);
    take(h, capsule2(p, {-.84f, 1.82f, .14f}, {-.92f, 2.26f, .2f}, .13f, .115f), Slot::Sleeve);
    take(h, sphere(p, {-.93f, 2.38f, .22f}, .125f), Slot::Skin);
}

// --- the band -------------------------------------------------------------
void nina(V p, Hit &h) { // the singer: platinum crop, green jacket, a mic
    bodyPiece(p, h, 1);
    jacketPiece(1, 1, p, h);
    plainHead(p, h);
    face(p, h, 0, 1);
    lashes(p, h);
    earrings(p, h);
    take(h, hairStyle(0, p), Slot::Hair);
    // Mic to the mouth in the right hand, the left fist up.
    const V mic{.16f, 1.98f, .86f};
    take(h, sphere(p, mic, .09f), Slot::Metal);
    take(h, capsule2(p, mic + V{.04f, -.08f, -.02f}, mic + V{.12f, -.32f, -.06f}, .05f, .04f), Slot::Dark);
    take(h, capsule2(p, {.48f, 1.42f, .02f}, {.66f, 1.3f, .45f}, .15f, .13f), Slot::Sleeve);
    take(h, capsule2(p, {.66f, 1.3f, .45f}, {.32f, 1.66f, .76f}, .13f, .115f), Slot::Sleeve);
    take(h, sphere(p, {.27f, 1.7f, .79f}, .115f), Slot::Skin);
    const float pump = .5f + .5f * std::cos(TAU * animT * 2); // the fist punches up on the beat
    const V elbow{-.84f, 1.6f + .2f * pump, .12f}, fist{-.95f, 1.9f + .45f * pump, .22f};
    take(h, capsule2(p, {-.48f, 1.42f, .02f}, elbow, .15f, .13f), Slot::Sleeve);
    take(h, capsule2(p, elbow, fist - V{0, .1f, 0}, .13f, .115f), Slot::Sleeve);
    take(h, sphere(p, fist, .125f), Slot::Skin);
}
void luna(V p, Hit &h) { // the bassist: violet bob, white jacket, a red bass
    bodyPiece(p, h, 1);
    jacketPiece(1, 1, p, h);
    plainHead(p, h);
    face(p, h, 2, 3);
    lashes(p, h);
    take(h, hairStyle(3, p), Slot::Hair);
    castGuitar(p, h, Bass);
    castArms(p, h);
}
void bento(V p, Hit &h) { // the drummer: beanie and beard, behind a toy kit
    // Seated: the stool, thighs forward, shins down.
    take(h, std::max(len(V{p.x, 0, p.z + .05f}) - .45f, std::fabs(p.y - .55f) - .08f), Slot::Dark);
    take(h, capsule(p, {0, .1f, -.05f}, {0, .5f, -.05f}, .08f), Slot::Metal);
    V q = p + V{0, -.25f, 0}; // the whole figure sits a little lower
    take(h, torso(q, 0), Slot::Top);
    take(h, torus(q, {0, .78f, 0}, .47f, .07f), Slot::Top);
    for (int s = -1; s <= 1; s += 2) {
        take(h, capsule2(p, {s * .25f, .85f, 0}, {s * .32f, .85f, .55f}, .17f, .15f), Slot::Pants);
        take(h, capsule2(p, {s * .32f, .85f, .55f}, {s * .34f, .25f, .62f}, .15f, .14f), Slot::Pants);
        take(h, ellipsoid(p, {s * .34f, .12f, .76f}, {.14f, .11f, .21f}), Slot::Shoes);
    }
    const V hc = headC + V{0, .25f, 0};
    take(h, ellipsoid(p, hc, headR), Slot::Skin);
    for (int s = -1; s <= 1; s += 2)
        take(h, sphere(p, hc + V{s * .79f, -.06f, -.02f}, .14f), Slot::Skin);
    face(p, h, 0, 0, hc);
    // A full beard under the smile, and the beanie.
    float beard = std::max(ellipsoid(p, hc + V{0, -.38f, .26f}, {.66f, .44f, .5f}), p.y - (hc.y - .23f));
    beard = smin(beard, ellipsoid(p, hc + V{0, -.27f, .66f}, {.13f, .06f, .05f}), .03f); // moustache
    take(h, std::max(beard, -ellipsoid(p, hc + V{0, -.22f, .73f}, {.1f, .04f, .06f})), Slot::Hair);
    const V bq = p - V{0, .25f, 0};
    take(h, std::min(std::max(ellipsoid(bq, {0, 2.5f, -.02f}, {.87f, .8f, .83f}), 2.38f - bq.y),
                     torus(bq, {0, 2.42f, -.02f}, .83f, .1f)),
         Slot::HeadColor);
    // The kit: kick drum, snare, tom, floor tom, a crash.
    auto drum = [&](V c, V axis, float r, float depth, bool front) {
        const V a = norm(axis);
        const V d = p - c;
        const float along = dot(d, a);
        const float radial = len(d - a * along);
        const float shell = std::max(radial - r, std::fabs(along) - depth);
        const float rounded = std::max(radial - r + .02f, std::fabs(along) - depth - .02f) - .0f;
        take(h, std::min(shell, rounded) + .0f, Slot::Accent);
        take(h, std::max(radial - r * .93f, std::fabs(std::fabs(along) - depth - .006f) - .014f), front ? Slot::White : Slot::White);
        take(h, std::max(std::sqrt(std::pow(radial - r - .01f, 2.f) + std::pow(std::fabs(along) - depth + .02f, 2.f)) - .028f, -1.f),
             Slot::Metal);
    };
    drum({0, .62f, 1.15f}, {0, 0, 1}, .52f, .2f, true);
    drum({-.6f, 1.1f, .85f}, {.1f, 1, .25f}, .3f, .09f, false);
    drum({.38f, 1.38f, .95f}, {0, 1, .45f}, .24f, .1f, false);
    drum({.95f, .8f, .55f}, {0, 1, .1f}, .32f, .14f, false);
    const V cym{-1.0f, 1.85f, .55f};
    take(h, std::max(std::fabs(dot(p - cym, norm({.25f, 1, .35f}))) - .015f, len(p - cym) - .42f), Slot::Gold);
    take(h, capsule(p, cym, {-1.0f, .1f, .55f}, .025f), Slot::Metal);
    // Arms up with the sticks.
    const float hitL = std::fabs(std::sin(TAU * animT * 2)), hitR = std::fabs(std::sin(TAU * animT * 2 + 1.6f));
    const V handL{-.5f, 1.3f + .3f * hitL, .78f}, handR{.42f, 1.5f + .35f * hitR, .72f};
    take(h, capsule2(q, {-.48f, 1.42f, .02f}, {-.68f, 1.25f, .45f}, .15f, .13f), Slot::Top);
    take(h, capsule2(p, {-.68f, 1.5f, .45f}, handL, .13f, .115f), Slot::Top);
    take(h, sphere(p, handL, .115f), Slot::Skin);
    take(h, capsule2(q, {.48f, 1.42f, .02f}, {.72f, 1.35f, .4f}, .15f, .13f), Slot::Top);
    take(h, capsule2(p, {.72f, 1.6f, .4f}, handR, .13f, .115f), Slot::Top);
    take(h, sphere(p, handR, .115f), Slot::Skin);
    take(h, capsule(p, handL + V{.05f, .05f, -.05f}, handL + V{.35f, -.25f, .4f}, .025f), Slot::Wood);
    take(h, capsule(p, handR + V{-.05f, .08f, -.05f}, handR + V{-.25f, .45f, .35f}, .025f), Slot::Wood);
}

// --- the rivals -------------------------------------------------------------
void rubi(V p, Hit &h) { // Dona Rubi: silver bun, red dress, cat-eye glasses, a resonator
    bodyPiece(p, h, 1);
    // A flared skirt over the legs.
    take(h, std::max(capsule2(p, {0, .38f, 0}, {0, .95f, 0}, .56f, .44f), .32f - p.y), Slot::Top);
    plainHead(p, h);
    face(p, h, 2, 0);
    earrings(p, h);
    take(h, closeShell(p, .05f), Slot::Hair);
    take(h, sphere(p, {0, 3.1f, -.3f}, .3f), Slot::Hair);
    for (int s = -1; s <= 1; s += 2) { // cat-eye frames, swept up at the outer corners
        const V c{s * .27f, 2.22f, .72f};
        const V q = p - c;
        float l2 = std::hypot(q.x * .9f, q.y * 1.25f) - .16f;
        l2 = std::min(l2, tri(q.x * s, q.y, .05f, .06f, .26f, .2f, .14f, -.02f));
        take(h, extrude(l2, q.z, .022f, .012f), Slot::Lens);
        take(h, std::sqrt(l2 * l2 + q.z * q.z) - .03f, Slot::Accent2);
    }
    castGuitar(p, h, Resonator);
    castArms(p, h);
}
void viktor(V p, Hit &h) { // Viktor Kade: blond mane, leopard jacket, white double neck
    bodyPiece(p, h, 0);
    jacketPiece(1, 0, p, h);
    castArms(p, h);
    if ((h.slot == Slot::Jacket || h.slot == Slot::Sleeve) && h.d < .05f && cellNoise(p, 9) < .32f)
        h.slot = Slot::Accent2; // leopard spots
    plainHead(p, h);
    face(p, h, 2, 2);
    float mane = hairStyle(1, p) - .05f;
    const V lumps[] = {{-.6f, 2.85f, .1f}, {.6f, 2.85f, .1f}, {0, 3.1f, 0}, {-.85f, 2.3f, -.2f}, {.85f, 2.3f, -.2f}, {0, 2.2f, -.7f}};
    for (V l : lumps)
        mane = smin(mane, sphere(p, l, .3f), .15f);
    take(h, std::max(mane, -faceCut(p)), Slot::Hair);
    castGuitar(p, h, DoubleNeck);
}
void mk77(V p, Hit &h) { // MK-77: a chrome robot with a visor
    const V hc{0, 2.28f, 0};
    take(h, rbox(p, hc, {.74f, .66f, .64f}, .3f), Slot::Accent);
    take(h, std::max(rbox(p, hc + V{0, -.02f, .58f}, {.6f, .16f, .1f}, .1f), .5f - p.z), Slot::Dark);
    take(h, std::max(rbox(p, hc + V{0, -.02f, .62f}, {.52f, .08f, .08f}, .06f), .55f - p.z), Slot::Glow);
    take(h, capsule(p, hc + V{.35f, .6f, 0}, hc + V{.45f, 1.0f, 0}, .025f), Slot::Metal);
    take(h, sphere(p, hc + V{.46f, 1.04f, 0}, .07f), Slot::Glow);
    for (int s = -1; s <= 1; s += 2)
        take(h, std::max(len(V{p.y - hc.y, p.z - hc.z, 0}) - .16f, std::fabs(p.x - s * .77f) - .06f), Slot::Dark);
    take(h, rbox(p, {0, 1.15f, 0}, {.46f, .42f, .36f}, .16f), Slot::Accent);
    take(h, rbox(p, {0, 1.25f, .36f}, {.14f, .1f, .03f}, .03f), Slot::Glow);
    for (int s = -1; s <= 1; s += 2) {
        take(h, capsule(p, {s * .24f, .72f, 0}, {s * .26f, .25f, .02f}, .14f), Slot::Accent);
        take(h, sphere(p, {s * .25f, .5f, .02f}, .15f), Slot::Dark);
        take(h, rbox(p, {s * .27f, .12f, .1f}, {.17f, .12f, .27f}, .08f), Slot::Dark);
    }
    Hit arms;
    castArms(p, arms);
    remap(arms, Slot::Sleeve, Slot::Accent);
    remap(arms, Slot::Skin, Slot::Dark);
    take(h, arms.d, arms.slot);
    castGuitar(p, h, MachineV);
}
void lived(V p, Hit &h) { // Lived: an eighties album-cover devil, played for laughs
    bodyPiece(p, h, 0);
    // A cape behind, red inside.
    const float cape = std::max(std::max(std::fabs(len(V{p.x * .8f, 0, p.z + .1f}) - .62f) - .03f, p.z + .05f),
                                std::max(p.y - 1.6f, .2f - p.y));
    take(h, cape, len(V{p.x * .8f, 0, p.z + .1f}) < .62f ? Slot::Accent2 : Slot::Dark);
    for (int s = -1; s <= 1; s += 2) { // studded shoulder pads
        take(h, ellipsoid(p, {s * .5f, 1.52f, 0}, {.26f, .16f, .26f}), Slot::Dark);
        for (int k = 0; k < 3; ++k)
            take(h, sphere(p, {s * (.4f + k * .1f), 1.66f - k * .02f, .08f}, .035f), Slot::Metal);
    }
    // The tail, curling up behind, an arrowhead at the end.
    float tail = 1e9f;
    for (int i = 0; i < 12; ++i) {
        const float t = i / 11.f, a = t * 2.4f;
        tail = smin(tail, sphere(p, {.4f + std::sin(a) * .5f, .75f + t * .9f, -.45f - std::cos(a) * .3f}, .06f), .05f);
    }
    take(h, tail, Slot::Skin);
    take(h, std::max(tri(p.x - 1.05f, p.y - 1.75f, 0, .18f, -.12f, -.05f, .12f, -.05f), std::fabs(p.z + .6f) - .03f), Slot::Skin);
    plainHead(p, h, false);
    for (int s = -1; s <= 1; s += 2) { // pointed ears and curling horns
        take(h, capsule2(p, {s * .74f, 2.25f, -.02f}, {s * 1.0f, 2.45f, -.08f}, .12f, .02f), Slot::Skin);
        float horn = 1e9f;
        for (int i = 0; i < 10; ++i) {
            const float t = i / 9.f;
            horn = smin(horn, sphere(p, {s * (.45f + t * .35f), 2.85f + std::sin(t * 2.6f) * .35f, .1f - t * .1f}, .14f - t * .11f), .05f);
        }
        take(h, horn, Slot::Accent);
    }
    face(p, h, 3, 2);
    // Glowing eyes over the angry ones.
    for (int s = -1; s <= 1; s += 2)
        take(h, std::max(ellipsoid(p, {s * .27f, 2.2f, .67f}, {.07f, .09f, .05f}), p.y - 2.22f + s * (p.x - s * .27f) * .55f),
             Slot::Glow);
    // Teased hair and a pointed goatee.
    float hair = std::max(closeShell(p, .06f), -faceCut(p));
    for (int i = 0; i < 7; ++i)
        hair = smin(hair, sphere(p, {-.6f + .2f * i, 3.0f + .08f * std::sin(i * 2.f), -.1f}, .22f), .12f);
    take(h, hair, Slot::Hair);
    take(h, capsule2(p, {0, 1.68f, .55f}, {0, 1.42f, .6f}, .1f, .02f), Slot::Hair);
    castGuitar(p, h, Pitchfork);
    castArms(p, h);
}
void marie(V p, Hit &h) { // Captain Marie: tricorn, eye patch, navy coat with gold buttons
    bodyPiece(p, h, 1);
    jacketPiece(1, 1, p, h);
    take(h, std::max(std::max(capsule2(p, {0, .4f, -.05f}, {0, .95f, 0}, .52f, .5f) - .0f, p.z - .05f), .35f - p.y), Slot::Jacket);
    for (int s = -1; s <= 1; s += 2)
        for (int k = 0; k < 3; ++k)
            take(h, sphere(p, {s * .22f, 1.38f - k * .17f, .48f - k * .01f}, .04f), Slot::Gold);
    plainHead(p, h);
    face(p, h, 3, 2);
    // The patch over her right eye, its strap round the head.
    take(h, ellipsoid(p, {-.27f, 2.2f, .7f}, {.12f, .12f, .05f}), Slot::Ink);
    take(h, std::max(std::fabs(ellipsoid(p, headC, headR + V{.015f, .015f, .015f})) - .012f,
                     std::fabs(p.y - 2.3f - (p.x + .27f) * -.5f) - .02f),
         Slot::Ink);
    float hair = hairStyle(1, p);
    hair += .02f * std::sin(p.y * 18);
    take(h, hair, Slot::Hair);
    // The tricorn: a crown, and a brim turned up between its three corners.
    const float crown = std::max(ellipsoid(p, {0, 2.86f, -.03f}, {.7f, .44f, .64f}), 2.6f - p.y);
    const float ang = std::atan2(p.z + .03f, p.x);
    const float r = len(V{p.x, 0, p.z + .03f}) / 1.1f;
    const float lift = .42f * r * r * (.5f - .5f * std::cos(3 * (ang - 1.5708f)));
    const float brim = ellipsoid(p - V{0, lift, 0}, {0, 2.64f, -.03f}, {1.1f, .06f, 1.0f}) * .7f;
    take(h, smin(crown, brim, .06f), Slot::HeadColor);
    take(h, std::max(std::fabs(ellipsoid(p - V{0, lift, 0}, {0, 2.64f, -.03f}, {1.1f, .06f, 1.0f}) * .7f) - .01f, 1.0f - r * 1.1f / 1.1f - .0f) +
                 0.f,
         Slot::Gold);
    take(h, rbox(p, {0, 2.86f, .66f}, {.08f, .08f, .02f}, .02f), Slot::Gold);
    castGuitar(p, h, Ship);
    castArms(p, h);
}
void grizzlo(V p, Hit &h) { // Grizzlo: a big white yeti with a blue face
    const float shag = .012f * (cellNoise(p, 4.5f) - .5f);
    take(h, smin(capsule2(p, {0, .8f, 0}, {0, 1.45f, 0}, .5f, .45f), sphere(p, {0, .95f, -.04f}, .46f), .15f) + shag, Slot::Accent);
    for (int s = -1; s <= 1; s += 2) {
        take(h, capsule2(p, {s * .3f, .7f, 0}, {s * .32f, .2f, .05f}, .22f, .2f) + shag, Slot::Accent);
        take(h, ellipsoid(p, {s * .33f, .1f, .2f}, {.2f, .1f, .26f}), Slot::Accent2);
    }
    take(h, ellipsoid(p, headC + V{0, .02f, 0}, headR + V{.08f, .08f, .06f}) + shag, Slot::Accent);
    // The blue face, inset in the fur.
    take(h, ellipsoid(p, headC + V{0, -.1f, .42f}, {.58f, .5f, .42f}), Slot::Accent2);
    face(p, h, 3, 2, headC + V{0, -.04f, .1f});
    for (int s = -1; s <= 1; s += 2) {
        take(h, capsule2(p, headC + V{s * .5f, .55f, 0}, headC + V{s * .7f, .9f, -.05f}, .09f, .02f), Slot::Guard);
        take(h, std::max(tri(p.x - s * .08f, p.y - 1.96f, -.045f, 0, .045f, 0, 0, -.11f), std::fabs(p.z - .82f) - .025f), Slot::White);
    }
    castGuitar(p, h, IceV);
    Hit arms;
    castArms(p, arms);
    remap(arms, Slot::Sleeve, Slot::Accent);
    remap(arms, Slot::Skin, Slot::Accent2);
    take(h, arms.d - .01f, arms.slot);
}
void zorg(V p, Hit &h) { // Zorg Nebula: a green, three-eyed alien in a silver suit
    bodyPiece(p, h, 0);
    const V hc = headC + V{0, .12f, 0};
    take(h, ellipsoid(p, hc, {.74f, .88f, .7f}), Slot::Skin);
    for (int i = -1; i <= 1; ++i) {
        const V e = hc + V{i * .28f, i ? -.12f : .16f, i ? .62f : .64f};
        take(h, ellipsoid(p, e, {.1f, .12f, .05f}), Slot::Ink);
        take(h, sphere(p, e + V{.03f, .04f, .04f}, .03f), Slot::White);
    }
    V q = p - (hc + V{0, -.42f, .66f});
    q.y = -q.y;
    take(h, arcXY(q, 1.0f, .12f, .028f), Slot::Ink);
    for (int s = -1; s <= 1; s += 2) {
        take(h, capsule(p, hc + V{s * .3f, .75f, 0}, hc + V{s * .5f, 1.15f, .05f}, .025f), Slot::Skin);
        take(h, sphere(p, hc + V{s * .52f, 1.2f, .05f}, .07f), Slot::Glow);
    }
    take(h, rbox(p, {0, 1.3f, .45f}, {.1f, .1f, .03f}, .03f), Slot::Glow);
    castGuitar(p, h, Saucer);
    castArms(p, h);
}

// --- the crowd: toy fans seen from behind, facing the stage ----------------
int fanPose = 0; // 0 arms down, 1 both arms up, 2 one arm up with a light stick
struct FanStyle { int body, hair, hat, prop; };
const FanStyle fanStyles[8] = {{0, 0, 0, 0}, {1, 3, 0, 1}, {0, 6, 0, 0}, {1, 1, 0, 1},
                               {0, 0, 1, 1}, {1, 5, 0, 0}, {0, 7, 0, 1}, {1, 4, 0, 0}};
void fanPiece(V p, Hit &h, int k) {
    const FanStyle f = fanStyles[k];
    bodyPiece(p, h, f.body);
    plainHead(p, h);
    if (f.hat) {
        int slot = Slot::HeadColor;
        const float hat = hatShape(f.hat, p, &slot);
        take(h, hat, slot);
        take(h, std::max(hairStyle(0, p), p.y - 1.95f), Slot::Hair);
    } else
        take(h, hairStyle(f.hair, p), Slot::Hair);
    auto arm = [&](float s, V elbow, V hand) {
        take(h, capsule2(p, {s * .48f, 1.42f, .02f}, elbow, .15f, .13f), Slot::Sleeve);
        take(h, capsule2(p, elbow, hand, .13f, .115f), Slot::Sleeve);
        take(h, sphere(p, hand, .125f), Slot::Skin);
    };
    const float wave = .12f * std::sin(TAU * animT);
    if (fanPose == 0) {
        arm(-1, {-.66f, 1.08f, .02f}, {-.62f, .78f, .1f});
        arm(1, {.66f, 1.08f, .02f}, {.62f, .78f, .1f});
    } else if (fanPose == 1) {
        arm(-1, {-.86f, 1.86f, -.05f}, {-.98f + wave, 2.42f, -.08f});
        arm(1, {.86f, 1.86f, -.05f}, {.98f + wave, 2.42f, -.08f});
    } else {
        arm(-1, {-.66f, 1.08f, .02f}, {-.62f, .78f, .1f});
        const V hand{.92f + wave, 2.46f, -.06f};
        arm(1, {.84f, 1.9f, -.04f}, hand);
        if (f.prop) // a glowing light stick
            take(h, capsule(p, hand + V{-.05f, .08f, 0}, hand + V{-.18f, .62f, 0}, .06f), Slot::Glow);
        else // a phone held up, its light toward the stage
            take(h, rbox(p, hand + V{0, .2f, -.06f}, {.13f, .22f, .03f}, .03f), Slot::Dark);
    }
}
template <int K> void fanK(V p, Hit &h) { fanPiece(p, h, K); }

struct CastMember {
    const char *id;
    void (*piece)(V, Hit &);
    // Colours by slot; zero keeps the default.
    std::vector<std::pair<int, unsigned>> colours;
};
const std::vector<CastMember> &fans() {
    static const std::vector<CastMember> c = {
        {"fan0", fanK<0>, {{Slot::Skin, 0xe8b48f}, {Slot::Hair, 0x2a1c14}, {Slot::Top, 0x2f5f9a}, {Slot::Sleeve, 0x2f5f9a}, {Slot::Pants, 0x22252e}}},
        {"fan1", fanK<1>, {{Slot::Skin, 0xc68c6a}, {Slot::Hair, 0xc8402e}, {Slot::Top, 0x1c1c22}, {Slot::Sleeve, 0x1c1c22}, {Slot::Glow, 0xff4ad0}}},
        {"fan2", fanK<2>, {{Slot::Skin, 0x8a5a40}, {Slot::Hair, 0x141014}, {Slot::Top, 0xd8a43a}, {Slot::Sleeve, 0xd8a43a}}},
        {"fan3", fanK<3>, {{Slot::Skin, 0xf0cdb4}, {Slot::Hair, 0xe8d08a}, {Slot::Top, 0x8a2a3a}, {Slot::Sleeve, 0x8a2a3a}, {Slot::Glow, 0x4ae8ff}}},
        {"fan4", fanK<4>, {{Slot::Skin, 0xd6a88a}, {Slot::Hair, 0x3a2418}, {Slot::Top, 0x3a7a4a}, {Slot::Sleeve, 0x3a7a4a}, {Slot::HeadColor, 0xc8402e}, {Slot::Glow, 0x9aff4a}}},
        {"fan5", fanK<5>, {{Slot::Skin, 0xe5b89d}, {Slot::Hair, 0x4a8ad6}, {Slot::Top, 0xe8e4dc}, {Slot::Sleeve, 0xe8e4dc}}},
        {"fan6", fanK<6>, {{Slot::Skin, 0x9a6b52}, {Slot::Hair, 0x6a3a1c}, {Slot::Top, 0x5a3a8a}, {Slot::Sleeve, 0x5a3a8a}, {Slot::Glow, 0xffd23a}}},
        {"fan7", fanK<7>, {{Slot::Skin, 0xf0c8a8}, {Slot::Hair, 0x1a1a1e}, {Slot::Top, 0xc8462e}, {Slot::Sleeve, 0xc8462e}}},
    };
    return c;
}
const std::vector<CastMember> &cast() {
    static const std::vector<CastMember> c = {
        {"nina", nina, {{Slot::Skin, 0xf0cdb4}, {Slot::Hair, 0xf2eddc}, {Slot::Top, 0x1f1f24}, {Slot::Jacket, 0x3a6b47}, {Slot::Sleeve, 0x3a6b47},
                        {Slot::Pants, 0x26262e}, {Slot::Shoes, 0xe8e6e2}}},
        {"luna", luna, {{Slot::Skin, 0xe5b89d}, {Slot::Hair, 0x7f4fd6}, {Slot::Top, 0x332640}, {Slot::Jacket, 0xdcdce0}, {Slot::Sleeve, 0xdcdce0},
                        {Slot::Pants, 0x1f1f24}, {Slot::Shoes, 0x9a1a24}, {Slot::GuitarBody, 0x9e1c26}}},
        {"bento", bento, {{Slot::Skin, 0x9a6b52}, {Slot::Hair, 0xd9731a}, {Slot::Top, 0xd9d1c2}, {Slot::Pants, 0x2e2e33}, {Slot::Shoes, 0x1a1a1a},
                          {Slot::HeadColor, 0x2b2b30}, {Slot::Accent, 0x2f6fb5}}},
        {"rubi", rubi, {{Slot::Skin, 0xd6a88a}, {Slot::Hair, 0xd8d8e0}, {Slot::Top, 0xa0101e}, {Slot::Pants, 0x241818}, {Slot::Shoes, 0x1a1214},
                        {Slot::GuitarBody, 0xc4c8d0}, {Slot::Accent2, 0xc0182a}}},
        {"viktor", viktor, {{Slot::Skin, 0xf0c8a8}, {Slot::Hair, 0xf0cc5c}, {Slot::Top, 0x1a1a1c}, {Slot::Jacket, 0xd9a441}, {Slot::Sleeve, 0xd9a441},
                            {Slot::Accent2, 0x3a2410}, {Slot::Pants, 0x1c1c22}, {Slot::Shoes, 0xf0f0f0}, {Slot::GuitarBody, 0xf2f2f2}}},
        {"mk77", mk77, {{Slot::Accent, 0xc9ced8}, {Slot::Glow, 0x3cdcff}, {Slot::GuitarBody, 0x3a4250}}},
        {"lived", lived, {{Slot::Skin, 0xc8281e}, {Slot::Hair, 0x141216}, {Slot::Top, 0x141216}, {Slot::Pants, 0x141216}, {Slot::Shoes, 0x141216},
                          {Slot::Accent, 0xe6dcc2}, {Slot::Accent2, 0x8a0f14}, {Slot::Glow, 0xffd23a}, {Slot::GuitarBody, 0x1a1214}}},
        {"marie", marie, {{Slot::Skin, 0xc99070}, {Slot::Hair, 0x2a1a14}, {Slot::Top, 0xf0ead8}, {Slot::Jacket, 0x1d2b57}, {Slot::Sleeve, 0x1d2b57},
                        {Slot::Pants, 0x2b2420}, {Slot::Shoes, 0x2b1a12}, {Slot::HeadColor, 0x2a1a12}, {Slot::GuitarBody, 0xa86f3e}}},
        {"grizzlo", grizzlo, {{Slot::Accent, 0xf2f4f8}, {Slot::Accent2, 0x5f9fd6}, {Slot::Glow, 0xbff0ff}, {Slot::GuitarBody, 0x9adcff}}},
        {"zorg", zorg, {{Slot::Skin, 0x8cd65a}, {Slot::Top, 0xc0c6d0}, {Slot::Sleeve, 0xc0c6d0}, {Slot::Pants, 0xc0c6d0}, {Slot::Shoes, 0x2a2a30}, {Slot::Glow, 0x8cff3c},
                        {Slot::GuitarBody, 0xb8bec8}, {Slot::Lens, 0x7fd0ff}}},
    };
    return c;
}
