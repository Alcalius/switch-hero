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
    int jacketStyle = 0;   // 0 open, no sleeves; 1 open with sleeves; 2 no jacket; 3 studded leather
    unsigned pants = 0x33425f, shoes = 0x1f1a17;
    int headwear = 0;      // 0 none, 1 beanie, 2 cap, 3 cowboy hat, 4 bandana
    unsigned headColor = 0x1a1a1c;
    int glasses = 0;       // 0 none, 1 dark shades, 2 round, 3 star shades, 4 visor
    int shape = 0;         // 0 offset, 1 single-cut, 2 double-cut, 3 arrow, 4 star, 5 flying V, 6 devil horns, 7 acoustic, 8 bass
    int finish = 0;        // 0 solid, 1 two-tone, 2 sunburst, 3 racing stripes, 4 checkerboard, 5 flames, 6 wood,
                           // 7 glitter, 8 gradient, 9 pearl, 10 tie-dye, 11 stickers, 12 chrome
    unsigned finish2 = 0xefe6d2; // the second colour of two-tone and stripes
    // The chibi's face and the rest of the wardrobe.
    int eyes = 0;      // 0 happy, 1 open, 2 smug, 3 wink, 4 stars
    int mouth = 0;     // 0 smile, 1 grin, 2 shout, 3 smirk, 4 tongue out
    int beard = 0;     // 0 none, 1 moustache, 2 goatee, 3 full beard
    int topStyle = 0;  // 0 tee, 1 hoodie, 2 striped tee, 3 tank top, 4 flannel, 5 baseball tee, 6 jersey
    int shoeStyle = 0; // 0 sneakers, 1 high-tops, 2 boots, 3 cowboy boots, 4 platforms
    int neck = 0;      // 0 nothing, 1 headphones, 2 chain, 3 scarf, 4 star pendant
    // Second colours and the rest of the wardrobe (the colours are free to pick).
    unsigned top2 = 0xefefe8;     // stripes, plaid, the baseball tee's sleeves, the jersey's bands
    int pantsStyle = 0;           // 0 jeans, 1 shorts, 2 ripped jeans, 3 track pants, 4 skirt
    unsigned pants2 = 0xefefe8;   // the track pants' side stripe
    unsigned shoes2 = 0xf6f4ee;   // soles and laces
    unsigned jacketColor = 0x1a1a1c; // the jacket's colour when it is not a prize jacket
};
constexpr int TopStyles = 7, PantsStyles = 5;
// Styles whose second colour shows.
inline bool topHasPattern(int style) { return style == 2 || style == 4 || style == 5 || style == 6; }
// The colours any owned piece can be painted in, free.
constexpr int PaletteSize = 24;
inline constexpr unsigned palette[PaletteSize] = {
    0xf2f0ec, 0xb8b4ae, 0x5a5a62, 0x1a1a1e, 0x9e2429, 0xe8453c, 0xe86a9a, 0xf08a3a, 0xf0c040, 0xd8d07a, 0x8ac24a, 0x3a7a4a,
    0x2bb5a8, 0x3ac8ff, 0x2a6ad8, 0x1d2b57, 0x7a4cc2, 0xb05ad8, 0x8a5a3a, 0xc8a07a, 0x6a4a3a, 0xd8c8a8, 0x3a3a2a, 0x9ad0e8};
constexpr int EyeStyles = 5, MouthStyles = 5;
inline constexpr const char *eyeNames[EyeStyles] = {"Happy", "Wide open", "Smug", "Wink", "Starry"};
inline constexpr const char *mouthNames[MouthStyles] = {"Smile", "Grin", "Shout", "Smirk", "Tongue out"};

constexpr int Skins = 5, HairColors = 12;
inline constexpr unsigned skinTones[Skins] = {0xf3d3b5, 0xdfae85, 0xc79473, 0x8a5a3a, 0x5a3a26};
inline constexpr unsigned hairTones[HairColors] = {0x1d1a18, 0x5b3a22, 0xd8b46a, 0xe6e2d6, 0x7a4cc2, 0xc8322b,
                                                   0xa8542a, 0xe86a9a, 0x2a6ad8, 0x2bb5a8, 0x5aa83a, 0x8a8e96};
inline constexpr const char *hairToneNames[HairColors] = {"Black", "Brown", "Blonde", "Platinum", "Violet", "Red",
                                                          "Ginger", "Pink", "Blue", "Teal", "Green", "Silver"};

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
constexpr int Shapes = 9, Finishes = 13;
inline constexpr const char *shapeNames[Shapes] = {"Offset", "Single-Cut", "Double-Cut", "Arrow", "Star",
                                                    "Flying V", "Devil Horns", "Acoustic", "Bass"};
inline constexpr const char *finishNames[Finishes] = {"Solid", "Two-Tone", "Sunburst", "Racing Stripes", "Checkerboard", "Flames", "Wood",
                                                      "Glitter", "Gradient", "Pearl", "Tie-Dye", "Stickers", "Chrome"};

// The three first guitars a new career can start with.
struct Starter {
    const char *name, *item; // display name, the shop colour item it comes with
    int shape;
};
inline constexpr Starter starters[3] = {
    {"Teal Offset", "guitar-teal", 0}, {"Sunburst Single-Cut", "guitar-sunburst", 1}, {"Black Double-Cut", "guitar-black", 2}};

// One line for the career file: space-separated key=value pairs.
inline std::string serialize(const Avatar &a) {
    char line[560];
    std::snprintf(line, sizeof line,
                  "body=%d skin=%d hair=%d haircolor=%d top=%06x jacketstyle=%d pants=%06x shoes=%06x headwear=%d "
                  "headcolor=%06x glasses=%d shape=%d finish=%d finish2=%06x eyes=%d mouth=%d beard=%d topstyle=%d "
                  "shoestyle=%d neck=%d top2=%06x pantsstyle=%d pants2=%06x shoes2=%06x jacketcolor=%06x",
                  a.body, a.skin, a.hair, a.hairColor, a.top, a.jacketStyle, a.pants, a.shoes, a.headwear, a.headColor,
                  a.glasses, a.shape, a.finish, a.finish2, a.eyes, a.mouth, a.beard, a.topStyle, a.shoeStyle, a.neck, a.top2,
                  a.pantsStyle, a.pants2, a.shoes2, a.jacketColor);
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
        else if (k == "jacketstyle") a.jacketStyle = clampTo(n, 0, 3);
        else if (k == "pants") a.pants = hex;
        else if (k == "shoes") a.shoes = hex;
        else if (k == "headwear") a.headwear = clampTo(n, 0, 4);
        else if (k == "headcolor") a.headColor = hex;
        else if (k == "glasses") a.glasses = clampTo(n, 0, 4);
        else if (k == "shape") a.shape = clampTo(n, 0, Shapes - 1);
        else if (k == "finish") a.finish = clampTo(n, 0, Finishes - 1);
        else if (k == "finish2") a.finish2 = hex;
        else if (k == "eyes") a.eyes = clampTo(n, 0, EyeStyles - 1);
        else if (k == "mouth") a.mouth = clampTo(n, 0, MouthStyles - 1);
        else if (k == "beard") a.beard = clampTo(n, 0, 3);
        else if (k == "topstyle") a.topStyle = clampTo(n, 0, TopStyles - 1);
        else if (k == "top2") a.top2 = hex;
        else if (k == "pantsstyle") a.pantsStyle = clampTo(n, 0, PantsStyles - 1);
        else if (k == "pants2") a.pants2 = hex;
        else if (k == "shoes2") a.shoes2 = hex;
        else if (k == "jacketcolor") a.jacketColor = hex;
        else if (k == "shoestyle") a.shoeStyle = clampTo(n, 0, 4);
        else if (k == "neck") a.neck = clampTo(n, 0, 4);
    }
    return a;
}
} // namespace fret::avatar
