#pragma once
#include "avatar.hpp"
// Career mode: the band's climb from a garage to a stadium.
//
// Setlists are built from the player's own library, easiest charts first, and
// split into eight venues of four songs plus an encore. Clearing three songs of
// a venue opens its encore; clearing the encore opens the next venue. New stars
// earn the band cash for the shop, which sells looks for the stage. Stars come
// from the same scores.cfg records Quickplay keeps, so a song already beaten in
// Quickplay at the career's difficulty counts.
#include "scores.hpp"
#include "song.hpp"
#include <map>
#include <set>
#include <string>
#include <vector>

namespace fret::career {

struct Venue {
    const char *name;  // English; translated for display
    const char *blurb; // one line of story
    int capacity;      // shown on the venue card
};
// Eight venues in career order, then the Inferno (the final boss's lair,
// where only Lived plays), then three venues past the stadium that harder
// careers add, one per step of difficulty: the harbour barge (Medium), the
// glacier festival (Hard) and the orbital arena (Expert), each with a boss.
const std::vector<Venue> &venues();
// Playable songs a career needs: enough for all eight venues, three songs each.
constexpr int minimumSongs = 24;
constexpr int infernoVenue = 8;
constexpr int extraVenues[3] = {9, 10, 11};
// The venue a rival waits at, or -1.
int hostVenue(int rival);

struct Gig { // one song of a setlist
    std::string folder, name, artist;
    int rating = -1; // how hard the chart is to play (chartWeight x 100), -1 when unknown
};
struct Tier {
    int venue = 0;
    std::vector<Gig> songs; // the last one is the encore
    int rival = -1;         // a duel after the encore at the big venues (duel.hpp), or -1
    Gig duel;               // the song of that duel
};

struct Career;
struct Item {
    const char *id, *name; // name in English; translated for display
    // Guitar and Jacket are colours (career.guitar / career.jacket); the rest
    // dress the guitarist (career.avatar), Stage switches the fire columns.
    enum Kind {
        Guitar, Jacket, Stage, Top, Pants, Shoes, Shape, Finish, Hair, Dye, Head, Glasses, Cut, Board, Notes,
        TopStyle, ShoeStyle, Neck, Eyes, Mouth, Beard,
        PantsStyle, Top2, Pants2, Shoes2, HeadColor, JacketColor
    } kind;
    int price;
    unsigned color; // 0xRRGGBB where the item has a colour
    int value = 0;  // the style it sets: a shape, finish, hair style, headwear, glasses, jacket cut, highway or palette
    int stars = 0;  // career stars needed before it can be bought
    int rival = -1; // a prize: free once this rival is beaten, never sold
};
const std::vector<Item> &shop();
// A colour row in the shop rather than something to buy: Top, Top2, JacketColor,
// Pants, Pants2, Shoes, Shoes2, HeadColor and Dye pick from avatar::palette
// (the hair from avatar::hairTones), free.
bool isSwatch(const Item &item);
// Whether a colour row applies to the look as it is (a pattern colour needs a
// pattern, a hat colour a hat...).
bool swatchShown(const Career &career, const Item &item);
// The colour a row shows now, and painting it: `step` moves along the palette.
unsigned swatchColour(const Career &career, const Item &item);
void stepSwatch(Career &career, const Item &item, int step);
// The jacket's colour: the prize jacket worn, or the colour picked for it.
unsigned jacketColour(const Career &career);
const Item *findItem(const std::string &id);
// The shop's sections and the categories in each, in screen order.
struct ShopCategory {
    const char *name;               // English; translated for display
    std::vector<Item::Kind> kinds;  // what it lists
};
struct ShopSection {
    const char *name;
    std::vector<ShopCategory> categories;
};
const std::vector<ShopSection> &shopSections();
// Whether the guitarist wears or plays this item now, and putting it on.
// Highways and note colours are settings, not part of the look: wearing()
// is false for them and wear() leaves them alone.
bool wearing(const Career &career, const Item &item);
void wear(Career &career, avatar::Avatar &look, const Item &item);

struct Career {
    bool active = false;
    // A band career (two to four players): stars come from the band's own
    // record below instead of scores.cfg, and the Inferno waits at the end.
    bool bandMode = false;
    std::map<std::string, int> bandStars; // best band stars per song folder
    std::string band;
    int difficulty = 1; // 0 Easy .. 3 Expert
    std::vector<Tier> tiers;
    int cash = 0;
    std::map<std::string, int> paid; // stars already paid out, per song folder
    std::set<std::string> owned;     // shop item ids
    std::set<int> beaten;            // rivals beaten in a duel
    std::string guitar = "guitar-teal", jacket; // jacket: a prize jacket's id, or empty for avatar.jacketColor
    bool pyro = false; // fire columns bought and switched on
    avatar::Avatar avatar; // the player's guitarist
    // Careers in save slots keep their own stars (in bandStars) instead of
    // reading scores.cfg, so two tapes never share progress.
    bool ownRecord = false;
    // Stats for the save slot screen and the band book.
    int bestStreak = 0, fullCombos = 0;
    std::set<std::string> achievements; // ids from achievementList()
    int storySeen = -1;                 // the furthest venue whose story note was read
    double secondsPlayed = 0;
    bool stale = false; // setlists from before they were ordered by the charts themselves
    int staleFrom = 0;  // the save's version when stale: 1 unordered, 2 before the extra venues

    void load(const fs::path &path);
    void save(const fs::path &path) const;

    // Stars for one gig at the career's difficulty: 0 when never cleared.
    int stars(const Scores &scores, const Gig &gig) const;
    bool cleared(const Scores &scores, const Gig &gig) const;
    bool tierOpen(const Scores &scores, size_t tier) const;
    bool encoreOpen(const Scores &scores, size_t tier) const;
    // The duel opens with the encore cleared; beating it opens the next venue.
    bool duelOpen(const Scores &scores, size_t tier) const;
    static int duelPrize(int rival);
    // Keeps the band's best stars for a gig (band careers only).
    void recordBand(const Gig &gig, int stars);
    int tierStars(const Scores &scores, size_t tier) const;
    int totalStars(const Scores &scores) const;
    // Pays for stars not paid before, at this venue's rate. Returns the cash earned.
    int award(const Gig &gig, size_t tier, int stars);
    static int rate(size_t tier) { return 120 + 90 * int(tier); } // cash per new star
    bool owns(const std::string &id) const;
    // Whether an item can be had yet: enough stars, and its rival beaten for a prize.
    bool unlocked(const Scores &scores, const Item &item) const;
};

// Awards for milestones, each paying a little cash.
struct Achievement {
    const char *id, *name, *how; // English; translated for display
    int cash;
};
const std::vector<Achievement> &achievementList();
// A short note from the venue's promoter, shown when the venue opens.
const char *storyNote(int venue);

// How hard a chart is to play, from the notes themselves rather than the
// charter's own rating, which no two charters agree on: notes per second over
// the song, its densest four seconds, and how many notes are chords.
double chartWeight(const Track &track);
// Setlists from the library, as a ladder: each song is weighed on the guitar
// chart it will actually be played on at `difficulty` and the songs are dealt,
// lightest first, into up to eight venues, plus one more venue past the
// stadium for each step of difficulty above Easy (when the library is big
// enough). Songs without a chart at that
// difficulty are left out while there are enough others (they would be played
// on a harder one). Songs whose chart cannot be read fall back to song.ini.
// `exact`, when given, receives how many songs have a guitar chart at that difficulty.
std::vector<Tier> buildSetlists(const std::vector<std::pair<fs::path, std::pair<std::string, std::string>>> &songs,
                                int difficulty, size_t *exact = nullptr);
// New songs for a career's setlists: every song whose folder is not in `keep`
// is swapped for one of `songs` of about the same weight, so each venue keeps
// its intensity. The Inferno keeps its song; an unbeaten rival's duel moves to
// the venue's new encore. Returns how many songs changed.
int reshuffle(std::vector<Tier> &tiers, const std::vector<std::pair<fs::path, std::pair<std::string, std::string>>> &songs,
              int difficulty, const std::set<std::string> &keep, const std::set<int> &beaten, unsigned seed);
// A guitar difficulty from a folder's song.ini, or -1.
int ratingOf(const fs::path &folder);
// Gives the venues that host a duel (the club, the festival, the stadium and
// the venues past it) their rival, fighting over the venue's encore. Old
// careers get them on load.
void assignDuels(std::vector<Tier> &tiers);
// The last stop of a band career and of an Expert career: the Inferno, where
// the final boss (duel::finalBoss) plays `song`. Appended after the last venue.
void addFinalBoss(std::vector<Tier> &tiers, const Gig &song);
// The band's stars for a song: the average of everyone's, rounded down, so the
// whole band has to play well for a good result.
int bandAverage(const std::vector<int> &stars);
// An original band name, picked by `seed`.
std::string bandName(unsigned seed);
} // namespace fret::career
