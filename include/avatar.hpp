#pragma once
// The player's guitarist: body, skin, hair, clothes, head pieces and the
// guitar's shape and finish. Chosen when a career starts and dressed up from
// the shop; the stage draws it in place of the default guitarist.
#include <cstdio>
#include <sstream>
#include <string>

namespace fret::avatar {

struct Avatar {
    int body = 0;          // 0 man, 1 woman
    int skin = 2;          // index into skinTones
    int hair = 1;          // stage hair style (see hairStyles)
    int hairColor = 0;     // index into hairTones
    unsigned top = 0x9e2429;
    int jacketStyle = 0;   // 0 open, no sleeves; 1 open with sleeves; 2 no jacket
    unsigned pants = 0x33425f, shoes = 0x1f1a17;
    int headwear = 0;      // 0 none, 1 beanie, 2 cap, 3 cowboy hat, 4 bandana
    unsigned headColor = 0x1a1a1c;
    int glasses = 0;       // 0 none, 1 dark shades, 2 round, 3 star shades, 4 visor
    int shape = 0;         // 0 offset, 1 single-cut, 2 double-cut, 3 arrow, 4 star
    int finish = 0;        // 0 solid, 1 two-tone, 2 sunburst, 3 racing stripes, 4 checkerboard, 5 flames
    unsigned finish2 = 0xefe6d2; // the second colour of two-tone and stripes
};

constexpr int Skins = 5, HairColors = 6;
inline constexpr unsigned skinTones[Skins] = {0xf3d3b5, 0xdfae85, 0xc79473, 0x8a5a3a, 0x5a3a26};
inline constexpr unsigned hairTones[HairColors] = {0x1d1a18, 0x5b3a22, 0xd8b46a, 0xe6e2d6, 0x7a4cc2, 0xc8322b};
inline constexpr const char *hairToneNames[HairColors] = {"Black", "Brown", "Blonde", "Platinum", "Violet", "Red"};

// Hair styles the player can wear, in menu order, as stage style ids.
// (Style 2, the beanie and beard, belongs to the drummer.)
constexpr int HairChoices = 8;
inline constexpr int hairStyles[HairChoices] = {1, 3, 0, 4, 5, 6, 7, 8};
inline constexpr const char *hairNames[HairChoices] = {"Long", "Bob", "Spiky crop", "Mohawk", "Ponytail", "Bun", "Buzz cut", "Bald"};
inline int hairChoice(int style) {
    for (int i = 0; i < HairChoices; ++i)
        if (hairStyles[i] == style)
            return i;
    return 0;
}

inline constexpr const char *bodyNames[2] = {"Man", "Woman"};
inline constexpr const char *shapeNames[5] = {"Offset", "Single-Cut", "Double-Cut", "Arrow", "Star"};
inline constexpr const char *finishNames[6] = {"Solid", "Two-Tone", "Sunburst", "Racing Stripes", "Checkerboard", "Flames"};

// The three first guitars a new career can start with.
struct Starter {
    const char *name, *item; // display name, the shop colour item it comes with
    int shape;
};
inline constexpr Starter starters[3] = {
    {"Teal Offset", "guitar-teal", 0}, {"Sunburst Single-Cut", "guitar-sunburst", 1}, {"Black Double-Cut", "guitar-black", 2}};

// One line for the career file: space-separated key=value pairs.
inline std::string serialize(const Avatar &a) {
    char line[320];
    std::snprintf(line, sizeof line,
                  "body=%d skin=%d hair=%d haircolor=%d top=%06x jacketstyle=%d pants=%06x shoes=%06x headwear=%d "
                  "headcolor=%06x glasses=%d shape=%d finish=%d finish2=%06x",
                  a.body, a.skin, a.hair, a.hairColor, a.top, a.jacketStyle, a.pants, a.shoes, a.headwear, a.headColor,
                  a.glasses, a.shape, a.finish, a.finish2);
    return line;
}
inline Avatar parse(const std::string &line) {
    Avatar a;
    std::istringstream in(line);
    std::string pair;
    auto clampTo = [](long v, int lo, int hi) { return int(v < lo ? lo : v > hi ? hi : v); };
    while (in >> pair) {
        const auto eq = pair.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string k = pair.substr(0, eq), v = pair.substr(eq + 1);
        const long n = std::strtol(v.c_str(), nullptr, 10);
        const unsigned hex = unsigned(std::strtoul(v.c_str(), nullptr, 16)) & 0xffffff;
        if (k == "body") a.body = clampTo(n, 0, 1);
        else if (k == "skin") a.skin = clampTo(n, 0, Skins - 1);
        else if (k == "hair") a.hair = hairStyles[hairChoice(clampTo(n, 0, 8))];
        else if (k == "haircolor") a.hairColor = clampTo(n, 0, HairColors - 1);
        else if (k == "top") a.top = hex;
        else if (k == "jacketstyle") a.jacketStyle = clampTo(n, 0, 2);
        else if (k == "pants") a.pants = hex;
        else if (k == "shoes") a.shoes = hex;
        else if (k == "headwear") a.headwear = clampTo(n, 0, 4);
        else if (k == "headcolor") a.headColor = hex;
        else if (k == "glasses") a.glasses = clampTo(n, 0, 4);
        else if (k == "shape") a.shape = clampTo(n, 0, 4);
        else if (k == "finish") a.finish = clampTo(n, 0, 5);
        else if (k == "finish2") a.finish2 = hex;
    }
    return a;
}
} // namespace fret::avatar
