#pragma once
// The player's guitarist as a chibi toy figure. The figure is ray-marched
// offline (tools/chibi_bake.cpp) into separate pieces - body, head, every hair
// style, hat, pair of glasses, jacket and guitar, and the arms for each frame of
// the strumming loop - each piece lit in white with its depth kept per pixel.
// At run time compose() stacks the pieces the avatar wears by depth and paints
// them with the avatar's colours, so any combination costs one composite.
#include "avatar.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace fret::chibi {

// What paints a pixel: avatar colours first, fixed colours after.
enum Slot : uint8_t {
    Skin, Hair, Top, Jacket, Sleeve, Pants, Shoes, HeadColor, GuitarBody, Ink, Blush, White, Sole, Lace, Metal, Dark, Gold,
    Wood, Fretboard, Guard, Lens, Accent, Accent2, Glow, Mouth, Skirt, Slots
};

// One baked piece. Pixels are 8 bytes: depth (u16, larger is nearer), light,
// highlight, slot, coverage, and two bytes of guitar-body coordinates.
struct Layer {
    std::string name;
    int frame = -1; // the loop frame it belongs to; -1 in every frame
    int x = 0, y = 0, w = 0, h = 0;
    std::vector<uint8_t> px;
};

struct Pack {
    static constexpr uint32_t Version = 1;
    int w = 0, h = 0, frames = 0;
    float footX = 0, footY = 0; // the point between the feet, in pixels
    float worldPerPx = 0;      // figure units per pixel, to size it on stage
    std::vector<float> bodyDy, headDy; // per frame: the bounce, and the head's nod on top of it
    std::vector<Layer> layers;
};

std::vector<uint8_t> encode(const Pack &pack);
bool decode(const std::vector<uint8_t> &bytes, Pack &pack);

// The colours not on the avatar itself: the guitar and jacket bought in the shop.
struct Colours {
    unsigned guitar = 0x1f9e99, jacket = 0x1a1a1c;
};

// Paints one frame of the figure wearing `look` into out (w*h RGBA8, straight alpha).
void compose(const Pack &pack, const avatar::Avatar &look, const Colours &colours, int frame, uint32_t *out);
} // namespace fret::chibi
