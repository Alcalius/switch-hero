// The career venues as toy dioramas, for tools/chibi_bake.cpp (included inside
// its anonymous namespace). Each venue is one scene in the stage's own units:
// the deck's top at y = 0 from z = -6 to 1.3, the crowd's floor at y = -1.5,
// the band where stage.cpp stands them. Baked from the main gameplay camera.

// Slots double as venue materials here; each venue gives them colours.
namespace vm {
constexpr int Wall = Slot::Accent, Floor = Slot::Accent2, Deck = Slot::Top, Trim = Slot::Pants, Prop = Slot::Shoes,
              Prop2 = Slot::HeadColor, Rug = Slot::Sleeve, Neon = Slot::Glow, Neon2 = Slot::Lens, Bulb = Slot::Blush;
}

float roundedSlab(V p, V c, V half, float r) { return rbox(p, c, half, r); }

// The deck every venue shares: a rounded stage front and the crowd's floor.
void deck(V p, Hit &h, float width = 7.f, float floorBack = -1e9f) {
    take(h, rbox(p, {0, -.75f, -2.4f}, {width, .75f, 3.7f}, .12f), vm::Deck);
    take(h, rbox(p, {0, -.06f, 1.27f}, {width - .05f, .05f, .05f}, .04f), vm::Trim); // the lip
    take(h, std::max(p.y + 1.5f, floorBack - p.z), vm::Floor);
}
void amp(V p, Hit &h, V c, float s = 1) {
    take(h, rbox(p, c, V{.55f, .5f, .32f} * s, .1f * s), Slot::Dark);
    take(h, rbox(p, c + V{0, -.05f, .3f} * s, V{.46f, .38f, .04f} * s, .05f * s), Slot::Fretboard);
    take(h, rbox(p, c + V{0, .4f, .3f} * s, V{.4f, .05f, .03f} * s, .02f * s), Slot::Gold);
}
// A bar of lamp cans hanging over the stage; the game's beams start at each can.
void lampBar(V p, Hit &h, float y, float z, int n, float spread) {
    for (int s = -1; s <= 1; s += 2)
        take(h, capsule(p, {-spread - 1.5f, y + s * .15f, z}, {spread + 1.5f, y + s * .15f, z}, .06f), Slot::Metal);
    for (int i = 0; i < n; ++i) {
        const float x = -spread + 2 * spread * i / float(n - 1);
        take(h, capsule2(p, {x, y - .15f, z}, {x, y - .6f, z + .3f}, .16f, .2f), Slot::Dark);
        take(h, std::max(sphere(p, {x, y - .62f, z + .32f}, .19f), -(p.y - (y - .64f))), i % 2 ? vm::Neon : vm::Bulb);
    }
}
std::vector<V> lampBarSpots(float y, float z, int n, float spread) {
    std::vector<V> v;
    for (int i = 0; i < n; ++i)
        v.push_back({-spread + 2 * spread * i / float(n - 1), y - .62f, z + .32f});
    return v;
}
void drumRiser(V p, Hit &h) { take(h, rbox(p, {0, .18f, -4.3f}, {1.6f, .18f, 1.1f}, .1f), vm::Prop2); }

// --- 0: Bento's Garage --------------------------------------------------------
void garage(V p, Hit &h) {
    deck(p, h, 6.5f);
    // Back wall with a rolled-down garage door, side walls, a beam overhead.
    take(h, p.z + 6.3f, vm::Wall);
    take(h, std::max(rbox(p, {0, 2.2f, -6.2f}, {3.6f, 2.2f, .12f}, .06f), -1e9f), vm::Prop2);
    for (int i = 0; i < 9; ++i) // the door's panels
        take(h, rbox(p, {0, .25f + i * .5f, -6.05f}, {3.45f, .2f, .05f}, .06f), vm::Prop2);
    take(h, p.x + 7.5f, vm::Wall);
    take(h, 7.5f - p.x, vm::Wall);
    // Pegboard with tools on the left.
    take(h, rbox(p, {-5.4f, 2.6f, -6.1f}, {1.3f, .9f, .05f}, .03f), Slot::Wood);
    for (int i = 0; i < 4; ++i) {
        const float x = -6.3f + i * .55f;
        take(h, capsule(p, {x, 2.2f, -6.0f}, {x, 3.0f, -6.0f}, .05f), i % 2 ? Slot::Metal : vm::Prop);
        take(h, rbox(p, {x, 3.05f, -5.98f}, {.12f, .1f, .04f}, .03f), Slot::Dark);
    }
    // Shelves with paint cans on the right, a bicycle hanging, a couch.
    for (int k = 0; k < 2; ++k) {
        take(h, rbox(p, {5.3f, 1.6f + k * 1.0f, -5.9f}, {1.2f, .05f, .3f}, .02f), Slot::Wood);
        for (int i = 0; i < 4; ++i)
            take(h, capsule(p, {4.5f + i * .5f, 1.7f + k, -5.85f}, {4.5f + i * .5f, 1.95f + k, -5.85f}, .17f),
                 i % 2 ? vm::Prop : Slot::Metal);
    }
    for (int s = -1; s <= 1; s += 2)
        take(h, torus(V{p.x - (5.4f + s * .5f), p.z + 6.0f, p.y - 3.6f}, {0, 0, 0}, .38f, .04f), Slot::Dark);
    take(h, capsule(p, {4.9f, 3.6f, -6.0f}, {5.9f, 3.6f, -6.0f}, .05f), vm::Prop);
    take(h, rbox(p, {5.4f, .45f, -3.2f}, {.8f, .45f, 1.5f}, .25f), vm::Rug);   // couch seat
    take(h, rbox(p, {6.0f, .95f, -3.2f}, {.25f, .5f, 1.5f}, .22f), vm::Rug);  // its back
    // A rug under the drums, a lamp, a hanging bulb, two little amps and the cord.
    take(h, std::max(len(V{(p.x) * .8f, 0, p.z + 4.2f}) - 1.9f, std::fabs(p.y - .01f) - .02f), Slot::Wood);
    drumRiser(p, h);
    take(h, capsule(p, {-1.6f, 6.5f, -3.0f}, {-1.6f, 4.1f, -3.0f}, .02f), Slot::Dark);
    take(h, sphere(p, {-1.6f, 3.95f, -3.0f}, .17f), vm::Bulb);
    take(h, capsule(p, {1.8f, 6.5f, -3.4f}, {1.8f, 4.3f, -3.4f}, .02f), Slot::Dark);
    take(h, sphere(p, {1.8f, 4.15f, -3.4f}, .17f), vm::Bulb);
    amp(p, h, {3.6f, .5f, -3.4f});
    amp(p, h, {-3.4f, .5f, -3.6f}, .85f);
    take(h, capsule(p, {3.0f, .03f, -3.0f}, {-.5f, .03f, -1.2f}, .03f), vm::Neon2);
    take(h, rbox(p, {-6.3f, .55f, -4.6f}, {.5f, .55f, .5f}, .08f), Slot::Wood); // a toolbox crate
}

// --- 3: Neon Club ---------------------------------------------------------------
void club(V p, Hit &h) {
    deck(p, h, 6.f);
    take(h, p.z + 6.3f, vm::Wall);
    take(h, p.x + 8.f, vm::Wall);
    take(h, 8.f - p.x, vm::Wall);
    // Neon on the back wall: a lightning bolt and a guitar's outline.
    const V bolt[5] = {{-4.2f, 3.9f, -6.15f}, {-4.9f, 2.8f, -6.15f}, {-4.3f, 2.8f, -6.15f}, {-4.9f, 1.4f, -6.15f}, {-3.7f, 3.1f, -6.15f}};
    for (int i = 0; i < 4; ++i)
        take(h, capsule(p, bolt[i], bolt[i + 1], .07f), vm::Neon);
    {
        V q = p - V{4.3f, 2.4f, -6.15f};
        const float body = std::fabs(smin(std::hypot(q.x + .2f, q.y + .3f) - .7f, std::hypot(q.x - .25f, q.y - .35f) - .5f, .2f));
        take(h, std::max(body - .06f, std::fabs(q.z) - .06f), vm::Neon2);
        take(h, capsule(p, {4.6f, 2.8f, -6.15f}, {5.5f, 4.0f, -6.15f}, .06f), vm::Neon2);
        // "LIVE" in a box of tubes in the middle.
        const V c{0, 3.4f, -6.15f};
        take(h, std::max(std::fabs(rbox(p, c, {1.3f, .45f, .05f}, .2f)) - .045f, std::fabs(p.z - c.z) - .05f), vm::Neon);
    }
    // A truss across the top with lamp cans pointing down at the stage.
    for (int s = -1; s <= 1; s += 2)
        take(h, capsule(p, {-6.5f, 4.6f + s * .15f, -2.6f}, {6.5f, 4.6f + s * .15f, -2.6f}, .06f), Slot::Metal);
    for (int i = 0; i < 6; ++i) {
        const float x = -5.f + i * 2.f;
        take(h, capsule2(p, {x, 4.45f, -2.6f}, {x, 4.0f, -2.3f}, .16f, .2f), Slot::Dark);
        take(h, std::max(sphere(p, {x, 3.98f, -2.28f}, .19f), -(p.y - 3.96f)), i % 2 ? vm::Neon : vm::Neon2);
    }
    // An LED strip along the stage lip, the bar on the left, velvet rope in front.
    take(h, rbox(p, {0, -.2f, 1.33f}, {5.9f, .04f, .03f}, .02f), vm::Neon);
    take(h, rbox(p, {-7.2f, .6f, -1.0f}, {.6f, .6f, 3.0f}, .1f), Slot::Wood);
    for (int i = 0; i < 6; ++i)
        take(h, capsule2(p, {-7.3f, 1.25f, -3.f + i * .9f}, {-7.3f, 1.65f, -3.f + i * .9f}, .1f, .05f), i % 3 ? vm::Prop : vm::Prop2);
    for (int i = 0; i < 4; ++i) {
        const float x = -4.5f + i * 3.f;
        take(h, capsule(p, {x, -1.5f, 2.4f}, {x, -.6f, 2.4f}, .06f), Slot::Gold);
        take(h, sphere(p, {x, -.55f, 2.4f}, .1f), Slot::Gold);
        if (i < 3)
            take(h, capsule(p, {x, -.7f, 2.4f}, {x + 3.f, -.7f, 2.4f}, .05f), vm::Rug);
    }
    drumRiser(p, h);
    amp(p, h, {3.8f, .5f, -3.6f});
    amp(p, h, {-3.8f, .5f, -3.6f});
}

// --- 7: Legends Stadium -------------------------------------------------------------
void stadium(V p, Hit &h) {
    deck(p, h, 9.f);
    // A giant screen behind the band, framed in truss, on a dark structure.
    take(h, rbox(p, {0, 3.2f, -7.2f}, {7.f, 3.2f, .4f}, .2f), Slot::Dark);
    take(h, rbox(p, {0, 2.9f, -6.75f}, {5.4f, 2.f, .05f}, .05f), vm::Neon2);
    for (int i = 0; i < 7; ++i) // light bars across the screen
        take(h, rbox(p, {-4.5f + i * 1.5f, 2.9f, -6.68f}, {.08f, 1.8f, .03f}, .03f), vm::Neon);
    for (int s = -1; s <= 1; s += 2) {
        // Truss towers with banks of lights, speakers hanging beside them.
        for (int k = 0; k < 2; ++k)
            for (int j = 0; j < 2; ++j)
                take(h, capsule(p, {s * (7.6f + k * .6f), 0, -5.2f + j * .6f}, {s * (7.6f + k * .6f), 9.f, -5.2f + j * .6f}, .07f), Slot::Metal);
        for (int i = 0; i < 6; ++i)
            take(h, capsule(p, {s * 7.6f, i * 1.4f + .8f, -5.2f}, {s * 8.2f, i * 1.4f + 1.5f, -4.6f}, .04f), Slot::Metal);
        for (int i = 0; i < 4; ++i)
            take(h, sphere(p, {s * 7.9f, 1.4f + i * 1.1f, -4.45f}, .26f), vm::Neon);
        for (int i = 0; i < 4; ++i)
            take(h, rbox(p, {s * 6.4f, 4.8f - i * .7f, -4.4f + i * .12f}, {.65f, .32f, .45f}, .1f), Slot::Dark);
        // Pyro cans along the stage front, a ramp out into the crowd.
        for (int i = 0; i < 3; ++i)
            take(h, capsule(p, {s * (2.f + i * 2.4f), 0, 1.0f}, {s * (2.f + i * 2.4f), .25f, 1.0f}, .18f), Slot::Dark);
    }
    take(h, rbox(p, {0, -.75f, 2.8f}, {1.4f, .75f, 1.6f}, .12f), vm::Deck);
    take(h, rbox(p, {0, 5.6f, -4.6f}, {8.2f, .2f, .25f}, .08f), Slot::Metal); // the top truss
    for (int i = 0; i < 9; ++i)
        take(h, sphere(p, {-6.f + i * 1.5f, 5.3f, -4.3f}, .2f), i % 2 ? vm::Neon : vm::Bulb);
    take(h, rbox(p, {0, .3f, -4.3f}, {2.f, .3f, 1.3f}, .12f), vm::Prop2); // a taller riser
    // The stands rising behind on both sides, dotted with phone lights.
    for (int s = -1; s <= 1; s += 2) {
        const float sx = std::fabs(p.x) - 10.f;
        float stands = std::max(std::max(-sx, p.z + 14.f > 0 ? -(p.z + 14.f) : 1.f), p.y - (sx * .55f + 1.f));
        stands = std::max(stands, -(p.y + 1.5f));
        if (p.x * s > 0) {
            take(h, stands, vm::Prop2);
            const float row = std::floor((p.y + 1.5f) / .45f), col = std::floor(p.z / .5f);
            const float lx = std::fmod(std::fabs(p.z), .5f) - .25f, ly = std::fmod(p.y + 1.5f, .45f) - .22f;
            if (std::fmod(std::fabs(row * 7 + col * 13), 5.f) < 1.f)
                take(h, std::max(stands - .02f, std::hypot(lx, ly) - .06f), vm::Bulb);
        }
    }
}


// --- 1: The Loud Tavern ---------------------------------------------------------
void tavern(V p, Hit &h) {
    deck(p, h, 6.f);
    take(h, p.z + 6.3f, vm::Wall);
    take(h, p.x + 7.6f, vm::Wall);
    take(h, 7.6f - p.x, vm::Wall);
    for (int i = 0; i < 14; ++i) // wood panelling battens
        take(h, rbox(p, {-6.5f + i * 1.0f, 1.2f, -6.2f}, {.06f, 1.2f, .05f}, .03f), Slot::Wood);
    take(h, rbox(p, {0, 2.45f, -6.18f}, {7.f, .06f, .06f}, .03f), Slot::Wood);
    // A dartboard, two framed pictures, a chalkboard, an OPEN sign.
    take(h, std::max(std::hypot(p.x + 4.6f, p.y - 3.3f) - .45f, std::fabs(p.z + 6.15f) - .06f), Slot::Dark);
    take(h, std::max(std::hypot(p.x + 4.6f, p.y - 3.3f) - .3f, std::fabs(p.z + 6.1f) - .05f), vm::Prop);
    take(h, std::max(std::hypot(p.x + 4.6f, p.y - 3.3f) - .1f, std::fabs(p.z + 6.07f) - .05f), Slot::Gold);
    for (int i = 0; i < 2; ++i) {
        take(h, rbox(p, {-2.4f + i * 4.8f, 3.4f, -6.15f}, {.5f, .38f, .05f}, .03f), Slot::Gold);
        take(h, rbox(p, {-2.4f + i * 4.8f, 3.4f, -6.1f}, {.4f, .28f, .04f}, .02f), i ? vm::Rug : vm::Prop2);
    }
    take(h, rbox(p, {4.7f, 3.2f, -6.15f}, {.8f, .6f, .05f}, .04f), Slot::Dark);
    take(h, std::max(std::fabs(rbox(p, {0, 3.6f, -6.15f}, {.8f, .3f, .04f}, .15f)) - .04f, std::fabs(p.z + 6.15f) - .05f), vm::Neon);
    // String lights sagging across, barrels at the sides, a bar with stools.
    for (int i = 0; i <= 16; ++i) {
        const float t = i / 16.f, x = -6.5f + 13 * t;
        take(h, sphere(p, {x, 4.3f - .5f * std::sin(t * 3.14159f), -3.5f}, .09f), vm::Bulb);
    }
    take(h, capsule(p, {-6.5f, 4.3f, -3.5f}, {0, 3.8f, -3.5f}, .015f), Slot::Dark);
    take(h, capsule(p, {0, 3.8f, -3.5f}, {6.5f, 4.3f, -3.5f}, .015f), Slot::Dark);
    for (int i = 0; i < 2; ++i)
        for (int s = -1; s <= 1; s += 2) {
            const V c{s * (6.2f - i * .1f), .5f + i * 1.0f, -5.f + i * .2f};
            take(h, std::max(len(V{p.x - c.x, 0, p.z - c.z}) - .5f - .08f * std::cos((p.y - c.y) * 3), std::fabs(p.y - c.y) - .5f), vm::Prop2);
            take(h, std::max(std::fabs(len(V{p.x - c.x, 0, p.z - c.z}) - .56f) - .03f, std::fabs(std::fabs(p.y - c.y) - .3f) - .04f), Slot::Metal);
        }
    take(h, rbox(p, {7.0f, .55f, -1.0f}, {.5f, .55f, 2.8f}, .1f), Slot::Wood);
    drumRiser(p, h);
    amp(p, h, {3.6f, .5f, -3.8f});
    amp(p, h, {-3.6f, .5f, -3.8f});
}

// --- 2: Campus Block Party ------------------------------------------------------------
void campus(V p, Hit &h) {
    deck(p, h, 6.f);
    // A brick building behind with lit windows, trees, pennants, a juice stand.
    take(h, rbox(p, {0, 4.f, -9.f}, {12.f, 6.f, 1.f}, .1f), vm::Wall);
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 9; ++c) {
            const V w{-8.f + c * 2.f, 1.4f + r * 2.0f, -7.95f};
            take(h, rbox(p, w, {.55f, .65f, .06f}, .05f), ((r * 5 + c * 3) % 4) ? vm::Bulb : Slot::Dark);
            take(h, rbox(p, w + V{0, -.72f, .05f}, {.65f, .07f, .1f}, .03f), vm::Prop2);
        }
    for (int s = -1; s <= 1; s += 2) {
        const V t{s * 7.5f, 0, -4.5f};
        take(h, capsule(p, t, t + V{0, 2.2f, 0}, .18f), Slot::Wood);
        float crown = sphere(p, t + V{0, 3.0f, 0}, 1.1f);
        crown = smin(crown, sphere(p, t + V{s * -.6f, 2.6f, .4f}, .8f), .3f);
        take(h, smin(crown, sphere(p, t + V{s * .5f, 3.6f, -.3f}, .7f), .3f), vm::Rug);
    }
    lampBar(p, h, 4.9f, -3.2f, 5, 4.f);
    for (int i = 0; i < 12; ++i) { // pennants on a line
        const float x = -6.f + i * 1.1f, y = 4.4f - .35f * std::sin((x + 6.f) / 12.f * 3.14159f);
        take(h, std::max(tri(p.x - x, p.y - y, -.25f, 0, .25f, 0, 0, -.55f) - .02f, std::fabs(p.z + 3.f) - .02f),
             i % 3 == 0 ? vm::Prop : i % 3 == 1 ? vm::Neon2 : Slot::Gold);
    }
    take(h, rbox(p, {-6.6f, .5f, -1.5f}, {.9f, .5f, .5f}, .06f), Slot::White);
    take(h, capsule(p, {-6.6f, 1.f, -1.5f}, {-6.6f, 2.4f, -1.5f}, .04f), Slot::Metal);
    take(h, std::max(sphere(p, {-6.6f, 1.9f, -1.5f}, 1.1f), -(p.y - 2.3f) + 0.f) + 0.f, vm::Prop);
    for (int i = 0; i < 4; ++i)
        take(h, capsule(p, {-7.2f + i * .4f, 1.0f, -1.3f}, {-7.2f + i * .4f, 1.25f, -1.3f}, .1f), i % 2 ? Slot::Gold : vm::Prop);
    drumRiser(p, h);
    amp(p, h, {3.6f, .5f, -3.6f});
    amp(p, h, {-3.6f, .5f, -3.6f});
}

// --- 4: The Underground -------------------------------------------------------------
void underground(V p, Hit &h) {
    deck(p, h, 6.f);
    // A brick vault: an arched ceiling over the stage, pipes, sprayed tags, bare bulbs.
    const float vault = -(len(V{p.x, (p.y - 1.f) * 1.4f, 0}) - 8.f);
    take(h, std::max(vault, -(p.z + 8.f)) + 0.f, vm::Wall);
    take(h, p.z + 6.3f, vm::Wall);
    for (int k = 0; k < 3; ++k)
        take(h, capsule(p, {-7.f, 4.3f + k * .25f, -5.8f + k * .2f}, {7.f, 4.3f + k * .25f, -5.8f + k * .2f}, .09f - k * .015f), Slot::Metal);
    const V tags[5] = {{-4.6f, 2.4f, -6.2f}, {-2.6f, 3.4f, -6.2f}, {3.f, 2.6f, -6.2f}, {4.9f, 3.5f, -6.2f}, {.5f, 3.8f, -6.2f}};
    const int tagSlot[5] = {vm::Prop, vm::Neon2, Slot::Gold, vm::Rug, vm::Prop};
    for (int i = 0; i < 5; ++i)
        take(h, std::max(ellipsoid(p, tags[i], {.8f, .45f, .12f}) + .02f * std::sin(p.x * 12 + i), std::fabs(p.z + 6.2f) - .04f), tagSlot[i]);
    for (int i = 0; i < 3; ++i) {
        const float x = -3.f + i * 3.f;
        take(h, capsule(p, {x, 5.5f, -3.0f}, {x, 3.9f, -3.0f}, .02f), Slot::Dark);
        take(h, sphere(p, {x, 3.75f, -3.0f}, .16f), vm::Bulb);
    }
    take(h, rbox(p, {5.8f, 4.0f, -6.15f}, {.5f, .22f, .05f}, .05f), vm::Neon); // EXIT
    drumRiser(p, h);
    amp(p, h, {3.6f, .5f, -3.8f});
    amp(p, h, {-3.6f, .5f, -3.8f});
    amp(p, h, {-4.8f, .5f, -3.4f}, .8f);
}

// --- 5: Sunset Festival ------------------------------------------------------------------
void festival(V p, Hit &h) {
    deck(p, h, 8.f);
    // An arched truss roof over the stage, banners, hills and the sun going down.
    for (int s = -1; s <= 1; s += 2)
        take(h, capsule(p, {s * 7.5f, 0, -5.f}, {s * 7.5f, 5.f, -5.f}, .12f), Slot::Metal);
    take(h, std::max(std::fabs(len(V{p.x * .8f, p.y - .5f, 0}) - 6.4f) - .12f, std::fabs(p.z + 5.f) - .12f), Slot::Metal);
    take(h, std::max(std::max(std::fabs(len(V{p.x * .8f, p.y - .5f, 0}) - 6.3f) - .06f, -p.y + 3.f), std::fabs(p.z + 4.8f + .0f) - 1.4f) + .0f,
         vm::Wall);
    for (int s = -1; s <= 1; s += 2)
        for (int i = 0; i < 3; ++i)
            take(h, std::max(tri(p.x - s * (5.6f - i * .4f), p.y - (4.2f - i * 1.1f), -.3f, .4f, .3f, .4f, 0, -.5f), std::fabs(p.z + 4.9f) - .03f),
                 i % 2 ? vm::Prop : Slot::Gold);
    lampBar(p, h, 4.9f, -4.4f, 5, 4.4f);
    take(h, sphere(p, {-1.f, 1.4f, -40.f}, 3.4f), vm::Bulb);                      // the sun
    take(h, std::max(sphere(p, {-14.f, -14.f, -32.f}, 18.f), -1e9f), vm::Rug);     // hills
    take(h, std::max(sphere(p, {12.f, -16.f, -30.f}, 19.f), -1e9f), vm::Prop2);
    for (int s = -1; s <= 1; s += 2) // speaker stacks on the wings
        for (int i = 0; i < 3; ++i)
            take(h, rbox(p, {s * 6.6f, .5f + i * .95f, -3.5f}, {.6f, .45f, .5f}, .08f), Slot::Dark);
    drumRiser(p, h);
}

// --- 6: Metropolis Arena ----------------------------------------------------------------
void arena(V p, Hit &h) {
    deck(p, h, 8.f);
    take(h, rbox(p, {0, 3.f, -7.f}, {7.5f, 3.f, .3f}, .15f), Slot::Dark);
    for (int s = -1; s <= 1; s += 2) {
        take(h, rbox(p, {s * 4.4f, 3.1f, -6.6f}, {2.4f, 1.5f, .06f}, .06f), vm::Neon2); // the big screens
        take(h, rbox(p, {s * 4.4f, 3.1f, -6.52f}, {2.1f, 1.25f, .03f}, .03f), vm::Neon);
        // Seats rising behind, a ring of lights over everything.
        const float sx = std::fabs(p.x) - 9.f;
        if (p.x * s > 0) {
            float tier = std::max(std::max(-sx, p.y - (sx * .6f + .5f)), -(p.y + 1.5f));
            take(h, tier, vm::Prop2);
            const float lx = std::fmod(std::fabs(p.z) + 10.f, .45f) - .22f, ly = std::fmod(p.y + 1.5f, .4f) - .2f;
            if (std::fmod(std::fabs(std::floor(p.z / .45f) * 7 + std::floor((p.y + 1.5f) / .4f) * 11), 4.f) < 1.f)
                take(h, std::max(tier - .02f, std::hypot(lx, ly) - .05f), vm::Bulb);
        }
    }
    take(h, std::max(std::fabs(len(V{p.x, 0, p.z + 2.f}) - 8.f) - .15f, std::fabs(p.y - 6.f) - .15f), Slot::Metal);
    for (int i = 0; i < 10; ++i) {
        const float a = 3.14159f * (.1f + .08f * i);
        take(h, sphere(p, {std::cos(a) * 7.8f, 5.75f, -2.f - std::sin(a) * 7.8f}, .22f), i % 2 ? vm::Neon : vm::Bulb);
    }
    take(h, rbox(p, {0, .3f, -4.3f}, {2.f, .3f, 1.2f}, .12f), vm::Prop2);
    amp(p, h, {3.8f, .5f, -3.8f});
    amp(p, h, {-3.8f, .5f, -3.8f});
}

// --- 8: The Inferno ------------------------------------------------------------------
void inferno(V p, Hit &h) {
    deck(p, h, 6.5f);
    // A cavern of dark red rock, lava running at the sides, fire bowls, stalactites.
    float rock = -(ellipsoid(p, {0, 1.5f, -2.f}, {9.f, 6.f, 6.5f}));
    rock += .25f * std::sin(p.x * 1.3f) * std::sin(p.y * 1.7f + p.z) ;
    take(h, std::max(std::max(rock, -(p.y + 1.6f)), p.z - 2.5f), vm::Wall);
    for (int i = 0; i < 9; ++i) {
        const float x = -6.f + i * 1.5f, z = -5.5f + (i % 3) * .8f;
        take(h, capsule2(p, {x, 7.f, z}, {x + .2f, 4.6f + (i % 2) * .5f, z}, .45f, .04f), vm::Prop2);
    }
    for (int s = -1; s <= 1; s += 2) {
        take(h, rbox(p, {s * 7.6f, -1.45f, -1.f}, {.9f, .05f, 5.f}, .05f), vm::Neon);           // lava
        take(h, capsule2(p, {s * 5.6f, 0, .4f}, {s * 5.6f, .9f, .4f}, .12f, .3f), Slot::Dark);   // a fire bowl
        take(h, sphere(p, {s * 5.6f, 1.05f, .4f}, .3f), vm::Bulb);
        take(h, capsule2(p, {s * 5.4f, 0, -5.5f}, {s * 5.4f, 3.2f, -5.5f}, .5f, .35f), vm::Prop2); // bone-pale pillars
        take(h, sphere(p, {s * 5.4f, 3.4f, -5.5f}, .5f), Slot::Guard);
    }
    take(h, std::max(std::hypot(p.x, p.y - 3.4f) - 1.1f, std::fabs(p.z + 6.6f) - .1f) + .0f, vm::Neon); // a glowing ring on the back rock
    take(h, std::max(std::hypot(p.x, p.y - 3.4f) - .85f, std::fabs(p.z + 6.5f) - .12f), Slot::Dark);
    drumRiser(p, h);
}

// --- 9: Harbour Barge ----------------------------------------------------------------
void barge(V p, Hit &h) {
    // The stage is the barge: a hull in the water, containers and cranes behind.
    take(h, rbox(p, {0, -.75f, -2.4f}, {7.f, .75f, 4.f}, .3f), Slot::Wood);
    take(h, rbox(p, {0, -.9f, -2.4f}, {7.2f, .5f, 4.2f}, .3f), vm::Prop2);
    take(h, p.y + 1.2f, vm::Floor); // the water
    for (int i = 0; i < 4; ++i) {
        const float x = -5.2f + i * 3.4f;
        take(h, rbox(p, {x, 1.0f, -6.8f}, {1.5f, 1.f, .7f}, .06f), i % 3 == 0 ? vm::Prop : i % 3 == 1 ? vm::Rug : Slot::Gold);
        if (i % 2)
            take(h, rbox(p, {x - .5f, 3.0f, -6.8f}, {1.5f, 1.f, .7f}, .06f), i == 1 ? Slot::Gold : vm::Prop);
    }
    for (int s = -1; s <= 1; s += 2) {
        const float x = s * 8.5f;
        take(h, capsule(p, {x, -1.2f, -9.f}, {x, 7.f, -9.f}, .2f), Slot::Gold);
        take(h, capsule(p, {x, 6.8f, -9.f}, {x - s * 5.f, 6.8f, -7.f}, .15f), Slot::Gold);
        take(h, capsule(p, {x - s * 4.6f, 6.8f, -7.2f}, {x - s * 4.6f, 4.6f, -7.2f}, .02f), Slot::Dark);
        take(h, sphere(p, {x, 7.2f, -9.f}, .18f), vm::Neon);
        take(h, std::max(torus(V{p.x - s * 6.4f, p.z - .9f, p.y - .6f}, {0, 0, 0}, .35f, .1f), -1e9f), vm::Prop); // a life ring on the rail
    }
    for (int i = 0; i < 6; ++i) // fairy lights on a line between the cranes
        take(h, sphere(p, {-6.f + i * 2.4f, 5.4f - .6f * std::sin(i / 5.f * 3.14159f), -7.5f}, .12f), vm::Bulb);
    drumRiser(p, h);
    amp(p, h, {3.6f, .5f, -3.6f});
    amp(p, h, {-3.6f, .5f, -3.6f});
}

// --- 10: Glacier Festival --------------------------------------------------------------
void glacier(V p, Hit &h) {
    deck(p, h, 7.f);
    // Walls and spikes of ice, snow drifts, an aurora across the sky.
    for (int i = 0; i < 11; ++i) {
        const float x = -10.f + i * 2.f, ht = 3.f + 2.5f * std::fabs(std::sin(i * 1.7f));
        take(h, capsule2(p, {x, -1.5f, -8.f - (i % 2)}, {x + .3f, ht, -8.f - (i % 2)}, 1.2f, .1f), vm::Wall);
    }
    for (int s = -1; s <= 1; s += 2)
        for (int i = 0; i < 3; ++i)
            take(h, capsule2(p, {s * (6.6f - i * .3f), 0, -4.f + i * 1.2f}, {s * (6.8f - i * .3f), 1.6f + i * .4f, -4.2f + i * 1.2f}, .45f, .05f),
                 vm::Prop2);
    take(h, std::max(sphere(p, {-7.f, -2.f, 1.f}, 2.6f), -1e9f), Slot::White);
    take(h, std::max(sphere(p, {7.5f, -2.2f, .5f}, 2.6f), -1e9f), Slot::White);
    lampBar(p, h, 4.9f, -3.4f, 5, 4.4f);
    for (int k = 0; k < 3; ++k) // aurora ribbons
        for (int i = 0; i < 14; ++i) {
            const float x = -14.f + i * 2.f, y = 9.f + k * 1.2f + std::sin(i * .7f + k) * .8f;
            take(h, capsule(p, {x, y, -18.f - k}, {x + 2.f, y + std::sin(i * .7f + k + .7f) * .8f - std::sin(i * .7f + k) * .8f, -18.f - k}, .25f),
                 k == 1 ? vm::Neon2 : vm::Neon);
        }
    drumRiser(p, h);
}

// --- 11: Orbital Arena ---------------------------------------------------------------
void orbital(V p, Hit &h) {
    deck(p, h, 7.f, -6.7f);
    // Station panels, a huge window onto the Earth, glowing trim, a dish.
    const float wall = p.z + 6.6f;
    const float window = std::max(std::fabs(p.x) - 5.5f, std::fabs(p.y - 3.f) - 2.4f);
    take(h, std::max(std::max(wall, -(p.z + 7.2f)), -window), vm::Wall);
    take(h, std::max(std::fabs(p.z + 6.6f) - .1f, std::fabs(window) - .12f), vm::Neon);
    take(h, sphere(p, {3.f, -16.f, -34.f}, 20.f), vm::Neon2);                 // the Earth
    lampBar(p, h, 5.0f, -3.4f, 6, 5.f);
    for (int s = -1; s <= 1; s += 2) {
        take(h, std::max(7.6f - s * p.x, -(p.z + 6.7f)), vm::Wall);
        for (int i = 0; i < 3; ++i)
            take(h, rbox(p, {s * 7.5f, 1.f + i * 1.4f, -3.5f}, {.1f, .5f, 1.4f}, .05f), i == 1 ? vm::Neon : vm::Prop2);
    }
    take(h, std::max(sphere(p, {-6.5f, 4.6f, -6.f}, 1.f), p.z + 5.9f), Slot::Metal); // a dish
    take(h, capsule(p, {-6.5f, 4.6f, -5.5f}, {-6.5f, 4.6f, -4.8f}, .05f), Slot::Metal);
    drumRiser(p, h);
    amp(p, h, {3.8f, .5f, -3.8f});
    amp(p, h, {-3.8f, .5f, -3.8f});
}

struct VenueScene {
    int id;
    const char *name;
    void (*piece)(V, Hit &);
    std::vector<std::pair<int, unsigned>> colours;
    unsigned sky, skyLow; // what rays that miss everything see, top and bottom
    float ambient;        // how lit the room is outside the stage lights
    float riser;          // the drum riser's top, where Bento sits
    bool stars = false;
};
const std::vector<VenueScene> &venueScenes() {
    static const std::vector<VenueScene> v = {
        {0, "garage", garage, {{vm::Wall, 0xb9a88e}, {vm::Floor, 0x6d6a66}, {vm::Deck, 0x8a8782}, {vm::Trim, 0x5c5954}, {vm::Prop, 0xc8462e},
                               {vm::Prop2, 0xd8d2c4}, {vm::Rug, 0x5b7a6a}, {vm::Bulb, 0xffd28a}, {vm::Neon2, 0xff8a1a}},
         0x141016, 0x141016, .52f, .36f},
        {1, "tavern", tavern, {{vm::Wall, 0x6e4a32}, {vm::Floor, 0x3a281c}, {vm::Deck, 0x7a5434}, {vm::Trim, 0x4a3220}, {vm::Prop, 0xc8462e},
                               {vm::Prop2, 0x8a5a32}, {vm::Rug, 0x3c6a8a}, {vm::Bulb, 0xffcc80}, {vm::Neon, 0xff3a3a}},
         0x120c0a, 0x120c0a, .45f, .36f},
        {2, "campus", campus, {{vm::Wall, 0x9a4a3a}, {vm::Floor, 0x4a4a42}, {vm::Deck, 0x4a4650}, {vm::Trim, 0x2a2830}, {vm::Prop, 0xe8453c},
                               {vm::Prop2, 0xd8d2c4}, {vm::Rug, 0x4a8a4a}, {vm::Bulb, 0xffd88a}, {vm::Neon2, 0x2bb5a8}},
         0x1a2450, 0x6a4a6a, .5f, .36f},
        {3, "club", club, {{vm::Wall, 0x2a1d3e}, {vm::Floor, 0x1c1626}, {vm::Deck, 0x2f2838}, {vm::Trim, 0x15121c}, {vm::Prop, 0x3c8a5a},
                           {vm::Prop2, 0x8a2a3a}, {vm::Rug, 0xa01830}, {vm::Neon, 0xff3ab0}, {vm::Neon2, 0x3ae0ff}},
         0x0c0912, 0x0c0912, .4f, .36f},
        {4, "underground", underground, {{vm::Wall, 0x7a3a2a}, {vm::Floor, 0x241a18}, {vm::Deck, 0x3a3030}, {vm::Trim, 0x201818}, {vm::Prop, 0xe84a8a},
                                         {vm::Prop2, 0x5a2a20}, {vm::Rug, 0x8ae04a}, {vm::Bulb, 0xffc070}, {vm::Neon, 0x3aff7a}, {vm::Neon2, 0x3ac8ff}},
         0x0a0808, 0x0a0808, .36f, .36f},
        {5, "festival", festival, {{vm::Wall, 0xe8a03a}, {vm::Floor, 0x5a3a3a}, {vm::Deck, 0x5a4a52}, {vm::Trim, 0x3a2e36}, {vm::Prop, 0xe8453c},
                                   {vm::Prop2, 0x4a2a4a}, {vm::Rug, 0x5a2a5a}, {vm::Bulb, 0xffb04a}},
         0x3a2a6a, 0xff8a5a, .55f, .36f},
        {6, "arena", arena, {{vm::Wall, 0x1a1a24}, {vm::Floor, 0x141218}, {vm::Deck, 0x26242e}, {vm::Trim, 0x15141a}, {vm::Prop2, 0x22202a},
                             {vm::Neon, 0xff5ad8}, {vm::Neon2, 0x2a38a8}, {vm::Bulb, 0xffd08a}},
         0x07060c, 0x07060c, .34f, .6f},
        {7, "stadium", stadium, {{vm::Wall, 0x1a1a24}, {vm::Floor, 0x141218}, {vm::Deck, 0x24222c}, {vm::Trim, 0x15141a}, {vm::Prop2, 0x23212b},
                                 {vm::Neon, 0xfff1c8}, {vm::Neon2, 0x2a44c8}, {vm::Bulb, 0xffb84a}},
         0x070b24, 0x101838, .34f, .6f},
        {8, "inferno", inferno, {{vm::Wall, 0x5a1a14}, {vm::Floor, 0x1a0a08}, {vm::Deck, 0x2a1414}, {vm::Trim, 0x140808}, {vm::Prop2, 0x4a1410},
                                 {vm::Neon, 0xff5a14}, {vm::Bulb, 0xffaa3a}},
         0x0a0202, 0x0a0202, .4f, .36f},
        {9, "barge", barge, {{vm::Floor, 0x10283a}, {vm::Prop, 0xc8462e}, {vm::Prop2, 0x2a2a30}, {vm::Rug, 0x2a7a9a}, {vm::Bulb, 0xffd08a},
                             {vm::Neon, 0xff4a4a}},
         0x081028, 0x182848, .4f, .36f},
        {10, "glacier", glacier, {{vm::Wall, 0x6aa0c0}, {vm::Floor, 0x3a5a78}, {vm::Deck, 0x4a6a88}, {vm::Trim, 0x2a4a68}, {vm::Prop2, 0x9ad0e8},
                                  {vm::Neon, 0x5affa0}, {vm::Neon2, 0x8a5aff}},
         0x050a1c, 0x14244a, .34f, .36f},
        {11, "orbital", orbital, {{vm::Wall, 0x3a3e4a}, {vm::Floor, 0x1a1c24}, {vm::Deck, 0x4a4e5a}, {vm::Trim, 0x22242c}, {vm::Prop2, 0x2a2c36},
                                  {vm::Neon, 0xa05aff}, {vm::Neon2, 0x2a6ad8}},
         0x020208, 0x020208, .4f, .36f, true},
        {12, "quickplay", club, {{vm::Wall, 0x2a1a14}, {vm::Floor, 0x1a1210}, {vm::Deck, 0x34282a}, {vm::Trim, 0x1a1210}, {vm::Prop, 0x3c8a5a},
                                 {vm::Prop2, 0x8a5a2a}, {vm::Rug, 0x2a6a8a}, {vm::Neon, 0xff9a2a}, {vm::Neon2, 0x2ae0c8}},
         0x0c0808, 0x0c0808, .4f, .36f},
    };
    return v;
}

// Where each venue's lamps hang, for the game's light beams: they must match the bake.
std::vector<V> venueLamps(int id) {
    switch (id) {
    case 0: return {{-1.6f, 3.95f, -3.f}, {1.8f, 4.15f, -3.4f}};
    case 1: return {{-4.f, 4.02f, -3.5f}, {0, 3.8f, -3.5f}, {4.f, 4.02f, -3.5f}};
    case 2: return lampBarSpots(4.9f, -3.2f, 5, 4.f);
    case 3: case 12: {
        std::vector<V> v;
        for (int i = 0; i < 6; ++i)
            v.push_back({-5.f + i * 2.f, 3.98f, -2.28f});
        return v;
    }
    case 4: return {{-3.f, 3.75f, -3.f}, {0, 3.75f, -3.f}, {3.f, 3.75f, -3.f}};
    case 5: return lampBarSpots(4.9f, -4.4f, 5, 4.4f);
    case 6: {
        std::vector<V> v;
        for (int i = 0; i < 10; i += 2) {
            const float a = 3.14159f * (.1f + .08f * i);
            v.push_back({std::cos(a) * 7.8f, 5.75f, -2.f - std::sin(a) * 7.8f});
        }
        return v;
    }
    case 7: return {{-6.f, 5.3f, -4.3f}, {-3.f, 5.3f, -4.3f}, {0, 5.3f, -4.3f}, {3.f, 5.3f, -4.3f}, {6.f, 5.3f, -4.3f}};
    case 9: {
        std::vector<V> v;
        for (int i = 1; i < 5; ++i)
            v.push_back({-6.f + i * 2.4f, 5.4f - .6f * std::sin(i / 5.f * 3.14159f), -7.5f});
        return v;
    }
    case 10: return lampBarSpots(4.9f, -3.4f, 5, 4.4f);
    case 11: return lampBarSpots(5.0f, -3.4f, 6, 5.f);
    default: return {}; // the Inferno is lit by its fire
    }
}

// The cameras, the same as stage.cpp's placeCamera held at the middle of each drift.
V venueShotFrom(int shot) {
    static const V v[6] = {{.5f, 3.f, 6.7f}, {-1.2f, 3.1f, 6.5f}, {1.2f, 3.1f, 6.5f}, {0, 3.7f, 6.2f}, {-.4f, .8f, 5.3f}, {2.0f, 1.35f, 2.6f}};
    return v[shot];
}
V venueShotTo(int shot) {
    static const V v[6] = {{0, 1.f, -1.4f}, {.2f, 1.f, -1.4f}, {-.2f, 1.f, -1.4f}, {0, .9f, -1.4f}, {0, 1.95f, -1.2f}, {2.3f, 1.0f, -.1f}};
    return v[shot];
}
