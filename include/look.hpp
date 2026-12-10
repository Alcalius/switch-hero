#pragma once
// Switch Hero's visual kit: a 2000s older-brother's-bedroom rock look built from
// baked procedural textures (grip tape, duct tape, brushed metal, fire), jewel
// gems ray-marched at start-up, and pre-rasterised TTF fonts. Everything draws
// in 1280x720 logical units.
#include "song.hpp"
#include <SDL.h>
#include <array>
#include <string>
#include <vector>

namespace fret::look {
constexpr int W = 1280, H = 720;
extern SDL_Renderer *renderer;

namespace ink {
// Mixtape palette: cream paper and ink on a warm dark ground, one highlighter yellow.
const SDL_Color white = {239, 230, 210, 255}, dim = {189, 179, 160, 255}, faint = {138, 129, 115, 255},
                acid = {255, 210, 63, 255}, blood = {200, 50, 43, 255}, crt = {255, 190, 110, 255},
                marker = {244, 239, 228, 255}, chrome = {239, 230, 210, 255}, steel = {239, 230, 210, 255},
                power = {90, 200, 255, 255}, paper = {239, 230, 210, 255}, paperLight = {246, 239, 223, 255},
                pencil = {207, 198, 180, 255}, rule = {110, 104, 94, 255}, ground = {27, 24, 21, 255},
                mint = {122, 211, 168, 255};
// Vinyl Edition accents: neon cyan and magenta, a stage gold, and the muted
// warm grey of small capitals labels.
const SDL_Color cyan = {41, 227, 255, 255}, magenta = {255, 79, 216, 255}, gold = {255, 210, 63, 255},
                label = {156, 147, 132, 255}, panelFill = {10, 9, 14, 218}, panelEdge = {239, 230, 210, 38};
}
// Fret lane colours (green, red, yellow, blue, orange, open) of the palette
// in use. setPalette() changes them.
extern std::array<SDL_Color, 6> lanes;
// Note colour palettes the player can pick from. The name is English and is
// translated for display.
struct Palette {
    const char *name;
    std::array<SDL_Color, 6> lanes;
};
const std::vector<Palette> &palettes();
// Recolours the gems, fret buttons, sustains and flames. Call on the main thread.
void setPalette(size_t index);
size_t currentPalette();
// Makes a palette's gems and fret buttons now, so switching to it mid-frame is
// free: split screen prepares each player's palette before the song starts,
// since fret buttons cannot be baked while a pane's viewport is set.
void preparePalette(size_t index);

void init(SDL_Renderer *r);
void rebuild(); // after SDL_RENDER_DEVICE_RESET / SDL_RENDER_TARGETS_RESET
void shutdown();

// Split-screen. Between setViewport() and clearViewport() everything still
// draws in the usual 1280x720 units; SDL scales and offsets it into that
// player's share of the screen, so no draw code needs to know it is in a split.
//
// The share is fitted with its aspect kept, so a two-player split is a pair of
// tall 640x720 panes with the 16:9 frame letterboxed inside each. That costs
// screen height, but it is the one layout where nothing is cropped away and
// every player sees an identical board.
//
// Anything that must cover the whole screen - the wall behind, and grade()
// above all - belongs outside the pair, or it is drawn once per player and the
// seams show.
void setViewport(size_t player, size_t players);
// Two players, full height: each tall pane shows the middle 640x720 of the
// 1280x720 frame at full size (centred on x = 640), clipped to the pane,
// instead of the whole frame letterboxed at half size. Boards drawn around
// the centre then get the screen's full height.
void setViewportTall(size_t player);
void clearViewport();
// Where player `p`'s pane sits, in screen units, for drawing the dividers.
SDL_FRect paneRect(size_t player, size_t players);

enum class Face { Stencil, Marker, Body };
enum class Align { Left, Center, Right };
struct Style {
    Face face = Face::Body;
    float size = 24;                  // cap-to-descender pixel size
    SDL_Color top = ink::white, bottom = ink::white; // vertical gradient
    SDL_Color outline{0, 0, 0, 0};
    float outlineWidth = 0;
    SDL_Color glow{0, 0, 0, 0};       // soft halo (black makes a drop shadow)
    float glowSpread = 1;
    float shear = 0;                  // italic slant
    float angle = 0;                  // degrees, around the anchor point
    float wobble = 0;                 // per-letter handwriting tilt, degrees
    float tracking = 0;
    Align align = Align::Left;
    float maxWidth = 0;               // truncate with "..." when set
};
float measure(const std::string &s, Face face, float size, float tracking = 0);
void text(float x, float y, const std::string &s, const Style &style);

// Drawing is batched (see look.cpp): call flush() before touching the renderer
// directly (render targets, SDL_RenderCopy, present, reading pixels).
void flush();
// Raw triangles through the batch; `t` may be null for flat colour.
void mesh(SDL_Texture *t, const std::vector<SDL_Vertex> &v, const std::vector<int> &idx);
// Primitives.
void rect(float x, float y, float w, float h, SDL_Color c);
void quad(SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FPoint d, SDL_Color ca, SDL_Color cb, SDL_Color cc,
          SDL_Color cd);
void quad(SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FPoint d, SDL_Color col);
void thickLine(float x1, float y1, float x2, float y2, float width, SDL_Color c);
void disc(float cx, float cy, float rx, float ry, SDL_Color inner, SDL_Color outer, int segments = 40);
void glow(float x, float y, float w, float h, SDL_Color c); // additive soft light
void softShadow(float x, float y, float w, float h, float alpha); // a blurred dark blot
SDL_Color mix(SDL_Color a, SDL_Color b, float t);
SDL_Color alpha(SDL_Color c, float a);
float hash01(uint32_t v);

// Set pieces.
void wall(double time, SDL_Color light); // grungy wall, CRT light, dust
// A concert hall behind split-screen boards: LED wall, sweeping beams, a crowd.
// Cheap: flat shapes and glows, drawn once behind every pane.
void concertHall(double time, double beat, bool crowd = true); // crowd off in split-screen
// The song backdrop (art: from blurredArtwork): scene 0 is that art with bokeh lights over it,
// 1 the lights alone, 2 the art up front with a few lights. Without art it is
// always the lights.
void songBackdrop(int scene, SDL_Texture *art, const std::array<SDL_Color, 3> &palette, uint32_t seed, double time,
                  double beat);
// Vignette, scanlines and film grain over the finished frame. Call last, once,
// after every other draw: the grade has to fall across the whole image for it to
// look like one photograph instead of stacked layers.
void grade(double time);
// Turns the film grain inside grade() off. It is the most expensive part of the
// pass - around fifteen tiled fullscreen blits a frame - and the cheapest of the
// three to lose, so it is the first thing to drop when frames are tight.
void setGrain(bool on);
void tape(float cx, float cy, float w, float h, float angleDeg, float shade = 1);
void plate(float x, float y, float w, float h); // dark warm panel (light text on it)
// A J-card: a cream paper card with a soft drop shadow (dark text on it).
void card(float x, float y, float w, float h, SDL_Color paper = ink::paper);
// A highlighter swipe behind a selected row.
void highlight(float x, float y, float w, float h, SDL_Color c = ink::acid);
void burnedCd(float cx, float cy, float r, double time);
// Album art, if the song folder ships any. Decoding touches no SDL state, so
// it can run on a loader thread; uploading must happen on the main thread.
struct Image {
    int w = 0, h = 0;
    std::vector<Uint8> rgba;
};
Image decodeArtwork(const fs::path &folder);
// Three bright colours for lights, from the art's most colourful hues; one of a
// few preset palettes, chosen by seed, when the art is empty or grey.
std::array<SDL_Color, 3> artPalette(const Image &img, uint32_t seed);
// A tiny, blurred copy of the art for the song backdrop; null for an empty image.
SDL_Texture *blurredArtwork(const Image &img);
// A JPEG or PNG in memory, scaled down to at most 512 px a side. Empty on failure.
Image decodeImage(const std::string &bytes, int maxSide = 512);
SDL_Texture *uploadArtwork(const Image &image); // null for an empty image
SDL_Texture *loadArtwork(const fs::path &folder);
// A picture from the assets folder (such as "menu/logo.png"), loaded once and
// kept; null when it is missing. picture() draws one at (x, y), at its own
// size unless w and h are given.
SDL_Texture *assetImage(const std::string &relative);
// Lets a picture go (its texture is freed); the next use loads it again.
void dropPicture(const std::string &relative);
void picture(const std::string &relative, float x, float y, float w = -1, float h = -1, SDL_Color mod = {255, 255, 255, 255});
// The main menu's turntable, pre-drawn in perspective, with its record
// spinning and its tonearm lifting, swinging in and playing on an 18 s loop.
// A page's entrance: what is drawn from now on is moved right by dx and drawn
// at `alpha` (1 and 0 to stop), except inside a StillScope: backdrops and the stage.
void setEntrance(float dx, float alpha);
struct StillScope {
    StillScope();
    ~StillScope();
    StillScope(const StillScope &) = delete;
    StillScope &operator=(const StillScope &) = delete;
};
// The menu's turntable, moved by (dx, dy), its record raised by recordDy (negative
// is up) and turned to spinAngle radians (or at 33 1/3 rpm by `time` when below 0).
void turntable(double time, float dy = 0, float dx = 0, float recordDy = 0, double spinAngle = -1);
// Any texture through the batch, stretched to the rectangle.
void texture(SDL_Texture *t, float x, float y, float w, float h, SDL_Color mod = {255, 255, 255, 255});
// The bytes of a file from the assets folder (RomFS on the console); empty when missing.
std::vector<Uint8> assetBytes(const std::string &relative);
void photo(SDL_Texture *art, float cx, float cy, float size, float angleDeg, float shade = 1);
void sticker(float cx, float cy, float r, float angleDeg, SDL_Color fill, const std::string &label);
void star(float cx, float cy, float r, float angleDeg, SDL_Color fill, SDL_Color edge);
// A rounded rectangle; with an edge colour, a one-pixel border around it.
void roundRect(float x, float y, float w, float h, float r, SDL_Color fill, SDL_Color edge = {0, 0, 0, 0});
// The Vinyl Edition panel: dark glass with a faint warm border.
void panel(float x, float y, float w, float h, float r = 8);
// A band between radii r0 and r1 from angle a0 to a1 (radians, 0 = right,
// clockwise on screen), with round-free flat ends.
void arc(float cx, float cy, float r0, float r1, float a0, float a1, SDL_Color c);
// A bar track with a rounded fill from 0 to `fill` (0..1), lit in `c`.
void progressBar(float x, float y, float w, float h, float fill, SDL_Color c, SDL_Color c2 = {0, 0, 0, 0});
void button(float x, float y, const std::string &glyph, const std::string &label); // controller hint
// The same hint as a fret-coloured button, for guitar controls.
void fretButton(float x, float y, size_t lane, const std::string &label);
void ledMeter(float x, float y, float w, float h, int segments, float fill, bool active, double time);
// Rock meter: a vertical red/amber/green gauge with a chrome needle.
void rockMeter(float x, float y, float w, float h, float value, double time, bool danger);

// Highway pieces.
enum GemStyle { GemNormal, GemHopo, GemStar, GemStarHopo, GemStyles };
constexpr size_t PowerColor = 5;
// Top face centre at (x, y) with face width w.
// `squash` flattens it vertically: gems further up the highway are seen at a
// shallower angle, so they are drawn a little flatter than the near ones.
void gem(size_t color, GemStyle style, float x, float y, float w, Uint8 alpha, float squash = 1);
// Uploads every gem texture now (waiting for the background render if needed),
// so none is created mid-song. Call while a song or the calibration loads.
void prepareGems();
// Renders the gems and writes them for assets/gems.bin (a desktop tool: the
// game loads that file instead of rendering at every launch).
void bakeGems(const std::string &path);
// Whether assets/gems.bin still matches the renderer; `problem` says why not.
bool checkGems(std::string &problem);
// `hitFlash` runs 1 to 0 just after a note is hit on this fret.
void receptor(size_t lane, float x, float y, float w, bool pressed, bool power, float hitFlash = 0);
// Highway surfaces. Each tiles along the board, so it scrolls with the notes.
enum class Board {
    GripTape, Rosewood, Synthwave, Pastel, Hellfire, DiamondPlate, CarbonFiber, Thunderstorm, ToxicWaste, Zebra,
    Checkerboard, Nebula, Frostbite
};
constexpr int BoardCount = 13;
// One strip of highway surface: corners clockwise from the far left, texture
// rows v0 to v1 (0 to 1), multiplied by tint.
// Paints a highway surface now instead of on its first draw.
void prepareBoard(Board surface);
void board(Board surface, const std::array<SDL_FPoint, 4> &corners, float v0, float v1, SDL_Color tint);
struct Fire {
    float x;
    int lane;
    double age; // seconds since the note was hit
    bool sustain;
    uint32_t seed;
    int tier = 0; // hit timing, 1 good to 3 perfect; bigger bursts for tighter hits
};
void fire(const Fire &f, float strike, double time, bool power);
} // namespace fret::look
