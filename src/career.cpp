#include "career.hpp"
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace fret::career {
namespace {
std::string lower(std::string s) {
    for (auto &c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string trim(const std::string &s) {
    const auto a = s.find_first_not_of(" \t\r\n\xEF\xBB\xBF");
    if (a == std::string::npos)
        return {};
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}
// Tabs and line breaks would break the one-record-per-line file.
std::string field(std::string s) {
    std::replace_if(s.begin(), s.end(), [](char c) { return c == '\t' || c == '\n' || c == '\r'; }, ' ');
    return s;
}
std::vector<std::string> split(const std::string &line) {
    std::vector<std::string> out;
    std::istringstream in(line);
    for (std::string p; std::getline(in, p, '\t');)
        out.push_back(p);
    return out;
}
} // namespace

const std::vector<Venue> &venues() {
    static const std::vector<Venue> v = {
        {"Bento's Garage", "Three amps, one extension cord and a neighbour banging on the wall.", 12},
        {"The Loud Tavern", "First paid gig: free fries and a jar for tips.", 80},
        {"Campus Block Party", "The whole faculty showed up. Half of them came for the free juice.", 400},
        {"Neon Club", "Velvet rope, smoke machine, and a promoter watching from the bar.", 900},
        {"The Underground", "Sweat drips off the ceiling. The crowd knows every word.", 1500},
        {"Sunset Festival", "Open air, golden hour, fifteen thousand people singing along.", 15000},
        {"Metropolis Arena", "Your name in lights. Your face on the big screens.", 30000},
        {"Legends Stadium", "Sold out in four minutes. This is the one they will talk about.", 80000},
        {"The Inferno", "Under the stadium, a door that was never on the map. It is very warm in there.", 666},
        {"Harbour Barge", "A stage bolted to a cargo barge. The whole bay listens from their boats.", 20000},
        {"Glacier Festival", "Walls of ice, an aurora overhead, and a bass line that makes the glacier hum.", 40000},
        {"Orbital Arena", "The first concert in orbit. In space nobody hears you scream, but they hear you shred.", 120000},
    };
    return v;
}

const std::vector<Item> &shop() {
    static const std::vector<Item> items = {
        // Clothes
        {"topstyle-tee", "Tee", Item::TopStyle, 0, 0, 0},
        {"topstyle-hoodie", "Hoodie", Item::TopStyle, 350, 0, 1},
        {"topstyle-stripes", "Striped tee", Item::TopStyle, 300, 0, 2},
        {"topstyle-tank", "Tank top", Item::TopStyle, 250, 0, 3},
        {"topstyle-flannel", "Flannel", Item::TopStyle, 400, 0, 4},
        {"topstyle-baseball", "Baseball tee", Item::TopStyle, 300, 0, 5},
        {"topstyle-jersey", "Jersey", Item::TopStyle, 450, 0, 6},
        {"color-top", "Color", Item::Top, 0, 0, 0},
        {"color-top2", "Pattern color", Item::Top2, 0, 0, 0},
        {"color-jacket", "Color", Item::JacketColor, 0, 0, 0},
        {"jacket-leopard", "Leopard Gold", Item::Jacket, 0, 0xc8902a, 0, 0, 1},
        {"cut-vest", "Sleeveless cut", Item::Cut, 0, 0, 0},
        {"cut-sleeves", "With sleeves", Item::Cut, 300, 0, 1},
        {"cut-none", "No jacket", Item::Cut, 0, 0, 2},
        {"cut-studs", "Studded leather", Item::Cut, 650, 0, 3},
        {"pantsstyle-jeans", "Jeans", Item::PantsStyle, 0, 0, 0},
        {"pantsstyle-shorts", "Shorts", Item::PantsStyle, 200, 0, 1},
        {"pantsstyle-ripped", "Ripped jeans", Item::PantsStyle, 350, 0, 2},
        {"pantsstyle-track", "Track pants", Item::PantsStyle, 300, 0, 3},
        {"pantsstyle-skirt", "Skirt", Item::PantsStyle, 300, 0, 4},
        {"color-pants", "Color", Item::Pants, 0, 0, 0},
        {"color-pants2", "Stripe color", Item::Pants2, 0, 0, 0},
        {"shoestyle-sneakers", "Sneakers", Item::ShoeStyle, 0, 0, 0},
        {"shoestyle-hightops", "High-tops", Item::ShoeStyle, 250, 0, 1},
        {"shoestyle-boots", "Boots", Item::ShoeStyle, 300, 0, 2},
        {"shoestyle-cowboy", "Cowboy boots", Item::ShoeStyle, 600, 0, 3},
        {"shoestyle-platforms", "Platforms", Item::ShoeStyle, 900, 0, 4, 30},
        {"color-shoes", "Color", Item::Shoes, 0, 0, 0},
        {"color-shoes2", "Sole color", Item::Shoes2, 0, 0, 0},
        // Guitars
        {"shape-offset", "Offset", Item::Shape, 0, 0, 0},
        {"shape-single", "Single-Cut", Item::Shape, 800, 0, 1},
        {"shape-double", "Double-Cut", Item::Shape, 800, 0, 2},
        {"shape-arrow", "Arrow", Item::Shape, 1400, 0, 3},
        {"shape-star", "Star", Item::Shape, 2000, 0, 4, 100},
        {"shape-flyingv", "Flying V", Item::Shape, 1200, 0, 5},
        {"shape-devil", "Devil Horns", Item::Shape, 1000, 0, 6},
        {"shape-acoustic", "Acoustic", Item::Shape, 900, 0, 7},
        {"shape-bass", "Bass", Item::Shape, 1100, 0, 8},
        {"finish-solid", "Solid", Item::Finish, 0, 0, 0},
        {"finish-twotone", "Two-Tone", Item::Finish, 500, 0, 1},
        {"finish-sunburst", "Sunburst", Item::Finish, 700, 0, 2},
        {"finish-stripes", "Racing Stripes", Item::Finish, 900, 0, 3},
        {"finish-checker", "Checkerboard", Item::Finish, 1100, 0, 4},
        {"finish-flames", "Flames", Item::Finish, 1800, 0, 5, 60},
        {"finish-wood", "Wood", Item::Finish, 600, 0, 6},
        {"finish-glitter", "Glitter", Item::Finish, 1300, 0, 7, 30},
        {"finish-gradient", "Gradient", Item::Finish, 800, 0, 8},
        {"finish-pearl", "Pearl", Item::Finish, 1000, 0, 9},
        {"finish-tiedye", "Tie-Dye", Item::Finish, 900, 0, 10},
        {"finish-stickers", "Stickers", Item::Finish, 700, 0, 11},
        {"finish-chrome", "Chrome", Item::Finish, 2400, 0, 12, 90},
        {"guitar-teal", "Teal", Item::Guitar, 0, 0x1f9e99},
        {"guitar-sunburst", "Sunburst", Item::Guitar, 400, 0xc8641e},
        {"guitar-black", "Matte Black", Item::Guitar, 650, 0x1a1a1e},
        {"guitar-pearl", "Pearl White", Item::Guitar, 900, 0xe8e6de},
        {"guitar-cherry", "Cherry Red", Item::Guitar, 1200, 0xa0141e},
        {"guitar-gold", "Gold Top", Item::Guitar, 2600, 0xd9a93a, 0, 50},
        {"guitar-ruby", "Late Shift Ruby", Item::Guitar, 0, 0xb3122e, 0, 0, 0},
        {"guitar-inferno", "Inferno Black", Item::Guitar, 0, 0x2a0a0a, 0, 0, 3},
        {"guitar-cosmic", "Cosmic Violet", Item::Guitar, 0, 0x6a3cff, 0, 0, 6},
        // Accessories
        {"hair-long", "Long", Item::Hair, 150, 0, 1},
        {"hair-bob", "Bob", Item::Hair, 150, 0, 3},
        {"hair-crop", "Spiky crop", Item::Hair, 150, 0, 0},
        {"hair-mohawk", "Mohawk", Item::Hair, 150, 0, 4},
        {"hair-ponytail", "Ponytail", Item::Hair, 150, 0, 5},
        {"hair-bun", "Bun", Item::Hair, 150, 0, 6},
        {"hair-buzz", "Buzz cut", Item::Hair, 150, 0, 7},
        {"hair-bald", "Bald", Item::Hair, 150, 0, 8},
        {"color-hair", "Color", Item::Dye, 0, 0, 0},
        {"head-none", "Nothing on top", Item::Head, 0, 0, 0},
        {"head-beanie", "Beanie", Item::Head, 300, 0x1a1a1c, 1},
        {"head-cap", "Cap", Item::Head, 450, 0xc8322b, 2},
        {"head-bandana", "Bandana", Item::Head, 350, 0x3d5a8c, 4},
        {"head-cowboy", "Cowboy Hat", Item::Head, 900, 0x6b4a2e, 3},
        {"color-hat", "Color", Item::HeadColor, 0, 0, 0},
        {"head-pirate", "Pirate Bandana", Item::Head, 0, 0x8a1e22, 4, 0, 4},
        {"head-glacier", "Glacier Beanie", Item::Head, 0, 0xe6eef4, 1, 0, 5},
        {"glasses-none", "No glasses", Item::Glasses, 0, 0, 0},
        {"glasses-shades", "Dark Shades", Item::Glasses, 400, 0x23201c, 1},
        {"glasses-round", "Round Glasses", Item::Glasses, 400, 0x5a3a22, 2},
        {"glasses-star", "Star Shades", Item::Glasses, 2400, 0xffd23f, 3, 120},
        {"glasses-visor", "MK-77 Visor", Item::Glasses, 0, 0xd2283c, 4, 0, 2},
        {"neck-none", "Nothing", Item::Neck, 0, 0, 0},
        {"neck-headphones", "Headphones", Item::Neck, 400, 0x23201c, 1},
        {"neck-chain", "Silver Chain", Item::Neck, 500, 0xd8dce2, 2},
        {"neck-scarf", "Scarf", Item::Neck, 300, 0xc8322b, 3},
        {"neck-star", "Gold Star", Item::Neck, 1500, 0xf0c04a, 4, 80},
        // The face: free to change, like in the creator.
        {"eyes-happy", "Happy", Item::Eyes, 0, 0, 0},
        {"eyes-open", "Wide open", Item::Eyes, 0, 0, 1},
        {"eyes-smug", "Smug", Item::Eyes, 0, 0, 2},
        {"eyes-wink", "Wink", Item::Eyes, 0, 0, 3},
        {"eyes-stars", "Starry", Item::Eyes, 0, 0, 4},
        {"mouth-smile", "Smile", Item::Mouth, 0, 0, 0},
        {"mouth-grin", "Grin", Item::Mouth, 0, 0, 1},
        {"mouth-shout", "Shout", Item::Mouth, 0, 0, 2},
        {"mouth-smirk", "Smirk", Item::Mouth, 0, 0, 3},
        {"mouth-tongue", "Tongue out", Item::Mouth, 0, 0, 4},
        {"beard-none", "Clean shaven", Item::Beard, 0, 0, 0},
        {"beard-moustache", "Moustache", Item::Beard, 0, 0, 1},
        {"beard-goatee", "Goatee", Item::Beard, 0, 0, 2},
        {"beard-full", "Full beard", Item::Beard, 0, 0, 3},
        // Stage
        {"stage-pyro", "Fire Columns", Item::Stage, 3000, 0xff8a1a, 0, 80},
        // Highways (Options > Customize uses only the ones bought in a career)
        {"board-0", "NEON STAGE", Item::Board, 0, 0x3e424e, 0},
        {"board-1", "ROSEWOOD", Item::Board, 300, 0x5c3a24, 1},
        {"board-2", "SYNTHWAVE", Item::Board, 500, 0xff46d2, 2, 10},
        {"board-3", "PASTEL DREAM", Item::Board, 500, 0xe2d4ee, 3, 10},
        {"board-4", "HELLFIRE", Item::Board, 800, 0xff5a14, 4, 25},
        {"board-5", "DIAMOND PLATE", Item::Board, 700, 0xa8acb8, 5, 20},
        {"board-6", "CARBON FIBER", Item::Board, 700, 0x2a2a30, 6, 20},
        {"board-7", "THUNDERSTORM", Item::Board, 1000, 0x5a6ad2, 7, 35},
        {"board-8", "TOXIC WASTE", Item::Board, 1000, 0x7ad23c, 8, 35},
        {"board-9", "ZEBRA", Item::Board, 1200, 0xe6e2d6, 9, 50},
        {"board-10", "CHECKERBOARD", Item::Board, 1200, 0x23201c, 10, 50},
        {"board-11", "NEBULA", Item::Board, 1600, 0x6a3cff, 11, 70},
        {"board-12", "FROSTBITE", Item::Board, 1600, 0x9adcff, 12, 90},
        {"notes-0", "CLASSIC", Item::Notes, 0, 0, 0, 0},
        {"notes-1", "PASTEL", Item::Notes, 150, 0, 1, 0},
        {"notes-2", "NEON", Item::Notes, 250, 0, 2, 5},
        {"notes-3", "COLORBLIND", Item::Notes, 0, 0, 3, 0},
        {"notes-4", "BLOOD", Item::Notes, 300, 0, 4, 10},
        {"notes-5", "BONE", Item::Notes, 300, 0, 5, 10},
        {"notes-6", "OBSIDIAN", Item::Notes, 400, 0, 6, 15},
        {"notes-7", "GOLD RECORD", Item::Notes, 800, 0, 7, 40},
        {"notes-8", "PLATINUM", Item::Notes, 900, 0, 8, 50},
        {"notes-9", "RADIOACTIVE", Item::Notes, 500, 0, 9, 20},
        {"notes-10", "GHOST", Item::Notes, 500, 0, 10, 20},
        {"notes-11", "BUMBLEBEE", Item::Notes, 400, 0, 11, 15},
        {"notes-12", "CANDY CANE", Item::Notes, 400, 0, 12, 15},
        {"notes-13", "VAPORWAVE", Item::Notes, 600, 0, 13, 25},
        {"notes-14", "ROYALTY", Item::Notes, 700, 0, 14, 30},
        {"notes-15", "CYBERPUNK", Item::Notes, 700, 0, 15, 30},
        {"notes-16", "INFERNO", Item::Notes, 900, 0, 16, 60},
        {"notes-17", "GLACIER", Item::Notes, 900, 0, 17, 60},
        {"notes-18", "SUNSET", Item::Notes, 500, 0, 18, 20},
        {"notes-19", "DEEP SEA", Item::Notes, 500, 0, 19, 20},
        {"notes-20", "RASTA", Item::Notes, 600, 0, 20, 25},
        {"notes-21", "ARCADE", Item::Notes, 600, 0, 21, 25},
        {"notes-22", "CAMO", Item::Notes, 500, 0, 22, 20},
        {"notes-23", "SAKURA", Item::Notes, 700, 0, 23, 30},
    };
    return items;
}
const std::vector<ShopSection> &shopSections() {
    static const std::vector<ShopSection> sections = {
        {"CLOTHES", {{"TOP", {Item::TopStyle, Item::Top, Item::Top2}}, {"JACKET", {Item::Cut, Item::JacketColor, Item::Jacket}},
                     {"PANTS", {Item::PantsStyle, Item::Pants, Item::Pants2}}, {"SHOES", {Item::ShoeStyle, Item::Shoes, Item::Shoes2}}}},
        {"GUITARS", {{"SHAPE", {Item::Shape}}, {"FINISH", {Item::Finish}}, {"COLOR", {Item::Guitar}}}},
        {"ACCESSORIES", {{"HAIR", {Item::Hair, Item::Dye}}, {"HEAD", {Item::Head, Item::HeadColor}}, {"GLASSES", {Item::Glasses}}, {"NECK", {Item::Neck}}}},
        {"FACE", {{"EYES", {Item::Eyes}}, {"MOUTH", {Item::Mouth}}, {"BEARD", {Item::Beard}}}},
        {"STAGE", {{"STAGE", {Item::Stage}}, {"HIGHWAY", {Item::Board}}, {"NOTES", {Item::Notes}}}},
    };
    return sections;
}
bool wearing(const Career &c, const Item &i) {
    const auto &a = c.avatar;
    switch (i.kind) {
    case Item::Guitar: return c.guitar == i.id;
    case Item::Jacket: return c.jacket == i.id;
    case Item::Stage: return c.pyro && c.owns(i.id);
    case Item::Top:
    case Item::Pants:
    case Item::Shoes:
    case Item::Dye:
    case Item::Top2:
    case Item::Pants2:
    case Item::Shoes2:
    case Item::HeadColor:
    case Item::JacketColor: return false; // colour rows
    case Item::PantsStyle: return a.pantsStyle == i.value;
    case Item::Shape: return a.shape == i.value;
    case Item::Finish: return a.finish == i.value;
    case Item::Hair: return a.hair == i.value;
    case Item::Head: return a.headwear == i.value && (i.rival < 0 || a.headColor == i.color);
    case Item::Glasses: return a.glasses == i.value;
    case Item::Cut: return a.jacketStyle == i.value;
    case Item::TopStyle: return a.topStyle == i.value;
    case Item::ShoeStyle: return a.shoeStyle == i.value;
    case Item::Neck: return a.neck == i.value;
    case Item::Eyes: return a.eyes == i.value;
    case Item::Mouth: return a.mouth == i.value;
    case Item::Beard: return a.beard == i.value;
    case Item::Board:
    case Item::Notes: return false;
    }
    return false;
}
void wear(Career &c, avatar::Avatar &a, const Item &i) {
    switch (i.kind) {
    case Item::Guitar: c.guitar = i.id; break;
    case Item::Jacket: c.jacket = c.jacket == i.id ? std::string() : i.id; break; // a prize jacket on, or off again
    case Item::Stage: c.pyro = !c.pyro; break;
    case Item::Top:
    case Item::Pants:
    case Item::Shoes:
    case Item::Dye:
    case Item::Top2:
    case Item::Pants2:
    case Item::Shoes2:
    case Item::HeadColor:
    case Item::JacketColor: break; // colour rows: stepSwatch paints them
    case Item::PantsStyle: a.pantsStyle = i.value; break;
    case Item::Shape: a.shape = i.value; break;
    case Item::Finish: a.finish = i.value; break;
    case Item::Hair: a.hair = i.value; break;
    case Item::Head:
        // A prize hat comes in its own colour; a bought one keeps the colour picked for it.
        if (i.rival >= 0 || a.headwear == 0)
            a.headColor = i.color;
        a.headwear = i.value;
        break;
    case Item::Glasses: a.glasses = i.value; break;
    case Item::Cut: a.jacketStyle = i.value; break;
    case Item::TopStyle: a.topStyle = i.value; break;
    case Item::ShoeStyle: a.shoeStyle = i.value; break;
    case Item::Neck: a.neck = i.value; break;
    case Item::Eyes: a.eyes = i.value; break;
    case Item::Mouth: a.mouth = i.value; break;
    case Item::Beard: a.beard = i.value; break;
    case Item::Board:
    case Item::Notes: break;
    }
}
bool isSwatch(const Item &i) {
    switch (i.kind) {
    case Item::Top:
    case Item::Top2:
    case Item::JacketColor:
    case Item::Pants:
    case Item::Pants2:
    case Item::Shoes:
    case Item::Shoes2:
    case Item::HeadColor:
    case Item::Dye: return true;
    default: return false;
    }
}
bool swatchShown(const Career &c, const Item &i) {
    const auto &a = c.avatar;
    switch (i.kind) {
    case Item::Top2: return avatar::topHasPattern(a.topStyle);
    case Item::Pants2: return a.pantsStyle == 3;
    case Item::HeadColor: return a.headwear > 0;
    case Item::JacketColor: return a.jacketStyle != 2 && c.jacket.empty();
    case Item::Dye: return a.hair != 8;
    default: return true;
    }
}
namespace {
unsigned *swatchTarget(Career &c, const Item &i) {
    auto &a = c.avatar;
    switch (i.kind) {
    case Item::Top: return &a.top;
    case Item::Top2: return &a.top2;
    case Item::JacketColor: return &a.jacketColor;
    case Item::Pants: return &a.pants;
    case Item::Pants2: return &a.pants2;
    case Item::Shoes: return &a.shoes;
    case Item::Shoes2: return &a.shoes2;
    case Item::HeadColor: return &a.headColor;
    default: return nullptr;
    }
}
int nearestIn(const unsigned *list, int n, unsigned colour) {
    int best = 0;
    long bestD = 1L << 40;
    for (int k = 0; k < n; ++k) {
        const long dr = long(list[k] >> 16 & 255) - long(colour >> 16 & 255), dg = long(list[k] >> 8 & 255) - long(colour >> 8 & 255),
                   db = long(list[k] & 255) - long(colour & 255);
        if (dr * dr + dg * dg + db * db < bestD)
            bestD = dr * dr + dg * dg + db * db, best = k;
    }
    return best;
}
} // namespace
unsigned swatchColour(const Career &c, const Item &i) {
    if (i.kind == Item::Dye)
        return avatar::hairTones[std::clamp(c.avatar.hairColor, 0, avatar::HairColors - 1)];
    unsigned *t = swatchTarget(const_cast<Career &>(c), i);
    return t ? *t : 0;
}
void stepSwatch(Career &c, const Item &i, int step) {
    if (i.kind == Item::Dye) {
        c.avatar.hairColor = (c.avatar.hairColor + avatar::HairColors + step) % avatar::HairColors;
        return;
    }
    if (unsigned *t = swatchTarget(c, i)) {
        const int at = nearestIn(avatar::palette, avatar::PaletteSize, *t);
        *t = avatar::palette[(at + avatar::PaletteSize + step) % avatar::PaletteSize];
    }
}
unsigned jacketColour(const Career &c) {
    if (const Item *i = findItem(c.jacket))
        return i->color;
    return c.avatar.jacketColor;
}
const std::vector<Achievement> &achievementList() {
    static const std::vector<Achievement> list = {
        {"first-gig", "First Gig", "finish a song in the career", 100},
        {"streak-100", "On a Roll", "a streak of 100 notes", 250},
        {"full-combo", "Not One Miss", "a full combo", 400},
        {"five-stars", "Five Star Show", "five stars on a song", 300},
        {"encore", "One More!", "play an encore", 300},
        {"rival", "Rival Down", "beat a rival in a duel", 500},
        {"streak-300", "Unstoppable", "a streak of 300 notes", 600},
        {"half-way", "Halfway There", "open the fifth venue", 600},
        {"stars-100", "Star Collector", "100 career stars", 800},
        {"stadium", "Stadium Rock", "play Legends Stadium", 1000},
        {"three-rivals", "Giant Killer", "beat three rivals", 1200},
        {"legend", "Living Legend", "clear every venue", 2000},
    };
    return list;
}
const char *storyNote(int venue) {
    static const char *const notes[] = {
        "Bento lent us his garage. Twelve people, three amps, one extension cord. Every band starts somewhere.",
        "The Loud Tavern called. They pay in fries and a tip jar. Play loud enough and they might pay in cash.",
        "The campus wants a band for the block party. Half the faculty is coming. Don't scare the dean.",
        "Neon Club has a velvet rope and a promoter at the bar. Dona Rubi plays here on Fridays. She's watching.",
        "The Underground: no stage, no lights, no mercy. If this crowd likes you, the whole city hears about it.",
        "Sunset Festival. Fifteen thousand people at golden hour. Viktor Kade is on the bill. So are we.",
        "Metropolis Arena. Your name in lights, your face on the big screens. Don't look at the screens.",
        "Legends Stadium sold out in four minutes. MK-77 has calculated your odds. Prove the machine wrong.",
        "There's a door under the stadium that was never on the map. It's warm in there. Something is laughing.",
        "A stage bolted to a cargo barge. Captain Marie runs the harbour. The bay is listening from its boats.",
        "The Glacier Festival, at the top of the world. Grizzlo headlines. Bring a jacket. And earplugs.",
        "The Orbital Arena. Zorg Nebula plays three guitars at once. Gravity is optional, rhythm is not.",
    };
    return venue >= 0 && venue < int(sizeof notes / sizeof *notes) ? notes[venue] : "";
}
const Item *findItem(const std::string &id) {
    for (const auto &i : shop())
        if (id == i.id)
            return &i;
    return nullptr;
}

std::string bandName(unsigned seed) {
    static const char *const names[] = {
        "Blown Fuses",   "Loose Cable",   "Federal Distortion", "Feedback Club",  "The Dead Batteries",
        "Volume Eleven", "Rusty Strings", "The Night Shift",    "Static Saints",  "Garage Kings",
        "Broken Picks",  "Neon Thunder",  "The Overdrives",     "Midnight Amps",  "Second Encore",
    };
    return names[seed % (sizeof names / sizeof *names)];
}

int ratingOf(const fs::path &folder) {
    std::ifstream in(folder / "song.ini");
    for (std::string line; std::getline(in, line);) {
        const auto eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        if (lower(trim(line.substr(0, eq))) == "diff_guitar") {
            try {
                return std::stoi(trim(line.substr(eq + 1)));
            } catch (...) {
                return -1;
            }
        }
    }
    return -1;
}

double chartWeight(const Track &track) {
    const auto &notes = track.notes;
    if (notes.empty())
        return 0;
    const double length = std::max(30.0, notes.back().time - notes.front().time);
    const double perSecond = double(notes.size()) / length;
    // The densest four seconds: a song is as hard as its hardest run.
    size_t peak = 0;
    for (size_t i = 0, j = 0; i < notes.size(); ++i) {
        while (notes[i].time - notes[j].time > 4)
            ++j;
        peak = std::max(peak, i - j + 1);
    }
    size_t chords = 0;
    for (const auto &n : notes) {
        int frets = 0;
        for (int l = 0; l < 5; ++l)
            frets += (n.mask >> l) & 1;
        chords += frets > 1;
    }
    return perSecond + .5 * (double(peak) / 4) + 1.5 * double(chords) / double(notes.size());
}

namespace {
struct Candidate {
    Gig gig;
    double weight;
    bool exact; // has a guitar chart at the career's difficulty
};
// Every song weighed by the chart it would be played on at `difficulty`,
// lightest first (see buildSetlists).
std::vector<Candidate> rateSongs(const std::vector<std::pair<fs::path, std::pair<std::string, std::string>>> &songs,
                                 int difficulty, size_t *exactOut) {
    std::vector<Candidate> all, unread;
    for (const auto &[folder, meta] : songs) {
        Candidate c;
        c.gig.folder = folder.filename().string(), c.gig.name = meta.first, c.gig.artist = meta.second;
        try {
            const Song song = loadSong(folder);
            // The chart it will be played on: this difficulty, or the nearest one.
            const Track *best = nullptr;
            for (int step = 0; step < 4 && !best; ++step)
                for (int d : {difficulty - step, difficulty + step})
                    for (const auto &t : song.tracks)
                        if (!best && t.instrument == "Guitar" && t.difficulty == d && !t.notes.empty())
                            best = &t;
            if (!best)
                continue; // no guitar at all
            c.exact = best->difficulty == difficulty;
            c.weight = chartWeight(*best);
            c.gig.rating = int(std::lround(c.weight * 100));
            all.push_back(std::move(c));
        } catch (const std::exception &) {
            // Unreadable here: weigh it by its song.ini rating, unknown in the middle.
            const int r = ratingOf(folder);
            c.exact = false, c.weight = 1 + 1.1 * (r < 0 ? 3.5 : r), c.gig.rating = int(std::lround(c.weight * 100));
            unread.push_back(std::move(c));
        }
    }
    // Songs that would be played on a harder chart than the career's are left
    // out while ten or more songs can be played at the right difficulty.
    const size_t exact = size_t(std::count_if(all.begin(), all.end(), [](const Candidate &c) { return c.exact; }));
    if (exactOut)
        *exactOut = exact;
    if (exact >= 10)
        all.erase(std::remove_if(all.begin(), all.end(), [](const Candidate &c) { return !c.exact; }), all.end());
    if (all.empty())
        all = std::move(unread);
    std::stable_sort(all.begin(), all.end(), [](const Candidate &a, const Candidate &b) {
        if (a.weight != b.weight)
            return a.weight < b.weight;
        return lower(a.gig.name) < lower(b.gig.name);
    });
    return all;
}
} // namespace

std::vector<Tier> buildSetlists(const std::vector<std::pair<fs::path, std::pair<std::string, std::string>>> &songs,
                                int difficulty, size_t *exactOut) {
    const std::vector<Candidate> all = rateSongs(songs, difficulty, exactOut);
    std::vector<Tier> tiers;
    if (all.empty())
        return tiers;
    // Fill the eight venues first, then give each venue more songs: an eighth
    // of the library a venue, from two up to five (four and an encore). More
    // songs never make fewer venues; 24 songs are enough for all eight.
    const size_t perTier = std::clamp<size_t>(all.size() / 8, 2, 5);
    const size_t extra = size_t(std::clamp(difficulty, 0, 3));
    const size_t count = std::min<size_t>(8 + extra, std::max<size_t>(1, all.size() / perTier));
    // With more songs than places, spread the picks evenly over the whole range.
    const size_t slots = count * perTier;
    for (size_t t = 0; t < count; ++t) {
        Tier tier;
        // The first eight run from the garage to the stadium; any more go past it.
        const size_t base = std::min<size_t>(count, 8);
        tier.venue = t >= 8 ? extraVenues[t - 8]
                   : base == 1 ? 0
                               : int(std::lround(double(t) * 7 / double(base - 1)));
        for (size_t i = 0; i < perTier; ++i) {
            const size_t slot = t * perTier + i;
            const size_t pick = slots >= all.size() ? slot : slot * all.size() / slots;
            if (pick < all.size())
                tier.songs.push_back(all[pick].gig);
        }
        // Lightest first, and the heaviest closes the venue as its encore.
        std::stable_sort(tier.songs.begin(), tier.songs.end(), [](const Gig &a, const Gig &b) { return a.rating < b.rating; });
        if (!tier.songs.empty())
            tiers.push_back(std::move(tier));
    }
    assignDuels(tiers);
    return tiers;
}

int reshuffle(std::vector<Tier> &tiers, const std::vector<std::pair<fs::path, std::pair<std::string, std::string>>> &songs,
              int difficulty, const std::set<std::string> &keep, const std::set<int> &beaten, unsigned seed) {
    std::vector<Candidate> pool = rateSongs(songs, difficulty, nullptr);
    // A song stays in one place only: nothing already in the career is dealt again.
    std::set<std::string> inCareer;
    for (const auto &t : tiers) {
        for (const auto &g : t.songs)
            inCareer.insert(g.folder);
        if (t.rival >= 0)
            inCareer.insert(t.duel.folder);
    }
    pool.erase(std::remove_if(pool.begin(), pool.end(), [&](const Candidate &c) { return inCareer.count(c.gig.folder) > 0; }),
               pool.end());
    unsigned state = seed * 2654435761u + 1;
    auto next = [&]() { return state = state * 1664525u + 1013904223u, state >> 8; };
    int changed = 0;
    for (auto &t : tiers) {
        if (t.venue == infernoVenue)
            continue; // the final boss keeps his song
        for (auto &g : t.songs) {
            if (keep.count(g.folder) || pool.empty())
                continue;
            // One of the few songs closest in weight, so each venue keeps its intensity.
            const int target = g.rating < 0 ? 450 : g.rating;
            std::vector<size_t> order(pool.size());
            for (size_t i = 0; i < order.size(); ++i)
                order[i] = i;
            const size_t near = std::min<size_t>(3, order.size());
            std::partial_sort(order.begin(), order.begin() + long(near), order.end(), [&](size_t a, size_t b) {
                return std::abs(pool[a].gig.rating - target) < std::abs(pool[b].gig.rating - target);
            });
            const size_t pick = order[next() % near];
            g = pool[pick].gig;
            pool.erase(pool.begin() + long(pick));
            ++changed;
        }
        std::stable_sort(t.songs.begin(), t.songs.end(), [](const Gig &a, const Gig &b) { return a.rating < b.rating; });
        if (t.rival >= 0 && !beaten.count(t.rival) && !t.songs.empty())
            t.duel = t.songs.back(); // an unbeaten rival fights over the new encore
    }
    return changed;
}

void assignDuels(std::vector<Tier> &tiers) {
    // Rivals by venue: the Neon Club, the Sunset Festival, the stadium, and
    // the bosses past it. Lived (3) is placed by addFinalBoss instead.
    for (int r : {0, 1, 2, 4, 5, 6})
        for (auto &t : tiers)
            if (t.venue == hostVenue(r) && t.rival < 0 && !t.songs.empty()) {
                t.rival = r, t.duel = t.songs.back();
                break;
            }
}

void Career::load(const fs::path &path) {
    *this = Career{};
    std::ifstream in(path, std::ios::binary);
    std::string line;
    if (!std::getline(in, line))
        return;
    line = trim(line);
    if (line != "switch-hero career 1" && line != "switch-hero career 2" && line != "switch-hero career 3")
        return;
    // Version 1 was ordered by song.ini ratings; version 2 predates the venues
    // past the stadium. Both are dealt again, keeping everything else.
    staleFrom = line == "switch-hero career 1" ? 1 : line == "switch-hero career 2" ? 2 : 0;
    unsigned oldJacket = 0; // a jacket colour bought as an item, from before colours were free
    while (std::getline(in, line)) {
        const auto parts = split(line);
        if (parts.empty())
            continue;
        const std::string &k = parts[0];
        try {
            if (k == "band" && parts.size() > 1)
                band = parts[1];
            else if (k == "mode" && parts.size() > 1)
                bandMode = parts[1] == "band";
            else if (k == "bandstars" && parts.size() > 2)
                bandStars[parts[1]] = std::clamp(std::stoi(parts[2]), 0, 6);
            else if (k == "difficulty" && parts.size() > 1)
                difficulty = std::clamp(std::stoi(parts[1]), 0, 3);
            else if (k == "cash" && parts.size() > 1)
                cash = std::max(0, std::stoi(parts[1]));
            else if (k == "guitar" && parts.size() > 1 && findItem(parts[1]))
                guitar = parts[1];
            else if (k == "jacket" && parts.size() > 1) {
                // The old jacket colours were items; they are free colours now.
                static const std::map<std::string, unsigned> old = {{"jacket-black", 0x1a1a1c}, {"jacket-denim", 0x3c5a8c},
                                                                    {"jacket-red", 0x9a1e24}, {"jacket-white", 0xdcdcde},
                                                                    {"jacket-silver", 0xa8acb8}};
                if (findItem(parts[1]))
                    jacket = parts[1];
                else if (old.count(parts[1]))
                    oldJacket = old.at(parts[1]);
            }
            else if (k == "story" && parts.size() > 1)
                storySeen = std::atoi(parts[1].c_str());
            else if (k == "award" && parts.size() > 1)
                achievements.insert(parts[1]);
            else if (k == "record" && parts.size() > 1)
                ownRecord = parts[1] == "1";
            else if (k == "stats" && parts.size() > 3)
                bestStreak = std::atoi(parts[1].c_str()), fullCombos = std::atoi(parts[2].c_str()),
                secondsPlayed = std::atof(parts[3].c_str());
            else if (k == "avatar" && parts.size() > 1)
                avatar = avatar::parse(parts[1]);
            else if (k == "pyro" && parts.size() > 1)
                pyro = parts[1] == "1";
            else if (k == "owned" && parts.size() > 1 && findItem(parts[1]))
                owned.insert(parts[1]);
            else if (k == "beaten" && parts.size() > 1)
                beaten.insert(std::stoi(parts[1]));
            else if (k == "duel" && parts.size() > 5 && !tiers.empty()) {
                tiers.back().rival = std::clamp(std::stoi(parts[1]), 0, 6);
                tiers.back().duel = {parts[2], parts[3], parts[4], std::stoi(parts[5])};
            }
            else if (k == "paid" && parts.size() > 2)
                paid[parts[1]] = std::stoi(parts[2]);
            else if (k == "tier" && parts.size() > 1) {
                Tier t;
                t.venue = std::clamp(std::stoi(parts[1]), 0, extraVenues[2]);
                tiers.push_back(t);
            } else if (k == "gig" && parts.size() > 4 && !tiers.empty()) {
                Gig g;
                g.folder = parts[1], g.name = parts[2], g.artist = parts[3], g.rating = std::stoi(parts[4]);
                tiers.back().songs.push_back(g);
            }
        } catch (const std::exception &) {
            // A damaged line is skipped; the rest of the career still loads.
        }
    }
    if (oldJacket && avatar.jacketColor == avatar::Avatar{}.jacketColor)
        avatar.jacketColor = oldJacket;
    active = !tiers.empty();
    // A version 2 career on Easy has no venues to gain: only harder ones are dealt again.
    if (staleFrom == 2 && difficulty == 0)
        staleFrom = 0;
    stale = staleFrom != 0;
    bool anyDuel = false;
    for (const auto &t : tiers)
        anyDuel = anyDuel || t.rival >= 0;
    if (!anyDuel) // a career from before duels existed
        assignDuels(tiers);
}

void Career::save(const fs::path &path) const {
    fs::path temp = path;
    temp += ".part";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out)
            throw std::runtime_error("Cannot save the career: " + path.string());
        out << "switch-hero career 3\n";
        if (bandMode)
            out << "mode\tband\n";
        for (const auto &[folder, stars] : bandStars)
            out << "bandstars\t" << field(folder) << '\t' << stars << '\n';
        out << "band\t" << field(band) << "\ndifficulty\t" << difficulty << "\ncash\t" << cash << "\nguitar\t" << guitar
            << "\njacket\t" << jacket << "\npyro\t" << (pyro ? 1 : 0) << "\navatar\t" << avatar::serialize(avatar) << "\nrecord\t" << (ownRecord ? 1 : 0)
            << "\nstats\t" << bestStreak << '\t' << fullCombos << '\t' << int(secondsPlayed) << "\nstory\t" << storySeen << '\n';
        for (const auto &a : achievements)
            out << "award\t" << a << '\n';
        for (const auto &id : owned)
            out << "owned\t" << id << '\n';
        for (int r : beaten)
            out << "beaten\t" << r << '\n';
        for (const auto &[folder, stars] : paid)
            out << "paid\t" << field(folder) << '\t' << stars << '\n';
        for (const auto &t : tiers) {
            out << "tier\t" << t.venue << '\n';
            for (const auto &g : t.songs)
                out << "gig\t" << field(g.folder) << '\t' << field(g.name) << '\t' << field(g.artist) << '\t' << g.rating
                    << '\n';
            if (t.rival >= 0)
                out << "duel\t" << t.rival << '\t' << field(t.duel.folder) << '\t' << field(t.duel.name) << '\t'
                    << field(t.duel.artist) << '\t' << t.duel.rating << '\n';
        }
        if (!out)
            throw std::runtime_error("Cannot save the career: " + path.string());
    }
    std::error_code ec;
    fs::remove(path, ec);
    fs::rename(temp, path);
}

int Career::stars(const Scores &scores, const Gig &gig) const {
    if (bandMode || ownRecord) {
        const auto it = bandStars.find(gig.folder);
        return it == bandStars.end() ? 0 : std::max(1, it->second);
    }
    const Record *r = scores.find(gig.folder, "Guitar", difficulty);
    return r ? std::max(1, r->stars) : 0;
}
bool Career::cleared(const Scores &scores, const Gig &gig) const { return stars(scores, gig) > 0; }
bool Career::encoreOpen(const Scores &scores, size_t tier) const {
    if (tier >= tiers.size() || !tierOpen(scores, tier))
        return false;
    const auto &songs = tiers[tier].songs;
    const size_t main = songs.size() > 1 ? songs.size() - 1 : songs.size();
    size_t done = 0;
    for (size_t i = 0; i < main; ++i)
        done += cleared(scores, songs[i]);
    return done >= std::min<size_t>(3, main);
}
bool Career::tierOpen(const Scores &scores, size_t tier) const {
    if (tier == 0)
        return !tiers.empty();
    if (tier >= tiers.size())
        return false;
    const auto &before = tiers[tier - 1];
    const auto &prev = before.songs;
    return !prev.empty() && tierOpen(scores, tier - 1) && cleared(scores, prev.back()) &&
           (before.rival < 0 || beaten.count(before.rival));
}
bool Career::duelOpen(const Scores &scores, size_t tier) const {
    if (tier < tiers.size() && tiers[tier].rival >= 0 && tiers[tier].songs.empty())
        return tierOpen(scores, tier); // the Inferno: nothing to play first
    return tier < tiers.size() && tiers[tier].rival >= 0 && tierOpen(scores, tier) && !tiers[tier].songs.empty() &&
           cleared(scores, tiers[tier].songs.back());
}
int Career::tierStars(const Scores &scores, size_t tier) const {
    int sum = 0;
    if (tier < tiers.size())
        for (const auto &g : tiers[tier].songs)
            sum += stars(scores, g);
    return sum;
}
int Career::totalStars(const Scores &scores) const {
    int sum = 0;
    for (size_t t = 0; t < tiers.size(); ++t)
        sum += tierStars(scores, t);
    return sum;
}
int Career::award(const Gig &gig, size_t tier, int earned) {
    int &already = paid[gig.folder];
    if (earned <= already)
        return 0;
    const int cashIn = (earned - already) * rate(tier);
    already = earned;
    cash += cashIn;
    return cashIn;
}
void Career::recordBand(const Gig &gig, int earned) {
    int &best = bandStars[gig.folder];
    best = std::max(best, earned);
}
int hostVenue(int rival) {
    switch (rival) {
    case 0: return 3;
    case 1: return 5;
    case 2: return 7;
    case 3: return infernoVenue;
    case 4: return extraVenues[0];
    case 5: return extraVenues[1];
    case 6: return extraVenues[2];
    default: return -1;
    }
}
int Career::duelPrize(int rival) {
    // By the order they are met: the club, festival and stadium, the three
    // bosses past it, and Lived at the very end.
    static const int prize[7] = {1500, 3000, 4500, 12000, 6000, 7500, 9000};
    return rival >= 0 && rival < 7 ? prize[rival] : 0;
}
void addFinalBoss(std::vector<Tier> &tiers, const Gig &song) {
    Tier t;
    t.venue = infernoVenue;
    t.rival = 3;
    t.duel = song;
    tiers.push_back(t);
}
int bandAverage(const std::vector<int> &stars) {
    if (stars.empty())
        return 0;
    int sum = 0;
    for (int s : stars)
        sum += s;
    return sum / int(stars.size());
}
bool Career::owns(const std::string &id) const {
    const Item *i = findItem(id);
    if (!i)
        return false;
    if (i->rival >= 0)
        return beaten.count(i->rival) > 0;
    return i->price == 0 || owned.count(id) || (i->kind >= Item::Top && i->kind <= Item::Cut && wearing(*this, *i));
}
bool Career::unlocked(const Scores &scores, const Item &item) const {
    if (item.rival >= 0)
        return beaten.count(item.rival) > 0;
    return totalStars(scores) >= item.stars;
}
} // namespace fret::career
