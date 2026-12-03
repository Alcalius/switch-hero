#include "audio.hpp"
#include "background.hpp"
#include "stage.hpp"
#include "career.hpp"
#include "duel.hpp"
#include "calibration.hpp"
#include "clock.hpp"
#include "downloader.hpp"
#include "ftp.hpp"
#include "game.hpp"
#include "guitar_input.hpp"
#include "lang.hpp"
#include "library.hpp"
#include "look.hpp"
#include "platform.hpp"
#include "scores.hpp"
#include "video.hpp"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <fstream>
#include <future>
#include <iostream>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <cstdio>
#include <sstream>
#include <ctime>
#include <vector>
#ifndef SWITCH_HERO_VERSION
#define SWITCH_HERO_VERSION "dev"
#endif
#ifdef __SWITCH__
#include <switch.h>
#endif

using namespace fret;
using namespace fret::look;
using fret::lang::tr;
namespace {
using look::Align;
using look::Face;
using look::Style;

// Headings in Archivo Black: flat ink, no chrome gradient or slant. `bottom` is
// kept for the call sites; the mixtape look prints in one colour.
Style stencil(float size, SDL_Color top = ink::chrome, SDL_Color bottom = ink::steel) {
    (void)bottom;
    Style s;
    s.face = Face::Stencil, s.size = size, s.top = s.bottom = top;
    s.outline = {0, 0, 0, 140}, s.outlineWidth = std::max(1.0f, size / 40);
    return s;
}
Style marker(float size, SDL_Color c = ink::marker, float angle = 0) {
    Style s;
    s.face = Face::Marker, s.size = size, s.top = s.bottom = c, s.angle = angle, s.wobble = 1.2f;
    return s;
}
// The largest size up to `size` at which `s` fits in `width`, for numbers that
// keep growing, like a score.
float fitSize(const std::string &s, const Style &style, float width) {
    const float w = measure(s, style.face, style.size, style.tracking) + style.outlineWidth * 2;
    return w > width ? style.size * width / w : style.size;
}
Style body(float size, SDL_Color c = ink::white) {
    Style s;
    s.face = Face::Body, s.size = size, s.top = s.bottom = c;
    return s;
}
// 1234567 -> "1,234,567" ("1.234.567" in Portuguese)
std::string grouped(int n) {
    std::string digits = std::to_string(std::abs(n)), out;
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i && (digits.size() - i) % 3 == 0)
            out += lang::portuguese() ? '.' : ',';
        out += digits[i];
    }
    return (n < 0 ? "-" : "") + out;
}
std::string timeText(double t) {
    int sec = std::max(0, int(t));
    return std::to_string(sec / 60) + ":" + (sec % 60 < 10 ? "0" : "") + std::to_string(sec % 60);
}
uint64_t bit(int b) { return uint64_t(1) << b; }
struct Settings {
    // Two layouts, so switching controller mode never loses the other one's
    // buttons. The pad starts on L, ZL, R, ZR, B; the guitar on the patched
    // MissionControl's transport. Both put star power on X and open notes on A.
    Controls pad{{SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 32, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, 33,
                  SDL_CONTROLLER_BUTTON_A},
                 3,
                 1};
    Controls guitar{};
    Controls &controls() { return wiiGuitar ? guitar : pad; }
    const Controls &controls() const { return wiiGuitar ? guitar : pad; }
    // A shorter lookahead puts fewer notes on the board at once; 1.8s packed
    // dense charts in far tighter than they could be read.
    double audioMs = 0, videoMs = 0, travel = 1.2;
    bool gamepad = true;
    bool wiiGuitar = false;
    bool noFail = false;
    bool lefty = false;
    bool timingOverlay = false; // frame timing read-out, for checking pacing on the console
    // Film grain is the most expensive third of look::grade() and the cheapest
    // to lose. Split-screen multiplies everything else on screen, so this is
    // the first switch to reach for when frames drop.
    bool filmGrain = true;
    bool stage = true; // the band, lights and crowd behind the highway
    int sortMode = 0;           // song list order: 0 title, 1 artist, 2 best stars
    int hitWindow = 1;          // 0 strict, 1 normal, 2 lenient
    // Volumes run 0 to 10.
    int musicVolume = 10, sfxVolume = 8;
    int menuMusic = 6; // the menus' background loop, 0 (off) to 10
    bool welcomed = false; // the first-run guide has been seen
    // The last part and difficulty played, so the next song opens on them, and
    // the folder of the last song, so the list opens where it was left.
    int part = 0, difficulty = 3;
    std::string lastSong;
    // A lang::Language, or -1 until the player picks one on first start.
    int language = -1;
    // Indexes into highwayThemes and look::palettes().
    int highway = 0, palette = 0;
    bool rumble = true;
    bool hitRatings = true; // the PERFECT / GREAT / GOOD pop-up over the strike line
    // A song's video.webm behind the highway. Off by default: decoding video
    // is the heaviest thing the game can ask of the console.
    bool backgroundVideo = false;
    bool lyrics = true; // the sung line over the far end of the highway, for songs that chart one
    void load(const fs::path &path) {
        std::ifstream f(path);
        std::string line;
        // Clamped as a double first: converting an out-of-range double to int
        // is undefined, and a damaged file must not be able to trigger that.
        auto whole = [](double v, int lo, int hi) { return int(std::clamp(v, double(lo), double(hi))); };
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r')
                line.pop_back(); // a file edited on Windows
            std::istringstream in(line);
            std::string k;
            if (!(in >> k))
                continue;
            if (k == "last_song") {
                // A folder name, spaces and all: the rest of the line.
                std::getline(in >> std::ws, lastSong);
                continue;
            }
            double v;
            if (!(in >> v) || !std::isfinite(v))
                continue;
            if (k == "language")
                language = whole(v, 0, lang::Count - 1);
            if (k == "highway")
                highway = whole(v, 0, 99); // clamped to the real lists after loading
            if (k == "palette")
                palette = whole(v, 0, 99);
            if (k == "lefty")
                lefty = v != 0;
            if (k == "timing_overlay")
                timingOverlay = v != 0;
            if (k == "hit_ratings")
                hitRatings = v != 0;
            if (k == "rumble")
                rumble = v != 0;
            if (k == "film_grain")
                filmGrain = v != 0;
            if (k == "background_video")
                backgroundVideo = v != 0;
            if (k == "lyrics")
                lyrics = v != 0;
            if (k == "stage")
                stage = v != 0;
            if (k == "sort_mode")
                sortMode = whole(v, 0, 2);
            if (k == "hit_window")
                hitWindow = whole(v, 0, 2);
            if (k == "music_volume")
                musicVolume = whole(v, 0, 10);
            if (k == "sfx_volume")
                sfxVolume = whole(v, 0, 10);
            if (k == "menu_music")
                menuMusic = whole(v, 0, 10);
            if (k == "welcomed")
                welcomed = v != 0;
            if (k == "audio_ms")
                audioMs = std::clamp(v, -500.0, 500.0);
            if (k == "video_ms")
                videoMs = std::clamp(v, -500.0, 500.0);
            if (k == "travel")
                travel = std::clamp(v, 0.75, 3.0);
            if (k == "wii_guitar")
                wiiGuitar = v != 0;
            if (k == "gamepad")
                gamepad = v != 0;
            if (k == "no_fail")
                noFail = v != 0;
            if (k == "part")
                part = whole(v, 0, 4);
            if (k == "difficulty")
                difficulty = whole(v, 0, 3);
            // Checked as a whole below: a damaged layout goes back to its default.
            for (auto [prefix, c] : {std::pair{"", &pad}, std::pair{"guitar_", &guitar}}) {
                if (v < 0 || v > 33 || int(v) != v)
                    break;
                for (int i = 0; i < 5; ++i)
                    if (k == prefix + std::string("fret") + std::to_string(i))
                        c->frets[size_t(i)] = int(v);
                if (k == prefix + std::string("star"))
                    c->star = int(v);
                if (k == prefix + std::string("open"))
                    c->open = int(v);
            }
        }
        if (!controlsValid(pad))
            pad = Settings{}.pad;
        if (!controlsValid(guitar))
            guitar = Settings{}.guitar;
    }
    void save(const fs::path &path) {
        std::ofstream f(path);
        if (!f)
            throw std::runtime_error("Cannot save settings: " + path.string());
        f << "audio_ms " << audioMs << "\nvideo_ms " << videoMs << "\ntravel " << travel << "\ngamepad "
          << gamepad << "\nwii_guitar " << wiiGuitar << "\nno_fail " << noFail << "\npart " << part
          << "\ndifficulty " << difficulty << "\nlefty " << lefty << "\ntiming_overlay " << timingOverlay
          << "\nfilm_grain " << filmGrain << "\nstage " << stage
          << "\nsort_mode " << sortMode << "\nhit_window " << hitWindow << "\nmusic_volume " << musicVolume
          << "\nsfx_volume " << sfxVolume << "\nmenu_music " << menuMusic << "\nwelcomed " << welcomed << "\nhighway " << highway << "\npalette " << palette << "\nrumble " << rumble
          << "\nhit_ratings " << hitRatings << "\nbackground_video " << backgroundVideo << "\nlyrics " << lyrics << '\n';
        if (language >= 0)
            f << "language " << language << '\n';
        if (!lastSong.empty())
            f << "last_song " << lastSong << '\n';
        for (auto [prefix, c] : {std::pair{"", &pad}, std::pair{"guitar_", &guitar}}) {
            for (int i = 0; i < 5; ++i)
                f << prefix << "fret" << i << ' ' << c->frets[size_t(i)] << '\n';
            f << prefix << "star " << c->star << '\n' << prefix << "open " << c->open << '\n';
        }
    }
};
std::string bindingName(int n) {
#ifdef __SWITCH__
    if (n == 0)
        return "B";
    if (n == 1)
        return "A";
    if (n == 2)
        return "Y";
    if (n == 3)
        return "X";
    if (n == 9)
        return "L";
    if (n == 10)
        return "R";
    if (n == 32)
        return "ZL";
    if (n == 33)
        return "ZR";
#else
    if (n == 0)
        return "SOUTH";
    if (n == 1)
        return "EAST";
    if (n == 2)
        return "WEST";
    if (n == 3)
        return "NORTH";
    if (n == 9)
        return "LB";
    if (n == 10)
        return "RB";
    if (n == 32)
        return "LT";
    if (n == 33)
        return "RT";
#endif
    if (n == 4)
        return "MINUS";
    if (n == 7)
        return "LS";
    if (n == 8)
        return "RS";
    if (n == 11)
        return "UP";
    if (n == 12)
        return "DOWN";
    if (n == 13)
        return "LEFT";
    if (n == 14)
        return "RIGHT";
    return "BTN " + std::to_string(n);
}
class Controller {
  public:
    // Player one is index 0 everywhere. Two to four only exist docked.
    static constexpr size_t maxPlayers = 4;

  private:
    SDL_GameController *pad[maxPlayers] = {};
#ifdef __SWITCH__
    // Buttons are sampled on their own thread about once a millisecond, so a
    // press is timed when it arrives rather than rounded to the next frame
    // (up to 16.7 ms late). The controller's own report rate still applies.
    struct Snapshot {
        // Player one is index 0 and keeps the handheld pad, so single player is
        // untouched by multiplayer existing. Two to four are docked-only.
        uint64_t standard[maxPlayers] = {};
        bool standardOn[maxPlayers] = {};
        uint32_t standardStyle[maxPlayers] = {};
        uint64_t guitar = 0;
        bool guitarOn = false;
        uint32_t guitarStyle = 0;
        // Whammy sources: each pad's further-pushed stick, and the guitar's bar,
        // which the MissionControl patch sends as right stick X. Both 0 to 1.
        float standardStick[maxPlayers] = {}, guitarWhammy = 0;
    };
    PadState nx[maxPlayers]{}, nxGuitar{};
    std::thread poller;
    std::atomic<bool> stopping{false};
    std::mutex mutex;
    Snapshot snap;
    // Earliest press per player not yet handed to a frame. One shared stamp
    // would hand player one's press time to player two's judgement and put
    // every one of their notes off by however far apart the two presses were.
    double pressAt[maxPlayers];
    bool guitarInput = false, guitarConnected = false;
    static double seconds() { return double(SDL_GetPerformanceCounter()) / SDL_GetPerformanceFrequency(); }
    void poll() {
        // The buttons the game reads; stick directions are left out so a
        // drifting stick cannot stamp a press that never happened.
        const uint64_t watched = HidNpadButton_A | HidNpadButton_B | HidNpadButton_X | HidNpadButton_Y |
                                 HidNpadButton_L | HidNpadButton_R | HidNpadButton_ZL | HidNpadButton_ZR |
                                 HidNpadButton_Plus | HidNpadButton_Minus | HidNpadButton_Up | HidNpadButton_Down |
                                 HidNpadButton_Left | HidNpadButton_Right | HidNpadButton_StickL | HidNpadButton_StickR;
        // Off the main thread's core; the audio mixer prefers core 2, so try 1 first.
        // One step above the main thread, so background work sharing the core
        // (chart loads, scans) can never keep it from sampling the buttons,
        // even if lowering that work's own priority did not take.
        svcSetThreadPriority(CUR_THREAD_HANDLE, 0x2B);
        u64 cores = 0;
        if (R_SUCCEEDED(svcGetInfo(&cores, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0)))
            for (int core : {1, 2})
                if (cores & BIT(core)) {
                    svcSetThreadCoreMask(threadGetCurHandle(), core, u32(BIT(core)));
                    break;
                }
        uint64_t previous[maxPlayers] = {};
        while (!stopping) {
            for (size_t p = 0; p < maxPlayers; ++p)
                padUpdate(&nx[p]);
            padUpdate(&nxGuitar);
            Snapshot s;
            for (size_t p = 0; p < maxPlayers; ++p) {
                s.standard[p] = padGetButtons(&nx[p]);
                s.standardOn[p] = padIsConnected(&nx[p]);
                s.standardStyle[p] = padGetStyleSet(&nx[p]);
            }
            s.guitar = padGetButtons(&nxGuitar);
            s.guitarOn = padIsConnected(&nxGuitar);
            s.guitarStyle = padGetStyleSet(&nxGuitar);
            auto deflection = [](HidAnalogStickState st) {
                return std::min(1.0f, std::hypot(float(st.x), float(st.y)) / JOYSTICK_MAX);
            };
            for (size_t p = 0; p < maxPlayers; ++p)
                s.standardStick[p] = std::max(deflection(padGetStickPos(&nx[p], 0)), deflection(padGetStickPos(&nx[p], 1)));
            s.guitarWhammy = std::clamp(float(padGetStickPos(&nxGuitar, 1).x) / JOYSTICK_MAX, 0.0f, 1.0f);
            // Each player is stamped from their own rising edge. The separate No1
            // guitar pad is player one's, so it is folded into that pad alone.
            bool rising[maxPlayers];
            for (size_t p = 0; p < maxPlayers; ++p) {
                const uint64_t down = (s.standard[p] | (p == 0 ? s.guitar : 0)) & watched;
                rising[p] = (down & ~previous[p]) != 0;
                previous[p] = down;
            }
            const double t = seconds();
            {
                std::lock_guard<std::mutex> lock(mutex);
                snap = s;
                for (size_t p = 0; p < maxPlayers; ++p)
                    if (rising[p] && pressAt[p] < 0)
                        pressAt[p] = t;
            }
            svcSleepThread(1'000'000);
        }
    }
    // Rumble. On the console each controller layout has its own vibration
    // handles; a pulse goes to whichever layouts are connected.
    HidVibrationDeviceHandle handheldMotors[2]{}, dualMotors[2]{}, proMotors[1]{};
    bool motors = false;
    void vibrate(float low, float high) {
        const uint32_t style = [&] {
            std::lock_guard<std::mutex> lock(mutex);
            return snap.standardStyle[0] | snap.guitarStyle; // rumble is player one's
        }();
        HidVibrationValue v[2];
        for (auto &x : v)
            x = {low, 160, high, 320};
        if (style & HidNpadStyleTag_NpadHandheld)
            hidSendVibrationValues(handheldMotors, v, 2);
        if (style & HidNpadStyleTag_NpadJoyDual)
            hidSendVibrationValues(dualMotors, v, 2);
        if (style & HidNpadStyleTag_NpadFullKey)
            hidSendVibrationValues(proMotors, v, 1);
    }
#endif
    double rumbleUntil = 0;

  public:
    Controller() {
#ifdef __SWITCH__
        for (size_t p = 0; p < maxPlayers; ++p)
            pressAt[p] = -1;
        padConfigureInput(maxPlayers, HidNpadStyleSet_NpadStandard);
        // Player one keeps the default pad, which is handheld *and* No1, so
        // single player still works undocked exactly as before. The rest are
        // explicit controller ids, which only report when docked pads exist.
        padInitializeDefault(&nx[0]);
        static constexpr HidNpadIdType ids[] = {HidNpadIdType_No2, HidNpadIdType_No3, HidNpadIdType_No4};
        for (size_t p = 1; p < maxPlayers; ++p)
            padInitialize(&nx[p], ids[p - 1]);
        padInitialize(&nxGuitar, HidNpadIdType_No1);
        motors = R_SUCCEEDED(hidInitializeVibrationDevices(handheldMotors, 2, HidNpadIdType_Handheld,
                                                           HidNpadStyleTag_NpadHandheld));
        motors = R_SUCCEEDED(hidInitializeVibrationDevices(dualMotors, 2, HidNpadIdType_No1,
                                                           HidNpadStyleTag_NpadJoyDual)) || motors;
        motors = R_SUCCEEDED(hidInitializeVibrationDevices(proMotors, 1, HidNpadIdType_No1,
                                                           HidNpadStyleTag_NpadFullKey)) || motors;
        poller = std::thread([this] { poll(); });
#else
        connect();
#endif
    }
    ~Controller() { close(); }
    // Released before SDL_Quit so no SDL object outlives the library.
    void close() {
#ifdef __SWITCH__
        stopping = true;
        if (poller.joinable())
            poller.join();
#endif
        for (size_t p = 0; p < maxPlayers; ++p) {
            if (pad[p])
                SDL_GameControllerClose(pad[p]);
            pad[p] = nullptr;
        }
    }
    void connect() {
#ifndef __SWITCH__
        // Desktop opens up to four pads in joystick order, so split-screen can
        // be developed and played without a console.
        bool live = true;
        for (size_t p = 0; p < maxPlayers; ++p)
            if (!pad[p] || !SDL_GameControllerGetAttached(pad[p]))
                live = false;
        if (live)
            return;
        for (size_t p = 0; p < maxPlayers; ++p) {
            if (pad[p] && !SDL_GameControllerGetAttached(pad[p])) {
                SDL_GameControllerClose(pad[p]);
                pad[p] = nullptr;
            }
        }
        size_t slot = 0;
        for (int i = 0; i < SDL_NumJoysticks() && slot < maxPlayers; ++i) {
            if (!SDL_IsGameController(i))
                continue;
            while (slot < maxPlayers && pad[slot])
                ++slot;
            if (slot >= maxPlayers)
                break;
            SDL_JoystickID want = SDL_JoystickGetDeviceInstanceID(i);
            bool already = false;
            for (size_t p = 0; p < maxPlayers; ++p)
                if (pad[p] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad[p])) == want)
                    already = true;
            if (!already)
                pad[slot] = SDL_GameControllerOpen(i);
        }
#endif
    }
    // A buzz of `strength` (0 to 1) for `seconds`; update() ends it.
    void rumble(float strength, double seconds) {
        const double t = double(SDL_GetPerformanceCounter()) / SDL_GetPerformanceFrequency();
        rumbleUntil = t + seconds;
#ifdef __SWITCH__
        if (motors)
            vibrate(strength * .6f, strength);
#else
        if (pad[0])
            SDL_GameControllerRumble(pad[0], Uint16(strength * .6f * 0xffff), Uint16(strength * 0xffff),
                                     Uint32(seconds * 1000));
#endif
    }
    // Stops a finished buzz. Call once a frame.
    void updateRumble() {
        if (rumbleUntil <= 0)
            return;
        const double t = double(SDL_GetPerformanceCounter()) / SDL_GetPerformanceFrequency();
        if (t < rumbleUntil)
            return;
        rumbleUntil = 0;
#ifdef __SWITCH__
        if (motors)
            vibrate(0, 0);
#endif
    }
    // Live view of both input sources for the controller test panel.
    struct Probe {
        bool standard = false, guitar = false;
        uint32_t standardStyle = 0, guitarStyle = 0;
        uint64_t standardRaw = 0, guitarRaw = 0;
        std::string name;
    };
    Probe probe() {
        Probe p;
#ifdef __SWITCH__
        Snapshot s;
        {
            std::lock_guard<std::mutex> lock(mutex);
            s = snap;
        }
        p.standard = s.standardOn[0], p.guitar = s.guitarOn;
        p.standardStyle = s.standardStyle[0], p.guitarStyle = s.guitarStyle;
        p.standardRaw = s.standard[0], p.guitarRaw = s.guitar;
        p.name = p.guitar ? "player one npad" : "no player-one controller";
#else
        connect();
        p.standard = pad[0] != nullptr;
        p.name = pad[0] ? SDL_GameControllerName(pad[0]) : tr("no controller");
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b)
            if (pad[0] && SDL_GameControllerGetButton(pad[0], SDL_GameControllerButton(b)))
                p.standardRaw |= bit(b);
#endif
        return p;
    }
    bool connected(size_t player = 0) {
#ifdef __SWITCH__
        std::lock_guard<std::mutex> lock(mutex);
        if (player == 0 && guitarInput)
            return snap.guitarOn;
        return player < maxPlayers && snap.standardOn[player];
#else
        // Screenshots of the lobby: SWITCH_HERO_PADS=n pretends n pads are in.
        if (const char *fake = std::getenv("SWITCH_HERO_PADS"))
            return player < size_t(std::atoi(fake));
        return player < maxPlayers && pad[player] && SDL_GameControllerGetAttached(pad[player]);
#endif
    }
    // How many players have a pad reporting right now. The lobby uses this to
    // say what it is waiting for rather than silently refusing to start.
    size_t attached() {
        size_t n = 0;
        for (size_t p = 0; p < maxPlayers; ++p)
            if (connected(p))
                ++n;
        return n;
    }
    // `pressedAt` receives when this frame's earliest new press arrived, on the
    // now() clock, or stays negative when the input layer cannot say.
    // `whammy` receives the whammy bar or stick position, 0 at rest to 1.
    uint64_t read(bool wiiGuitar, bool playing, double *pressedAt = nullptr, size_t player = 0,
                  float *whammy = nullptr) {
        uint64_t out = 0;
        if (player >= maxPlayers) {
            if (pressedAt)
                *pressedAt = -1;
            return 0;
        }
#ifdef __SWITCH__
        Snapshot s;
        {
            // Buttons and the press stamp are taken together, so a press can
            // never land in one frame's buttons and the next frame's stamp.
            std::lock_guard<std::mutex> lock(mutex);
            s = snap;
            if (pressedAt)
                *pressedAt = pressAt[player];
            pressAt[player] = -1;
        }
        // Player one's guitar is read through its own No1 pad so it can be
        // isolated from the handheld controls. A guitar on seats two to four is
        // simply that seat's pad, and its buttons arrive through `standard`.
        const bool guitarHere = wiiGuitar && player == 0;
        guitarConnected = s.guitarOn;
        if (player == 0)
            guitarInput = exclusiveGuitarInput(guitarHere, playing, guitarConnected);
        if (whammy)
            *whammy = player == 0 && guitarInput ? s.guitarWhammy : s.standardStick[player];
        // Plus and Minus always answer from the normal controller.
        auto h = controllerButtons(guitarHere, playing, guitarConnected, s.standard[player],
                                   player == 0 ? s.guitar : 0,
                                   HidNpadButton_Plus | HidNpadButton_Minus);
        const std::pair<uint64_t, int> map[] = {
            {HidNpadButton_B, 0},      {HidNpadButton_A, 1},      {HidNpadButton_Y, 2},
            {HidNpadButton_X, 3},      {HidNpadButton_Minus, 4},  {HidNpadButton_Plus, 6},
            {HidNpadButton_StickL, 7}, {HidNpadButton_StickR, 8}, {HidNpadButton_L, 9},
            {HidNpadButton_R, 10},     {HidNpadButton_Up, 11},    {HidNpadButton_Down, 12},
            {HidNpadButton_Left, 13},  {HidNpadButton_Right, 14}, {HidNpadButton_ZL, 32},
            {HidNpadButton_ZR, 33}};
        for (auto [mask, b] : map)
            if (h & mask)
                out |= bit(b);
#else
        (void)wiiGuitar;
        (void)playing;
        if (pressedAt)
            *pressedAt = -1; // desktop presses are stamped from SDL events instead
        connect();
        if (whammy) {
            *whammy = 0;
            if (auto *p = pad[player])
                for (auto [x, y] : {std::pair{SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY},
                                    std::pair{SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY}})
                    *whammy = std::max(*whammy, std::min(1.0f, std::hypot(float(SDL_GameControllerGetAxis(p, x)),
                                                                         float(SDL_GameControllerGetAxis(p, y))) /
                                                                  32767.0f));
        }
        if (auto *p = pad[player]) {
            for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b)
                if (SDL_GameControllerGetButton(p, SDL_GameControllerButton(b)))
                    out |= bit(b);
            if (SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000)
                out |= bit(32);
            if (SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000)
                out |= bit(33);
        }
#endif
        return out;
    }
};
using Entry = LibraryEntry;
// A song read off the SD card away from the main thread: the parsed chart and
// the decoded cover, ready to install if the cursor is still on it.
struct Loaded {
    fs::path folder;
    std::unique_ptr<Song> song;
    std::string error;
    look::Image art;
};
// Where a song's preview starts: song.ini's preview_start_time, or 30% in,
// and never so late that less than ten seconds are left.
double previewPoint(const Song &song) {
    double at = song.duration * .3;
    if (auto it = song.metadata.find("preview_start_time"); it != song.metadata.end())
        try {
            if (const double ms = std::stod(it->second); ms > 0)
                at = ms / 1000;
        } catch (const std::exception &) {
        }
    return std::clamp(at, 0.0, std::max(0.0, song.duration - 10));
}
Loaded loadEntry(fs::path folder) {
    Loaded l;
    l.folder = std::move(folder);
    // The cover decodes on the other spare core while this thread parses the chart.
    auto art = std::async(std::launch::async, [folder = l.folder] {
        runInBackground();
        return look::decodeArtwork(folder);
    });
    try {
        l.song = std::make_unique<Song>(loadSong(l.folder));
    } catch (const std::exception &e) {
        // The list only peeked at metadata, so real problems surface here.
        l.error = e.what();
    }
    l.art = art.get();
    return l;
}
double longestSustain = 0;
std::string plainTitle(const std::string &s) {
    std::string result;
    bool tag = false;
    for (char c : s) {
        if (c == '<') tag = true;
        else if (c == '>') tag = false;
        else if (!tag) result += c;
    }
    return result;
}
double now() { return double(SDL_GetPerformanceCounter()) / SDL_GetPerformanceFrequency(); }
#ifdef __SWITCH__
// The system keyboard. Blocks until the player closes it; false on cancel.
bool askText(const char *guide, std::string &text) {
    SwkbdConfig kbd;
    if (R_FAILED(swkbdCreate(&kbd, 0)))
        return false;
    swkbdConfigMakePresetDefault(&kbd);
    swkbdConfigSetGuideText(&kbd, guide);
    swkbdConfigSetInitialText(&kbd, text.c_str());
    swkbdConfigSetStringLenMax(&kbd, 100);
    char out[512] = {};
    const Result rc = swkbdShow(&kbd, out, sizeof out);
    swkbdClose(&kbd);
    if (R_FAILED(rc))
        return false;
    text = out;
    return true;
}
#endif
// 1 right after an event, easing to 0 over `life` seconds; 0 before it happened.
float decay(double age, double life) {
    if (age < 0 || age > life)
        return 0;
    const float t = float(1 - age / life);
    return t * t;
}

// Highway looks the player can pick. Everything but the gems and fret buttons,
// which follow the note colour palette instead.
struct HighwayTheme {
    const char *name; // English; translated for display
    look::Board surface;
    SDL_Color surfaceNear, surfaceFar; // multiplied over the surface texture
    SDL_Color laneLine, beatLine;      // beat lines take their alpha from depth
    float beatWidth;
    SDL_Color railHot, railFar, haze, strike;
    int effects = 0; // HighwayEffect flags
};
enum HighwayEffect {
    Strings = 1,   // lane lines drawn as guitar strings
    Inlays = 2,    // pearl dots every four beats
    Sun = 4,       // a striped retro sun on the horizon
    Glow = 8,      // neon lane and beat lines
    Hazard = 16,   // rails painted in scrolling stripes of railHot and railFar
    Embers = 32,   // sparks drifting up the board
    Lightning = 64, // the odd bolt striking down the board
    Bold = 128      // beat lines strong enough to read on a busy surface
};
const std::array<HighwayTheme, 13> highwayThemes = {
    HighwayTheme{"GRIP TAPE", look::Board::GripTape, {255, 255, 255, 255}, {255, 255, 255, 255}, {120, 130, 150, 40},
                 {150, 160, 180, 255}, 1, {228, 230, 240, 255}, {62, 66, 78, 255}, {7, 8, 11, 255}, {255, 170, 70, 255}},
    // A guitar neck: rosewood, nickel frets on the beats, strings between the
    // lanes, pearl inlays and bone binding.
    HighwayTheme{"ROSEWOOD", look::Board::Rosewood, {255, 255, 255, 255}, {200, 190, 180, 255}, {210, 206, 196, 70},
                 {214, 216, 224, 255}, 3, {238, 228, 204, 255}, {92, 80, 64, 255}, {10, 6, 5, 255}, {255, 190, 110, 255},
                 Strings | Inlays},
    HighwayTheme{"SYNTHWAVE", look::Board::Synthwave, {255, 255, 255, 255}, {255, 200, 255, 255}, {255, 60, 210, 120},
                 {60, 225, 255, 255}, 2, {255, 70, 210, 255}, {70, 20, 90, 255}, {12, 4, 22, 255}, {255, 80, 210, 255},
                 Sun | Glow},
    // Tinted down from the texture's near-white, so the lines and gems still
    // stand out against it.
    HighwayTheme{"PASTEL DREAM", look::Board::Pastel, {226, 212, 238, 255}, {188, 172, 216, 255}, {150, 118, 196, 130},
                 {236, 128, 184, 255}, 2, {255, 214, 234, 255}, {150, 130, 176, 255}, {34, 26, 46, 255},
                 {255, 176, 214, 255}},
    HighwayTheme{"HELLFIRE", look::Board::Hellfire, {255, 255, 255, 255}, {170, 120, 110, 255}, {255, 90, 20, 70},
                 {255, 120, 30, 255}, 2, {255, 90, 10, 255}, {70, 10, 4, 255}, {20, 4, 2, 255}, {255, 110, 20, 255},
                 Glow | Embers},
    HighwayTheme{"DIAMOND PLATE", look::Board::DiamondPlate, {255, 255, 255, 255}, {170, 174, 186, 255},
                 {20, 20, 24, 110}, {30, 30, 34, 255}, 3, {255, 206, 0, 255}, {24, 24, 26, 255}, {8, 8, 10, 255},
                 {255, 206, 60, 255}, Hazard | Bold},
    HighwayTheme{"CARBON FIBER", look::Board::CarbonFiber, {255, 255, 255, 255}, {190, 190, 200, 255},
                 {220, 30, 40, 90}, {230, 36, 46, 255}, 2, {240, 36, 44, 255}, {60, 8, 10, 255}, {6, 6, 8, 255},
                 {255, 60, 60, 255}, Bold},
    HighwayTheme{"THUNDERSTORM", look::Board::Thunderstorm, {255, 255, 255, 255}, {170, 180, 210, 255},
                 {120, 190, 255, 90}, {140, 210, 255, 255}, 2, {170, 220, 255, 255}, {30, 40, 70, 255}, {6, 8, 16, 255},
                 {150, 210, 255, 255}, Glow | Lightning},
    HighwayTheme{"TOXIC WASTE", look::Board::ToxicWaste, {170, 190, 160, 255}, {120, 150, 110, 255},
                 {110, 255, 40, 90}, {150, 255, 60, 255}, 2, {230, 255, 0, 255}, {20, 20, 16, 255}, {4, 12, 4, 255},
                 {140, 255, 40, 255}, Glow | Hazard},
    HighwayTheme{"ZEBRA", look::Board::Zebra, {196, 196, 196, 255}, {140, 140, 140, 255}, {255, 40, 150, 110},
                 {255, 40, 150, 255}, 2, {255, 60, 170, 255}, {40, 10, 30, 255}, {6, 6, 6, 255}, {255, 80, 180, 255},
                 Bold},
    HighwayTheme{"CHECKERBOARD", look::Board::Checkerboard, {255, 255, 255, 255}, {160, 160, 160, 255},
                 {230, 20, 30, 110}, {230, 20, 30, 255}, 2, {240, 240, 236, 255}, {16, 16, 18, 255}, {6, 6, 7, 255},
                 {255, 60, 60, 255}, Hazard | Bold},
    HighwayTheme{"NEBULA", look::Board::Nebula, {255, 255, 255, 255}, {200, 190, 255, 255}, {170, 120, 255, 90},
                 {120, 200, 255, 255}, 2, {200, 150, 255, 255}, {40, 20, 70, 255}, {4, 3, 10, 255}, {180, 130, 255, 255},
                 Glow},
    HighwayTheme{"FROSTBITE", look::Board::Frostbite, {196, 210, 226, 255}, {130, 156, 186, 255}, {255, 255, 255, 110},
                 {220, 245, 255, 255}, 2, {236, 250, 255, 255}, {60, 100, 140, 255}, {4, 10, 20, 255},
                 {160, 230, 255, 255}, Glow},
};

// The highway: a strip of grip tape running off into the dark, chrome rails with
// a flame job at the near end, and bolted fret buttons on the player's edge.
// How much of the 1280x720 frame the board claims. Single player leaves room
// down both sides for its full HUD; a split-screen pane is a quarter or a half
// of the screen, so there the board has to take much more of its own frame or
// it reads as a narrow ribbon floating in the middle of nothing.
// (Named apart from look::Board, which picks the highway's surface.)
struct BoardShape {
    float top = 150, bottom = 600, edge = 664, nearWidth = 580, farWidth = 330;
};
// The same board stretched for split-screen. The taper is kept roughly in
// proportion (farWidth/nearWidth stays near .57) so notes in the distance
// spread the same way they do in single player.
constexpr BoardShape splitBoard{112, 636, 692, 830, 476};

void highway(const Song &song, const Session &session, const Settings &settings, double time, uint8_t held,
             double ui, const BoardShape &shape = BoardShape{}) {
    // farWidth sets how hard the board foreshortens. At 236 the far half of the
    // lookahead was crushed into the top ~29% of the highway, so any fast run
    // arrived as an unreadable blob; 330 spreads that to ~36% while keeping the
    // board tapered.
    const float top = shape.top, bottom = shape.bottom, edge = shape.edge, nearWidth = shape.nearWidth,
                farWidth = shape.farWidth;
    const float k = nearWidth / farWidth - 1;
    const bool power = session.powerActive;
    auto width = [&](float y) { return farWidth + (y - top) / (bottom - top) * (nearWidth - farWidth); };
    // Lefty flip mirrors the lanes here, so everything placed by lane follows.
    auto xx = [&](float lane, float y) {
        if (settings.lefty)
            lane = 5 - lane;
        return 640 + (lane / 5 - .5f) * width(y);
    };
    // Project onto the tilted plane that width() describes, so notes keep pace
    // with the surface: slow in the distance, faster as they approach.
    auto yy = [&](double noteTime) {
        float z = std::max(float((noteTime - time) / settings.travel), -.9f / k);
        return top + (bottom - top) * (1 - z) / (1 + k * z);
    };
    auto zAt = [&](float y) {
        float r = (y - top) / (bottom - top);
        return (1 - r) / (1 + r * k);
    };
    auto corners = [&](float y0, float y1) {
        return std::array<SDL_FPoint, 4>{SDL_FPoint{xx(0, y0), y0}, {xx(5, y0), y0}, {xx(5, y1), y1}, {xx(0, y1), y1}};
    };
    const HighwayTheme &theme = highwayThemes[size_t(std::clamp(settings.highway, 0, int(highwayThemes.size()) - 1))];
    // The sun rises above the board's far end; a split-screen board reaches
    // nearly to the top of its pane, which leaves it no sky to rise in.
    if ((theme.effects & Sun) && top >= BoardShape{}.top) {
        // Behind the board: the board's far end sits across the sun's lower half.
        glow(640, top - 30, 900, 320, alpha({255, 60, 190, 255}, .35f));
        // Set high enough that its striped lower part clears the horizon.
        const float r = 104, cy = top - 58;
        const int bands = 52;
        for (int b = 0; b < bands; ++b) {
            const float y0 = cy - r + 2 * r * b / bands, y1 = cy - r + 2 * r * (b + 1) / bands;
            if (y0 >= top)
                break; // behind the board from here
            // Every fourth band below the middle is cut out, the cuts widening
            // toward the horizon.
            const float below = (y0 - cy) / r;
            if (below > 0 && b % 4 == 3)
                continue;
            if (below > .5f && b % 4 == 2)
                continue;
            const float mid = (y0 + y1) / 2, half = std::sqrt(std::max(0.0f, r * r - (mid - cy) * (mid - cy)));
            rect(640 - half, y0, half * 2, std::min(y1, top) - y0,
                 mix({255, 220, 96, 255}, {255, 56, 170, 255}, float(b) / (bands - 1)));
        }
    }
    auto surfaceTint = [&](float y) {
        const SDL_Color c = mix(theme.surfaceFar, theme.surfaceNear, (y - top) / (edge - top));
        return power ? mix(c, SDL_Color{150, 200, 255, 255}, .6f) : c;
    };

    // The surface scrolls with the notes, so the whole board moves as one.
    const float period = float(settings.travel) * .4f;
    const int strips = 30;
    for (int i = 0; i < strips; ++i) {
        float y0 = top + (edge - top) * i / strips, y1 = top + (edge - top) * (i + 1) / strips;
        float v0 = float((time + zAt(y0) * settings.travel) / period), v1 = float((time + zAt(y1) * settings.travel) / period);
        float base = std::floor(v0);
        if (std::floor(v1) != base && v0 - v1 > .0001f) {
            // Split the strip where the texture wraps; SDL cannot repeat UVs.
            float cut = std::clamp((v0 - base) / (v0 - v1), 0.0f, 1.0f);
            float ym = y0 + (y1 - y0) * cut;
            board(theme.surface, corners(y0, ym), v0 - base, 0, surfaceTint(y0));
            board(theme.surface, corners(ym, y1), 1, v1 - base + 1, surfaceTint(ym));
        } else
            board(theme.surface, corners(y0, y1), v0 - base, v1 - base, surfaceTint(y0));
    }
    // Lane separators and beat lines stop short of the fret buttons.
    const float fretZone = bottom - 54;
    double firstBeat = std::max(0.0, std::floor(song.tickAt(time) / song.resolution));
    const bool glowing = theme.effects & Glow;
    const bool inlays = theme.effects & Inlays, strings = theme.effects & Strings;
    for (int i = 0; i < 48; ++i) {
        const double beat = firstBeat + i;
        float y = yy(song.seconds(Tick(beat * song.resolution)));
        if (y < top)
            break;
        // Pearl inlays sit between frets, every fourth one, as on a real neck.
        if (inlays && int(beat) % 4 == 2) {
            const float yi = yy(song.seconds(Tick((beat + .5) * song.resolution)));
            if (yi > top && yi < fretZone) {
                const float r = width(yi) * .022f, depth = (yi - top) / (bottom - top);
                disc(640, yi, r, r * (.55f + .3f * depth), {244, 240, 232, 255}, {196, 190, 180, 255}, 24);
            }
        }
        if (y > fretZone)
            continue;
        float fade = (y - top) / (fretZone - top);
        const float w = theme.beatWidth * (1 + fade);
        if (glowing)
            thickLine(xx(0, y), y, xx(5, y), y, w * 3, alpha(theme.beatLine, .04f + .1f * fade));
        thickLine(xx(0, y), y, xx(5, y), y, w, alpha(theme.beatLine, float(14 + 40 * fade) / 255 * (theme.effects & (Inlays | Bold) ? 4 : 1)));
        if (inlays) // a fret catches the light along its top edge
            thickLine(xx(0, y), y - w * .4f, xx(5, y), y - w * .4f, w * .35f, {255, 255, 255, Uint8(40 + 90 * fade)});
    }
    for (int lane = 1; lane < 5; ++lane) {
        if (glowing)
            thickLine(xx(float(lane), top), top, xx(float(lane), fretZone), fretZone, 6, alpha(theme.laneLine, .25f));
        thickLine(xx(float(lane), top), top, xx(float(lane), fretZone), fretZone, strings ? 2.0f : 1.5f,
                  theme.laneLine);
        if (strings) // wound strings: a bright core over the dark line
            thickLine(xx(float(lane), top), top, xx(float(lane), fretZone), fretZone, .8f, {255, 250, 240, 110});
    }
    // Side rails: chrome with a flame job on the near end, or the theme's own.
    for (int side = 0; side < 2; ++side) {
        float lane = side ? 5.0f : 0.0f, dir = xx(lane, top) > 640 ? 1.0f : -1.0f;
        SDL_Color hot = power ? ink::power : theme.railHot;
        SDL_Color far = theme.railFar;
        if (!power && session.activeSolo(time) >= 0) // solos light the rails blue, as in the originals
            hot = mix(hot, {70, 170, 255, 255}, .8f), far = mix(far, {20, 50, 110, 255}, .6f);
        if (theme.effects & Hazard) {
            // Painted warning stripes, scrolling with the board.
            const int segments = 48;
            for (int k = 0; k < segments; ++k) {
                const float ya = top + (edge - top) * k / segments, yb = top + (edge - top) * (k + 1) / segments;
                const float oa = 4 + 9 * (ya - top) / (edge - top), ob = 4 + 9 * (yb - top) / (edge - top);
                const double band = std::floor((time + zAt((ya + yb) / 2) * settings.travel) / (period * .25));
                const bool lit = (int64_t(band) % 2 + 2) % 2 == 0;
                const SDL_Color c = mix(lit ? hot : far, {0, 0, 0, 255}, .55f * (1 - (ya - top) / (edge - top)));
                quad({xx(lane, ya), ya}, {xx(lane, ya) + dir * oa, ya}, {xx(lane, yb) + dir * ob, yb}, {xx(lane, yb), yb}, c);
            }
        } else
            quad({xx(lane, top), top}, {xx(lane, top) + dir * 4, top}, {xx(lane, edge) + dir * 13, edge},
                 {xx(lane, edge), edge}, far, mix(far, {20, 20, 26, 255}, .6f), mix(hot, {30, 32, 40, 255}, .45f), hot);
    }
    // Darken the very front so the fret buttons read against the board.
    quad({xx(0, fretZone), fretZone}, {xx(5, fretZone), fretZone}, {xx(5, edge), edge}, {xx(0, edge), edge},
         {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 190}, {0, 0, 0, 190});

    const auto &notes = session.track->notes;
    // Reused every frame rather than allocated: the highway runs 60 times a
    // second and heap churn is the kind of cost that shows up as uneven frames.
    static std::vector<look::Fire> fires;
    fires.clear();
    // How recently each fret landed a hit, for the fret buttons' flash.
    std::array<float, 5> hitFlash{};
    auto begin = std::lower_bound(notes.begin(), notes.end(), time - longestSustain - .25,
                                  [](const Note &n, double t) { return n.time < t; });
    // Include long sustains even when their head is offscreen.
    for (auto it = begin; it != notes.end(); ++it) {
        const auto &n = *it;
        size_t idx = size_t(it - notes.begin());
        if (n.time > time + settings.travel)
            break;
        // Every note sits exactly where the projection puts it. Nudging far notes
        // apart for readability made them snap back into place mid-board.
        const float y = yy(n.time);
        const auto state = session.state[idx];
        if (state.skipped)
            continue; // before a practice loop: never drawn
        // Sustains: neon tubing that wavers while it is being held down.
        for (int l = 0; l < 6; ++l)
            if (n.mask & (1 << l)) {
                float tail = std::max(top, yy(n.end[l])), head = std::min(bottom, y);
                if (n.end[l] <= time || n.end[l] <= n.time || head <= tail)
                    continue;
                const bool holding = state.result == 1 && (state.held & (1 << l));
                // A whammied sustain bends harder; on a star phrase it glows
                // star-power blue while it fills the meter.
                const bool bending = holding && session.whammying(session.lastTime);
                const bool charging = bending && session.whammyable(idx);
                SDL_Color c = state.result < 0 ? SDL_Color{110, 112, 124, 255} : power ? ink::power : lanes[size_t(l)];
                if (charging)
                    c = mix(c, ink::power, .6f);
                float lane = l == 5 ? 2.5f : l + .5f;
                auto tube = [&](float scale, SDL_Color col) {
                    static std::vector<SDL_Vertex> v;
                    static std::vector<int> idxs;
                    v.clear(), idxs.clear();
                    const int steps = 18;
                    for (int j = 0; j <= steps; ++j) {
                        float ty = head + (tail - head) * j / steps;
                        float depth = (ty - top) / (bottom - top);
                        float sway = bending   ? std::sin(ty * .11f - float(ui) * 30) * 9 * depth
                                     : holding ? std::sin(ty * .07f - float(ui) * 16) * 4 * depth
                                               : 0;
                        float cx = xx(lane, ty) + sway, half = (2 + 6 * depth) * scale;
                        v.push_back({{cx - half, ty}, col, {0, 0}});
                        v.push_back({{cx + half, ty}, col, {0, 0}});
                        if (j < steps) {
                            int b = j * 2;
                            idxs.insert(idxs.end(), {b, b + 1, b + 2, b + 2, b + 1, b + 3});
                        }
                    }
                    look::mesh(nullptr, v, idxs);
                };
                tube(2.6f, alpha(c, state.result < 0 ? .12f : holding ? .4f : .28f));
                tube(1, alpha(c, state.result < 0 ? .45f : 1));
                if (state.result >= 0)
                    tube(.34f, {255, 255, 255, Uint8(holding ? 230 : 150)});
            }
        if (state.result < 0 && state.judgedAt >= 0 && time >= state.judgedAt && time - state.judgedAt < .25) {
            float fade = 1 - float((time - state.judgedAt) / .25);
            for (int l = 0; l < 6; ++l)
                if (n.mask & (1 << l)) {
                    float lane = l == 5 ? 2.5f : l + .5f;
                    look::glow(xx(lane, bottom), bottom, l == 5 ? width(bottom) : 150, 80, alpha(ink::blood, fade * .8f));
                }
        }
        if (state.result == 1 && state.judgedAt >= 0 && time >= state.judgedAt)
            for (int l = 0; l < 6; ++l) {
                if (!(n.mask & (1 << l)))
                    continue;
                // An open note lights the whole board, so it burns on every lane.
                const bool openNote = l == 5;
                const double age = time - state.judgedAt;
                const bool sustaining = (state.held & (1 << l)) && time < n.end[l] && n.end[l] > n.time;
                if (openNote && (age < .38 || sustaining)) {
                    float fade = sustaining ? .55f : 1 - float(age / .38);
                    look::glow(640, bottom - 6, width(bottom) * 1.1f, 120,
                               alpha(power ? ink::power : lanes[5], fade * .7f));
                }
                for (int slot = 0; slot < (openNote ? 5 : 1); ++slot) {
                    const int lane = openNote ? 5 : l;
                    const float x = xx((openNote ? slot : l) + .5f, bottom);
                    const auto seed = uint32_t(idx * 7 + slot + l);
                    const size_t fret = size_t(openNote ? slot : l);
                    hitFlash[fret] = std::max(hitFlash[fret], decay(age, .16));
                    if (age < .42)
                        fires.push_back({x, lane, age, false, seed, state.tier});
                    if (sustaining)
                        fires.push_back({x, lane, age, true, seed, 0});
                }
            }
        if (it < begin || state.result == 1 || y < top || y > edge)
            continue;
        // Gems are born centred on the far edge, so half of each one sits above
        // the haze. Fade them in over the first stretch of board instead.
        const float appear = std::clamp((y - top) / ((bottom - top) * .14f), 0.0f, 1.0f);
        if (n.mask == 32) {
            // Open notes: a lit bar across the whole board.
            float w = width(y) * .92f, h = 4 + 8 * (y - top) / (bottom - top);
            SDL_Color c = power ? ink::power : lanes[5];
            look::glow(640, y, w * 1.1f, h * 5, alpha(c, (state.result < 0 ? .2f : .55f) * appear));
            rect(640 - w / 2, y - h / 2, w, h, alpha(c, (state.result < 0 ? .35f : 1) * appear));
            rect(640 - w / 2, y - h / 2, w, h * .4f, {255, 255, 255, Uint8(120 * appear)});
            continue;
        }
        const bool hammer = n.kind != Kind::Strum;
        // Missing any note of a star phrase breaks it: the rest of its notes
        // turn back into ordinary gems, since the phrase can no longer pay out.
        const bool starNote = n.phrase >= 0 && !session.phraseFailed[size_t(n.phrase)];
        GemStyle style = starNote ? (hammer ? GemStarHopo : GemStar) : hammer ? GemHopo : GemNormal;
        for (int l = 0; l < 5; ++l)
            if (n.mask & (1 << l)) {
                // Contact shadow on the board. Without one the gems look pasted onto
                // the highway instead of standing on it; it costs one ellipse and it
                // is most of what makes them feel like objects.
                // Gems are stickers with their own printed shadow, so nothing
                // else is drawn under them.
                const float gw = width(y) / 5 * .82f;
                const float gx = xx(l + .5f, y);
                // The sprite is rendered for the near end's viewing angle; further
                // up the board the view is shallower, so the gem sits flatter.
                const float squash = .8f + .2f * std::clamp((y - top) / (bottom - top), 0.0f, 1.0f);
                gem(power ? PowerColor : size_t(l), style, gx, y, gw, Uint8((state.result < 0 ? 80 : 255) * appear), squash);
            }
    }
    // Haze over the far end, on top of the notes. Without it the board stops at a
    // hard line and gems snap into existence on it; with it they resolve out of
    // the dark, which is what sells the highway as receding rather than as a
    // texture that happens to be narrower at one end.
    {
        const float hazeTo = top + (bottom - top) * .34f;
        quad({xx(0, top), top}, {xx(5, top), top}, {xx(5, hazeTo), hazeTo}, {xx(0, hazeTo), hazeTo},
             theme.haze, theme.haze, alpha(theme.haze, 0), alpha(theme.haze, 0));
    }
    if (theme.effects & Embers) {
        // Sparks rising off the board, each on its own slow loop. All the glows
        // go first and all the cores after, so each is a single draw.
        constexpr int count = 26;
        std::array<SDL_FPoint, count> at;
        std::array<float, count> fade;
        for (int i = 0; i < count; ++i) {
            const double cycle = ui * (.25 + .2 * hash01(uint32_t(i) * 7919u)) + hash01(uint32_t(i) * 104729u);
            const float life = float(cycle - std::floor(cycle));
            const float y = bottom - life * (bottom - top) * .9f;
            const float lane = hash01(uint32_t(i) * 31u + uint32_t(int64_t(std::floor(cycle)) * 977)) * 5;
            at[size_t(i)] = {xx(lane, y) + std::sin(float(ui) * 2 + float(i)) * 6, y};
            fade[size_t(i)] = std::sin(life * 3.14159f);
        }
        for (int i = 0; i < count; ++i)
            glow(at[size_t(i)].x, at[size_t(i)].y, 18, 18, alpha({255, 130, 30, 255}, fade[size_t(i)] * .9f));
        for (int i = 0; i < count; ++i)
            rect(at[size_t(i)].x - 1, at[size_t(i)].y - 1, 2, 2, alpha({255, 230, 160, 255}, fade[size_t(i)]));
    }
    if (theme.effects & Lightning) {
        // Now and then a bolt forks down the board with a flash behind it.
        const double every = 3.1;
        const auto strike = uint32_t(int64_t(std::floor(ui / every)));
        const double age = ui - std::floor(ui / every) * every;
        if (hash01(strike * 2654435761u) > .35f && age < .24) {
            const float fade = 1 - float(age / .24);
            const auto c = corners(top, edge);
            quad(c[0], c[1], c[2], c[3], alpha({180, 210, 255, 255}, .16f * fade));
            float lane = .5f + hash01(strike * 97u) * 4, x0 = xx(lane, top), y0 = top;
            for (uint32_t k = 1; k <= 10; ++k) {
                const float y1 = top + (bottom - 60 - top) * float(k) / 10;
                lane = std::clamp(lane + (hash01(strike * 131u + k) - .5f) * 1.3f, .2f, 4.8f);
                const float x1 = xx(lane, y1);
                thickLine(x0, y0, x1, y1, 8, alpha({110, 170, 255, 255}, .35f * fade));
                thickLine(x0, y0, x1, y1, 2.4f, alpha({240, 248, 255, 255}, fade));
                x0 = x1, y0 = y1;
            }
        }
    }
    // The strike line breathes with the beat, so the tempo is in the board
    // itself and not only in your ears.
    {
        const double beats = song.tickAt(time) / song.resolution;
        const float pulse = std::pow(1 - float(beats - std::floor(beats)), 3.0f);
        glow(640, bottom, width(bottom) * 1.15f, 70,
             alpha(power ? ink::power : theme.strike, .08f + .16f * pulse));
    }
    // Fret buttons in three passes (spill glows, buttons, labels) rather than
    // one lane at a time, so each pass batches into as few draws as it can.
    // A held fret spills its colour back up the board, so the lane you are on
    // is lit rather than merely outlined.
    for (int l = 0; l < 5; ++l)
        if (held & (1 << l))
            glow(xx(l + .5f, bottom), bottom - 40, width(bottom) / 5 * 1.6f, 300,
                 alpha(power ? ink::power : lanes[size_t(l)], .16f));
    for (int l = 0; l < 5; ++l)
        receptor(size_t(l), xx(l + .5f, bottom), bottom, 106 * nearWidth / 580, held & (1 << l), power,
                 hitFlash[size_t(l)]);
    for (int l = 0; l < 5; ++l) {
        // Dark palettes (obsidian, black bumblebee lanes) would hide the label.
        const SDL_Color lc = lanes[size_t(l)];
        const float luma = .3f * lc.r + .59f * lc.g + .11f * lc.b;
        auto label = body(16, alpha(luma < 110 ? mix(lc, {255, 255, 255, 255}, .55f) : lc, .85f));
        label.align = Align::Center;
        text(xx(l + .5f, bottom), edge + 2, bindingName(settings.controls().frets[size_t(l)]),
             label);
    }
    // Fire sits above the fret buttons; sustain flames first so bursts flare over them.
    std::stable_sort(fires.begin(), fires.end(), [](const look::Fire &a, const look::Fire &b) { return a.sustain > b.sustain; });
    for (const auto &f : fires)
        fire(f, bottom - 8, time, power);
}
// Startup scan: the mixtape is still being burned.
void loadingScreen(const std::string &label, float progress, int count, double ui) {
    wall(ui, ink::crt);
    auto title = stencil(66, ink::chrome, {116, 122, 138, 255});
    title.align = Align::Center;
    text(640, 96, "SWITCH", title);
    auto burning = stencil(66, ink::paper);
    burning.align = Align::Center;
    text(640, 152, "HERO", burning);
    burnedCd(640, 356, 104, ui);
    auto note = marker(28, {189, 179, 160, 255}, -2);
    note.align = Align::Center;
    text(640, 470, count > 0 ? tr(count == 1 ? "found {} song" : "found {} songs", count) : tr("reading your sd card"),
         note);
    auto name = body(19, ink::faint);
    name.align = Align::Center, name.maxWidth = 760;
    text(640, 516, label, name);
    const float w = 560, x = 640 - w / 2, y = 566;
    rect(x, y, w, 6, {34, 36, 46, 255});
    if (progress >= 0) {
        rect(x, y, w * std::clamp(progress, 0.0f, 1.0f), 6, ink::acid);
        glow(x + w * std::clamp(progress, 0.0f, 1.0f), y + 3, 34, 34, alpha(ink::acid, .9f));
    } else {
        // Nothing to measure yet: sweep a marker while the card is walked.
        const float sweep = float(.5 - .5 * std::cos(ui * 3));
        rect(x + (w - 90) * sweep, y, 90, 6, ink::acid);
    }
    grade(ui); // flushes
    SDL_RenderPresent(renderer);
}
void screenshot(const std::string &path) {
    look::flush();
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
    if (surface) {
        if (SDL_RenderReadPixels(renderer, nullptr, surface->format->format, surface->pixels, surface->pitch) == 0)
            SDL_SaveBMP(surface, path.c_str());
        SDL_FreeSurface(surface);
    }
}

// Parts in the order loadSong sorts them; Settings::part indexes this.
const std::array<const char *, 5> partNames = {"Guitar", "Bass", "Rhythm", "Co-op", "Keys"};
int partIndex(const std::string &instrument) {
    for (size_t i = 0; i < partNames.size(); ++i)
        if (instrument == partNames[i])
            return int(i);
    return 0;
}
std::vector<std::string> songParts(const Song &song) {
    std::vector<std::string> parts;
    for (const auto &t : song.tracks)
        if (std::find(parts.begin(), parts.end(), t.instrument) == parts.end())
            parts.push_back(t.instrument);
    return parts;
}
// The track for one part and difficulty, or -1 when the chart has none.
int findTrack(const Song &song, const std::string &instrument, int difficulty) {
    for (size_t i = 0; i < song.tracks.size(); ++i)
        if (song.tracks[i].instrument == instrument && song.tracks[i].difficulty == difficulty)
            return int(i);
    return -1;
}
// The charted difficulty nearest `want`, taking the easier one on a tie.
int nearestDifficulty(const Song &song, const std::string &instrument, int want) {
    for (int step = 0; step < 4; ++step)
        for (int d : {want - step, want + step})
            if (d >= 0 && d < 4 && findTrack(song, instrument, d) >= 0)
                return d;
    return want;
}
// The one-letter difficulty tags, easy to expert, in the current language.
const char *const *difficultyLetters() {
    static const char *const english[] = {"E", "M", "H", "X"}, *const portuguese[] = {"F", "M", "D", "X"};
    return lang::portuguese() ? portuguese : english;
}
// Guitar frets as hint glyphs ("#0" green to "#4" orange). They draw as a
// fret-coloured button rather than a word, which is how a guitar player reads them.
std::string fretGlyph(int lane) { return "#" + std::to_string(lane); }
void hintButton(float x, float y, const std::string &glyph, const std::string &label) {
    if (glyph.size() == 2 && glyph[0] == '#')
        fretButton(x, y, size_t(glyph[1] - '0'), label);
    else
        button(x, y, glyph, label);
}
// The glyphs for the menu actions in the current controller mode.
std::string acceptGlyph(bool guitar) { return guitar ? fretGlyph(0) : "A"; }
std::string backGlyph(bool guitar) { return guitar ? fretGlyph(1) : "B"; }
std::string altGlyph(bool guitar) { return guitar ? fretGlyph(2) : "Y"; }
// A saved best as a compact line: stars, score and a full combo tag.
void bestLine(float x, float y, const Record &r, SDL_Color ink, float size = 15) {
    for (int i = 0; i < 5; ++i)
        star(x + 7 + i * 16, y + size * .55f, 6.5f, 0, i < r.stars ? SDL_Color{255, 196, 40, 255} : SDL_Color{80, 73, 65, 255},
             {18, 18, 22, 255});
    const std::string label = tr("BEST {}", grouped(r.score));
    text(x + 88, y, label, body(size, ink));
    if (r.fullCombo)
        text(x + 88 + measure(label, Face::Body, size) + 12, y - 2, "FC", marker(size + 3, ::fret::look::ink::acid, -4));
}
// Controller hints along the bottom edge, spaced by their widths.
void hints(const std::vector<std::pair<std::string, std::string>> &items, float x = 58, float y = 676) {
    for (const auto &[glyph, label] : items) {
        hintButton(x, y, glyph, label);
        x += 34 + measure(label, Face::Body, 17) + 36;
    }
}
// Body text wrapped to a width, line by line.
void wrapText(float x, float y, float width, const std::string &textIn, float size, SDL_Color c) {
    std::istringstream words(textIn);
    std::string line, w;
    float yy = y;
    while (words >> w) {
        const std::string tryLine = line.empty() ? w : line + " " + w;
        if (!line.empty() && measure(tryLine, Face::Body, size) > width) {
            text(x, yy, line, body(size, c));
            yy += size * 1.4f, line = w;
        } else
            line = tryLine;
    }
    if (!line.empty())
        text(x, yy, line, body(size, c));
}
// A small printed tag, slightly tilted: ENCORE, DUEL, BOSS on a setlist.
void tag(float cx, float cy, const std::string &label, SDL_Color fill, float angleDeg = -6) {
    auto st = stencil(13, ink::paperLight);
    st.outlineWidth = 0, st.align = Align::Center, st.angle = angleDeg, st.tracking = 1;
    const float w = measure(label, Face::Stencil, 13, 1) + 20, h = 24;
    const float a = angleDeg * 3.14159265f / 180, c = std::cos(a), s = std::sin(a);
    auto at = [&](float x, float y) { return SDL_FPoint{cx + x * c - y * s, cy + x * s + y * c}; };
    quad(at(-w / 2 + 3, -h / 2 + 5), at(w / 2 + 3, -h / 2 + 5), at(w / 2 + 3, h / 2 + 5), at(-w / 2 + 3, h / 2 + 5), {0, 0, 0, 60});
    quad(at(-w / 2, -h / 2), at(w / 2, -h / 2), at(w / 2, h / 2), at(-w / 2, h / 2), fill);
    const SDL_FPoint t = at(0, -8);
    text(t.x, t.y, label, st);
}
// Dashed pencil rule across a card.
void dashed(float x1, float x2, float y, SDL_Color c = ink::rule) {
    for (float x = x1; x < x2; x += 10)
        rect(x, y, std::min(6.0f, x2 - x), 1.5f, c);
}
// A vertical menu written on a J-card: numbered rows in marker, the selected
// one swiped with highlighter, dimmed when it cannot be picked.
void menu(float cx, float y, float spacing, const std::vector<std::string> &items, int selected, double ui,
          float width = 440, float size = 34, const std::vector<bool> &enabled = {}, const std::string &head = "",
          const std::string &sub = "") {
    (void)ui;
    const int n = int(items.size());
    const float extra = head.empty() ? 0 : 26;
    const float left = cx - width / 2 - 24, top = y - spacing / 2 - 26 - extra, w = width + 48;
    card(left, top, w, n * spacing + 40 + extra);
    if (!head.empty()) {
        auto hs = stencil(16, ink::marker);
        hs.outlineWidth = 0;
        text(left + 22, top + 14, head, hs);
        auto ss = body(13, ink::faint);
        ss.align = Align::Right;
        text(left + w - 22, top + 17, sub, ss);
    }
    rect(left + 20, top + 16 + extra, w - 40, 2, ink::marker);
    for (int i = 0; i < n; ++i) {
        const float cy = y + i * spacing;
        const bool on = i == selected, live = enabled.empty() || enabled[size_t(i)];
        if (on)
            highlight(left + 12, cy - spacing * .44f, w - 24, spacing * .88f);
        else if (i + 1 < n && i + 1 != selected)
            dashed(left + 24, left + w - 24, cy + spacing / 2);
        char num[4];
        std::snprintf(num, sizeof num, "%02d", i + 1);
        text(left + 30, cy - 8, num, body(15, live ? ink::marker : ink::rule));
        const float sz = on ? size : size * .84f;
        auto s = marker(sz, !live ? ink::rule : on ? ink::marker : ink::pencil);
        s.maxWidth = w - 110;
        text(left + 72, cy - sz * .62f, items[size_t(i)], s);
        if (on && live) {
            auto arrow = body(18, ink::marker);
            arrow.align = Align::Right;
            text(left + w - 30, cy - 11, ">", arrow);
        }
    }
}

// The options screens: a short list of categories, each opening its own page,
// so every setting sits under a name that says what it is for.
enum class Opt { Mode, NoFail, HitWindow, Speed, Lefty, TimingOverlay, FilmGrain, Music, Effects, MenuMusic, CalibrateAudio, AudioOffset, CalibrateVideo, VideoOffset, Fret, Test, Reset, Language, Highway, Palette, Rumble, HitRatings, BackgroundVideo, Lyrics, Stage };
struct OptionRow {
    Opt id;
    int fret = 0;
    std::string label, value, help;
    bool adjust = false; // left/right changes it
    std::string glyph;   // the button to press, drawn before the value
    std::string note;    // small print after the label
};
const std::array<std::pair<const char *, const char *>, 6> optionPages = {
    std::pair{"GAMEPLAY", "controller mode, no fail, note speed, lefty"},
    {"AUDIO", "music and sound effect volume"},
    {"AUDIO / VIDEO SYNC", "calibrate if notes feel early or late"},
    {"CONTROLS", "fret buttons and controller test"},
    {"CUSTOMIZE", "highway and note colors"},
    {"LANGUAGE", "English, Portuguese or Spanish"}};
constexpr int CustomizePage = 4;
std::vector<OptionRow> optionRows(int page, const Settings &s, bool confirmReset) {
    const std::string a = acceptGlyph(s.wiiGuitar);
    auto ms = [](double v) { return (v > 0 ? "+" : "") + std::to_string(int(v)) + " ms"; };
    std::vector<OptionRow> rows;
    if (page == 0) {
        rows.push_back({Opt::Mode, 0, tr("Controller mode"),
                        tr(s.wiiGuitar ? "WII GUITAR" : s.gamepad ? "PRESS-TO-HIT" : "STRUM"),
                        tr(s.wiiGuitar ? "Wii guitar over Bluetooth (needs the MissionControl patch). Fixed frets, strum bar strums."
                           : s.gamepad ? "Press each fret as its note arrives. Best on Joy-Cons and the Pro Controller."
                                       : "Hold the frets and strum with the D-pad. Hammer-ons and taps need no strum."),
                        true});
        rows.push_back({Opt::NoFail, 0, tr("No fail"), tr(s.noFail ? "ON" : "OFF"),
                        tr(s.noFail ? "The rock meter can never fail you. Good for learning a song."
                                    : "Miss too much and the crowd boos you off stage."),
                        true});
        static const char *const windows[] = {"STRICT", "NORMAL", "LENIENT"};
        const int expertMs = int(std::round(Session::windowFor(3, s.hitWindow) * 1000));
        const int easyMs = int(std::round(Session::windowFor(0, s.hitWindow) * 1000));
        rows.push_back({Opt::HitWindow, 0, tr("Hit window"), tr(windows[s.hitWindow]),
                        tr("How far off a note can be and still count: +-{} ms on Expert, +-{} ms on Easy.", expertMs,
                           easyMs),
                        true});
        char speed[16];
        std::snprintf(speed, sizeof speed, "%.2fx", 1.2 / s.travel);
        rows.push_back({Opt::Speed, 0, tr("Note speed"), speed,
                        tr("Faster notes spread out a busy chart. Each note is on screen for {} ms.",
                           int(s.travel * 1000)),
                        true});
        rows.push_back({Opt::Lefty, 0, tr("Lefty flip"), tr(s.lefty ? "ON" : "OFF"),
                        tr("Mirrors the highway so green is on the right, for left-handed players."), true});
        rows.push_back({Opt::HitRatings, 0, tr("Hit ratings"), tr(s.hitRatings ? "ON" : "OFF"),
                        tr("PERFECT, GREAT or GOOD over the strike line after each hit, with an early/late marker."),
                        true});
        rows.push_back({Opt::Rumble, 0, tr("Rumble"), tr(s.rumble ? "ON" : "OFF"),
                        tr("A buzz when you miss, a pulse when star power kicks in, a double tap after a solo."), true});
    } else if (page == 1) {
        auto meter = [](int v) { return std::string(size_t(v), '|') + std::string(size_t(10 - v), '.'); };
        rows.push_back({Opt::Music, 0, tr("Music volume"), meter(s.musicVolume) + "  " + std::to_string(s.musicVolume * 10) + "%",
                        tr("The song and its previews on the song list."), true});
        rows.push_back({Opt::Effects, 0, tr("Sound effects volume"),
                        meter(s.sfxVolume) + "  " + std::to_string(s.sfxVolume * 10) + "%",
                        tr("Menu sounds, the count-in, misses and star power."), true});
        rows.push_back({Opt::MenuMusic, 0, tr("Menu music"),
                        s.menuMusic ? meter(s.menuMusic) + "  " + std::to_string(s.menuMusic * 10) + "%" : std::string(tr("OFF")),
                        tr("A quiet loop behind the menus. It steps aside for song previews."), true});
    } else if (page == 2) {
        rows.push_back({Opt::CalibrateAudio, 0, tr("Calibrate audio"), tr("TO START"),
                        tr("Do this first. Tap along to a click track by ear to measure your audio delay."), false, a});
        rows.push_back({Opt::AudioOffset, 0, tr("Audio / input offset"), ms(s.audioMs),
                        tr("Fine-tune by hand in 5 ms steps. Positive judges notes later."), true});
        rows.push_back({Opt::CalibrateVideo, 0, tr("Calibrate video"), tr("TO START"),
                        tr("Tap as silent notes cross the line to line the highway up with the music."), false, a});
        rows.push_back({Opt::VideoOffset, 0, tr("Visual offset"), ms(s.videoMs),
                        tr("Fine-tune by hand in 5 ms steps. Positive draws notes later."), true});
        rows.push_back({Opt::TimingOverlay, 0, tr("Timing overlay"), tr(s.timingOverlay ? "ON" : "OFF"),
                        tr("Shows frame times and audio clock drift in the corner. For checking smoothness."), true});
        rows.push_back({Opt::FilmGrain, 0, tr("Film grain"), tr(s.filmGrain ? "ON" : "OFF"),
                        tr("The moving speckle over the picture. Turn it off first if frames drop."), true});
    } else if (page == CustomizePage) {
        auto of = [](int i, size_t n) { return std::to_string(i + 1) + " / " + std::to_string(n); };
        rows.push_back({Opt::Stage, 0, tr("Stage"), tr(s.stage ? "ON" : "OFF"),
                        tr("The band, lights and crowd behind the highway. Off shows the plain wall."), true});
        rows.push_back({Opt::Highway, 0, tr("Highway"), tr(highwayThemes[size_t(s.highway)].name),
                        tr("The board the notes run down. Frets, rails and the far end change with it."), true, "",
                        of(s.highway, highwayThemes.size())});
        rows.push_back({Opt::Palette, 0, tr("Note colors"), tr(look::palettes()[size_t(s.palette)].name),
                        tr("Gems, fret buttons, sustains and flames. Star power stays blue."), true, "",
                        of(s.palette, look::palettes().size())});
        if (BackgroundVideo::supported())
            rows.push_back({Opt::BackgroundVideo, 0, tr("Background video"), tr(s.backgroundVideo ? "ON" : "OFF"),
                            tr("Plays the song's video.webm behind the highway, if its folder has one."), true});
        else
            rows.push_back({Opt::BackgroundVideo, 0, tr("Background video"), tr("OFF"),
                            tr("This build has no video support."), false});
        rows.push_back({Opt::Lyrics, 0, tr("Lyrics"), tr(s.lyrics ? "ON" : "OFF"),
                        tr("Shows the words over the highway as they are sung, for songs that have them."), true});
    } else if (page == 5) {
        // Each language is shown in its own name, so a player who cannot read
        // the current one still recognises theirs.
        rows.push_back({Opt::Language, 0, tr("Language"),
                        lang::nativeName(lang::Language(std::max(0, s.language))),
                        tr("Menus and messages. Song titles stay as they are."), true});
    } else {
        // Pad and guitar keep separate layouts; this page edits the one the
        // controller mode uses.
        static const char *const names[] = {"Green fret", "Red fret", "Yellow fret", "Blue fret", "Orange fret",
                                            "Star power", "Open notes"};
        const Controls &c = s.controls();
        for (int i = 0; i < Controls::Slots; ++i)
            rows.push_back({Opt::Fret, i, tr(names[i]), bindingName(c.slot(i)),
                            tr(s.wiiGuitar ? "Press green, then the guitar button to use. Fixes swapped frets."
                                           : "Press A, then the button or trigger to use.")});
        rows.push_back({Opt::Test, 0, tr("Controller test"), tr("TO OPEN"),
                        tr("Shows every button the game sees. Use it when a fret or guitar is not responding."), false, a});
        rows.push_back({Opt::Reset, 0, tr("Reset all options"), confirmReset ? tr("AGAIN TO CONFIRM") : "",
                        tr("Puts every option, offset and button back to its default."), false, confirmReset ? a : ""});
    }
    return rows;
}
// The console's (or desktop's) language, preselected on the first-start picker.
lang::Language systemLanguage() {
    lang::Language result = lang::Language::English;
#ifdef __SWITCH__
    if (R_SUCCEEDED(setInitialize())) {
        u64 code = 0;
        SetLanguage language;
        if (R_SUCCEEDED(setGetSystemLanguage(&code)) && R_SUCCEEDED(setMakeLanguage(code, &language)) &&
            (language == SetLanguage_PT || language == SetLanguage_PTBR))
            result = lang::Language::Portuguese;
        setExit();
    }
#else
    if (SDL_Locale *locales = SDL_GetPreferredLocales()) {
        if (locales[0].language && std::string(locales[0].language) == "pt")
            result = lang::Language::Portuguese;
        SDL_free(locales);
    }
#endif
    return result;
}
} // namespace
int main(int argc, char **argv) {
    std::srand(unsigned(std::time(nullptr))); // random song picks differ between runs
    try {
#ifdef __SWITCH__
        // The fonts live in the NRO's RomFS, which has to be mounted first.
        if (R_FAILED(romfsInit()))
            std::cerr << "Switch Hero: RomFS unavailable; falling back to sdmc fonts\n";
        const std::string home = "sdmc:/switch/switch-hero";
        fs::path root = home + "/songs", config = home + "/settings.cfg", scoresPath = home + "/scores.cfg", careerPath = home + "/career.cfg",
                 bandPath = home + "/band.cfg", libraryPath = home + "/library.cache";
#else
        fs::path root = "songs", config = "settings.cfg", scoresPath = "scores.cfg", careerPath = "career.cfg", bandPath = "band.cfg", libraryPath = "library.cache";
#endif
        bool inspect = false, smoke = false, smokeGuitar = false, smokeVideo = false, timing = false, checkGemsOnly = false;
        std::string bakeGemsTo;
        std::string shot = "switch-hero.bmp";
        for (int i = 1; i < argc; ++i) {
            std::string a = argv[i];
            if (a == "--inspect")
                inspect = true;
            else if (a == "--smoke")
                smoke = true;
            else if (a == "--smoke-wii-guitar")
                smoke = smokeGuitar = true;
            else if (a == "--smoke-video")
                smoke = smokeVideo = true; // the smoke test with background video on
            else if (a == "--timing")
                timing = true;
            else if (a == "--screenshot" && i + 1 < argc)
                shot = argv[++i];
            else if (a == "--songs" && i + 1 < argc)
                root = argv[++i];
            else if (a == "--bake-gems" && i + 1 < argc)
                bakeGemsTo = argv[++i];
            else if (a == "--check-gems")
                checkGemsOnly = true;
            else if (a == "--help") {
                std::cout << "switch-hero [--songs FOLDER] [--inspect] [--smoke | --smoke-wii-guitar | --smoke-video] [--timing] [--screenshot FILE.bmp]\n"
                             "            [--bake-gems FILE] [--check-gems]\n";
                return 0;
            } else
                throw std::runtime_error("Unknown argument: " + a);
        }
        // Gem sprites ship pre-rendered in assets/gems.bin (see look.cpp).
        if (!bakeGemsTo.empty()) {
            look::bakeGems(bakeGemsTo);
            std::cout << "Baked gems into " << bakeGemsTo << '\n';
            return 0;
        }
        if (checkGemsOnly) {
            std::string problem;
            if (!look::checkGems(problem)) {
                std::cerr << problem << '\n';
                return 1;
            }
            std::cout << "assets/gems.bin matches the renderer\n";
            return 0;
        }
        std::vector<Entry> entries;
        if (inspect) {
            for (auto &f : scanSongs(root)) {
                Entry e;
                e.folder = f;
                try {
                    auto song = loadSong(f);
                    e.name = song.name;
                    e.artist = song.artist;
                    std::cout << song.name << " | " << song.artist << " | " << song.chart.filename()
                              << " | offset=" << song.offset << "s | stems=" << song.audio.size() << '\n';
                    for (auto &t : song.tracks)
                        std::cout << "  " << t.instrument << " " << difficultyName(t.difficulty) << ": "
                                  << t.notes.size() << " note groups\n";
                    for (auto &w : song.warnings)
                        std::cout << "  WARNING: " << w << '\n';
                } catch (const std::exception &ex) {
                    e.name = f.filename().string();
                    e.error = ex.what();
                    std::cerr << "ERROR " << f << ": " << e.error << '\n';
                }
                entries.push_back(e);
            }
            if (entries.empty()) {
                std::cerr << "No song folders found\n";
                return 1;
            }
            return std::any_of(entries.begin(), entries.end(),
                               [](const Entry &e) { return !e.error.empty(); })
                       ? 1
                       : 0;
        }
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER))
            throw std::runtime_error(SDL_GetError());
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        SDL_Window *window =
            SDL_CreateWindow("Switch Hero - Controller rhythm game", SDL_WINDOWPOS_CENTERED,
                             SDL_WINDOWPOS_CENTERED, W, H, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
        if (!window)
            throw std::runtime_error(SDL_GetError());
        look::renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!renderer)
            look::renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
        if (!renderer)
            throw std::runtime_error(SDL_GetError());
        SDL_RenderSetLogicalSize(renderer, W, H);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        look::init(renderer);
        Settings settings;
        settings.load(config);
        // Until the player picks a language on first start, follow the system.
        lang::set(settings.language >= 0 ? lang::Language(settings.language) : systemLanguage());
        settings.highway = std::clamp(settings.highway, 0, int(highwayThemes.size()) - 1);
        settings.palette = std::clamp(settings.palette, 0, int(look::palettes().size()) - 1);
        look::setPalette(size_t(settings.palette));
        look::setGrain(settings.filmGrain);
        // A big library takes a while to walk, so show progress instead of a
        // black screen. Metadata only: charts are parsed when a song is picked.
        // The song list is cached on the card (see library.hpp). The smoke
        // tests neither read nor write it.
        auto saveLibrary = [&]() {
            if (smoke)
                return;
            try {
                saveLibraryCache(libraryPath, entries);
            } catch (const std::exception &e) {
                SDL_Log("Switch Hero: %s", e.what());
            }
        };
        // Bumped whenever the list changes under the player (a scan, a
        // deletion), so a background check that started before it is stale.
        int libraryVersion = 0;
        // Walks the card while this thread shows the progress: the walk runs on
        // a spare core, and drawing never holds it up. Folders unchanged since
        // `known` reuse their title instead of opening song.ini again.
        auto scanLibrary = [&](const std::vector<Entry> &known) {
            struct Progress {
                std::mutex mutex;
                std::string latest;
                size_t done = 0, total = 0;
            } progress;
            auto walk = std::async(std::launch::async, [&] {
                runInBackground();
                return fret::scanLibrary(root, known, [&](size_t done, size_t total, const std::string &title) {
                    std::lock_guard<std::mutex> lock(progress.mutex);
                    progress.done = done, progress.total = total, progress.latest = title;
                });
            });
            auto draw = [&] {
                // Copied out first: the walk must never wait while a frame presents.
                std::string latest;
                size_t done, total;
                {
                    std::lock_guard<std::mutex> lock(progress.mutex);
                    latest = progress.latest, done = progress.done, total = progress.total;
                }
                if (!total)
                    loadingScreen(tr("looking for songs"), -1, 0, now());
                else
                    loadingScreen(plainTitle(latest), float(done) / float(total), int(done), now());
            };
            do {
                SDL_PumpEvents();
                draw();
            } while (walk.wait_for(std::chrono::milliseconds(16)) != std::future_status::ready);
            entries = walk.get(); // rethrows anything the walk threw
            draw(); // the full bar, once
            ++libraryVersion;
            saveLibrary();
        };
        // Start from the cached list when there is one, and check the card
        // behind the menus; only a first start (or a lost cache) waits on a scan.
        std::vector<Entry> cached = smoke ? std::vector<Entry>{} : loadLibraryCache(libraryPath);
        {
            // A cache written for another songs folder (--songs) does not apply.
            const std::string base = root.lexically_normal().string();
            cached.erase(std::remove_if(cached.begin(), cached.end(),
                                        [&](const Entry &e) {
                                            return e.folder.lexically_normal().string().rfind(base, 0) != 0;
                                        }),
                         cached.end());
        }
        std::atomic<bool> stopRefresh{false};
        std::future<std::vector<Entry>> refresh;
        int refreshVersion = 0;
        if (cached.empty())
            scanLibrary({});
        else {
            entries = cached;
            refreshVersion = libraryVersion;
            refresh = std::async(std::launch::async, [&root, cached, &stopRefresh] {
                runInBackground();
                return fret::scanLibrary(root, cached, {}, &stopRefresh);
            });
        }
        Scores scores;
        scores.load(scoresPath);
        // Career mode: progress, cash and the shop. See career.hpp.
        career::Career career;
        bool careerRun = false;     // the song playing was started from the career
        size_t careerTier = 0, careerSong = 0, shopRow = 0;
        int shopSection = 0, shopCat = 0; // the shop's section (L/R) and category (left/right)
        auto shopWorn = [&](const career::Item &it) {
            if (it.kind == career::Item::Board)
                return settings.highway == it.value;
            if (it.kind == career::Item::Notes)
                return settings.palette == it.value;
            return career::wearing(career, it);
        };
        auto shopList = [&]() {
            std::vector<const career::Item *> out;
            const auto &sec = career::shopSections()[size_t(shopSection)];
            const auto &cat = sec.categories[size_t(std::clamp(shopCat, 0, int(sec.categories.size()) - 1))];
            for (const auto &i : career::shop())
                if (std::find(cat.kinds.begin(), cat.kinds.end(), i.kind) != cat.kinds.end())
                    out.push_back(&i);
            return out;
        };
        int careerSetup = -1;       // >= 0 while a new career picks its difficulty
        unsigned careerSeed = unsigned(SDL_GetTicks());
        std::string careerBand, careerNews, careerCash;
        double careerNewsAt = -1e9;
        bool careerHadEncore = false, careerHadNext = false;
        // A rival duel in progress (career only). See duel.hpp.
        std::unique_ptr<duel::Duel> duelState;
        int duelRival = -1;
        bool duelRun = false;
        uint8_t duelLastFrets = 0;
        int duelOutcome = 0; // 1 won, -1 lost, 0 still playing
        // `career` holds the band career (band.cfg) instead of the solo one while this is set.
        bool bandCareer = false;
        // What a multiplayer run is: the old split-screen versus, a band career
        // gig, a band against a rival, or players battling each other.
        enum class MultiMode { Versus, Band, BandDuel, Battle };
        MultiMode multiMode = MultiMode::Versus;
        bool battleRun = false;  // started from the Battle menu: nothing is paid or unlocked
        size_t battleRow = 0;
        int battleBand = 0;      // Battle menu: 0 alone against the rival, 1 as a band
        // Attacks in multiplayer, per board: the one it is under, the ones in hand.
        std::array<duel::Effect, Controller::maxPlayers> seatFx{};
        std::array<int, Controller::maxPlayers> seatArmed{};
        // The attacks each battler holds, oldest first: rolled when a star
        // phrase arms one, so the player sees what they are about to throw.
        std::array<std::array<duel::Attack, 2>, Controller::maxPlayers> seatHand{};
        std::array<duel::Attack, Controller::maxPlayers> seatThrown{};
        std::array<double, Controller::maxPlayers> seatThrownAt{}, seatStruckAt{};
        std::array<uint8_t, Controller::maxPlayers> seatLastFrets{};
        std::array<int, Controller::maxPlayers> seatStars{};
        std::array<int, Controller::maxPlayers> seatFrom{}; // Battle: who threw the attack a board is under
        double lastRivalStrike = -1e9;
        size_t rivalTarget = 0; // the board the rival's last attack went to
        int bandStarsNow = 0, battleWinner = -1;
        auto attackMode = [&]() { return multiMode == MultiMode::BandDuel || multiMode == MultiMode::Battle; };
        // Three save slots each for Career and Band Career: career-1.cfg ..
        // band-3.cfg next to the settings. An old single career becomes slot 1.
        int saveSlot = 0;
        auto slotFile = [&](bool band, int slot) {
            return (band ? bandPath : careerPath).parent_path() /
                   ((band ? "band-" : "career-") + std::to_string(slot + 1) + ".cfg");
        };
        for (bool band : {false, true}) {
            std::error_code ec;
            const fs::path old = band ? bandPath : careerPath, first = slotFile(band, 0);
            if (fs::exists(old, ec) && !fs::exists(first, ec))
                fs::copy_file(old, first, ec);
        }
        auto careerFile = [&]() { return slotFile(bandCareer, saveSlot); };
        bool pickSlot = false, eraseArmed = false, bookOpen = false;
        int slotRow = 0;
        std::array<career::Career, 3> slots;
        auto loadSlots = [&]() {
            for (int i = 0; i < 3; ++i) {
                slots[size_t(i)].load(slotFile(bandCareer, i));
                slots[size_t(i)].bandMode = bandCareer;
            }
        };
        career.load(slotFile(false, 0)); // the guitarist from tape 1 plays Quickplay too
        // Highways and note colours are earned in careers: Options offers the
        // ones bought on any tape, plus the free ones.
        std::set<int> openBoards, openNotes;
        auto refreshUnlocks = [&]() {
            openBoards.clear(), openNotes.clear();
            auto take = [&](const career::Career &c) {
                for (const auto &i : career::shop())
                    if ((i.kind == career::Item::Board || i.kind == career::Item::Notes) && (i.price == 0 || c.owned.count(i.id)))
                        (i.kind == career::Item::Board ? openBoards : openNotes).insert(i.value);
            };
            for (bool band : {false, true})
                for (int i = 0; i < 3; ++i) {
                    career::Career c;
                    c.load(slotFile(band, i));
                    take(c);
                }
            take(career);
        };
        refreshUnlocks();
        // Puts the solo or the band career in `career`.
        auto useCareer = [&](bool band) {
            bandCareer = band;
            career.load(careerFile());
            career.bandMode = band;
        };
        // What the band wears on stage: the equipped shop items, or one being previewed.
        // A new career starts by making the guitarist (then the difficulty).
        bool charSetup = false;
        int charRow = 0, charStarter = 0;
        avatar::Avatar charDraft;
        auto dress = [&](stage::Cues &c, const career::Item *preview) {
            auto colour = [&](const std::string &id, unsigned fallback) {
                const career::Item *i = career::findItem(id);
                return i ? i->color : fallback;
            };
            c.guitarColor = colour(career.guitar, 0x1f9e99), c.jacketColor = colour(career.jacket, 0x1a1a1c);
            c.pyro = career.pyro && career.owns("stage-pyro");
            c.custom = career.active || charSetup;
            c.avatar = career.avatar;
            if (career.active)
                c.bandName = career.band;
            if (charSetup) {
                c.avatar = charDraft;
                c.avatar.shape = avatar::starters[charStarter].shape;
                c.guitarColor = colour(avatar::starters[charStarter].item, 0x1f9e99);
            }
            if (preview && preview->kind == career::Item::Guitar)
                c.guitarColor = preview->color;
            else if (preview && preview->kind == career::Item::Jacket)
                c.jacketColor = preview->color;
            else if (preview && preview->kind == career::Item::Stage)
                c.pyro = true, c.power = true;
            else if (preview) {
                static career::Career scratch; // wear() only touches the look for these kinds
                career::wear(scratch, c.avatar, *preview);
            }
        };
        auto saveCareer = [&]() {
            try {
                career.save(careerFile());
            } catch (const std::exception &e) {
                SDL_Log("Switch Hero: %s", e.what());
            }
        };
        // How the last finished run compared with the stored best.
        bool newBest = false;
        int previousBest = -1;
        // A run that was consistently early or late suggests an offset fix on the
        // results screen, where the player notices it, rather than sending them
        // back to calibration. 0 when there is nothing worth fixing.
        int offsetTip = 0;
        // The results screen's section breakdown, worked out once per run.
        std::vector<SectionStat> resultSections;
        bool showSections = false;
        bool offsetTipApplied = false;
        SDL_Joystick *virtualPad = nullptr;
        if (smoke) {
            settings = Settings{};
            settings.language = int(lang::Language::English);
            look::setPalette(0);
            lang::set(lang::Language::English);
            int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 6, 15, 0);
            if (index < 0)
                throw std::runtime_error(SDL_GetError());
            virtualPad = SDL_JoystickOpen(index);
            if (!virtualPad)
                throw std::runtime_error(SDL_GetError());
            char guid[33];
            SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(virtualPad), guid, sizeof(guid));
            std::string mapping =
                std::string(guid) +
                ",Switch Hero test "
                "controller,a:b0,b:b1,x:b2,y:b3,back:b4,start:b6,leftshoulder:b9,rightshoulder:b10,dpup:b11,"
                "dpdown:b12,dpleft:b13,dpright:b14,lefttrigger:a4,righttrigger:a5,";
            if (SDL_GameControllerAddMapping(mapping.c_str()) < 0)
                throw std::runtime_error(SDL_GetError());
            SDL_JoystickSetVirtualAxis(virtualPad, 4, -32768);
            SDL_JoystickSetVirtualAxis(virtualPad, 5, -32768);
        }
        Controller controller;
        if (smokeGuitar)
            settings.wiiGuitar = true;
        if (smokeVideo)
            settings.backgroundVideo = true;
        Audio audio;
        audio.start(); // interface sounds work from the song list onward
        enum class Screen { Language, Main, Library, Select, Playing, Paused, Countdown, Results, Settings, Calibrate, Download, Sections, Lobby, Career, Shop, Battle, Welcome };
        // The first start asks for a language before anything else.
        // A first start picks a language, then sees the welcome guide once.
        const bool openerSet = std::getenv("SWITCH_HERO_OPEN") && std::string(std::getenv("SWITCH_HERO_OPEN")) != "welcome";
        Screen screen = settings.language < 0 ? Screen::Language : !settings.welcomed && !openerSet ? Screen::Welcome : Screen::Main;
        int welcomeRow = 0;
        int languageRow = int(lang::current());
        std::string callout;
        double calloutAt = -1;
        Screen previousScreen = Screen::Library;
        double screenChangedAt = -1, scorePopAt = -1, multiplierPopAt = -1, powerFlashAt = -1;
        double shownScore = 0;
        int shownMultiplier = 1;
        int shownMisses = 0, shownCount = -1;
        double lastMissSound = -1e9;
        uint64_t escapeStart = 0;
        bool diagnostics = false;
        int milestone = 0;
        bool wasPower = false;
        std::unique_ptr<Song> song;
        std::unique_ptr<Session> session;
        // Split-screen multiplayer. `multi` is null in single player, and every
        // multiplayer branch below is guarded on it, so the single-player path
        // stays exactly the code it was.
        std::unique_ptr<MultiSession> multi;
        // The song's video.webm behind the highway, when the option is on.
        BackgroundVideo video;
        auto openVideo = [&]() {
            if (settings.backgroundVideo && song && !song->video.empty())
                video.open(song->video); // the same file again only seeks
            else
                video.close();
        };
        // Draws the video frame for the moment the highway shows, full screen
        // and cropped to fill it, dimmed so the notes stay the brightest thing
        // on screen. Nothing is drawn while there is no frame: the room shows.
        auto backdrop = [&](double chartTime) {
            if (!song || !video.active())
                return;
            SDL_Texture *t = video.frame(renderer, videoClock(chartTime, song->offset, song->videoStart));
            if (!t || video.width() <= 0 || video.height() <= 0)
                return;
            const float scale = std::max(float(W) / video.width(), float(H) / video.height());
            const float w = video.width() * scale, h = video.height() * scale;
            const SDL_FRect dst{(W - w) / 2, (H - h) / 2, w, h};
            look::flush();
            SDL_RenderCopyF(renderer, t, nullptr, &dst);
            look::rect(0, 0, W, H, {0, 0, 0, 150});
        };
        // Lobby: who has joined, and what each of them picked.
        struct Seat {
            bool joined = false;
            int partRow = 0, diffRow = 3;
            size_t track = 0;
            // Each player's own look, kept between songs, and which lobby row
            // (part, difficulty, highway, note colours, hand) their pad is changing.
            int highway = -1, palette = -1, field = 1;
            // Lefty mirrors only this player's board; -1 until first set.
            int lefty = -1;
            // The part and difficulty this player asked for, kept across songs:
            // a song without a bass gives them guitar, the next one bass again.
            std::string wantPart = "Guitar";
            int wantDiff = 2;
        };
        constexpr int seatFields = 5;
        std::array<Seat, Controller::maxPlayers> seats;
        int lobbyRow = 0; // 0..3 seat being configured by its own pad
        std::vector<std::string> lobbyParts;
        // Set when the song list was entered from the Multiplayer menu entry, so
        // picking a song goes to the lobby instead of straight into play.
        bool multiplayer = false;
        // Quickplay multiplayer and player-vs-player battles fill the seats
        // first and pick the song after; once the lobby is done, picking a song
        // starts it with everyone's choices.
        bool lobbyFirst = false, seatsReady = false;
        // The lobby's first frame only takes note of what is held, so the button
        // that opened it is not read again as a join or a leave.
        bool lobbySettle = false;
        // Which seat each MultiSession player came from, so a player's board and
        // their pad stay together when seat 2 joins and seat 1 does not.
        std::vector<size_t> lobbySeats;
        // Previous frame's buttons per pad, for edge detection in the lobby and
        // during multiplayer play. Player one's single-player path keeps using
        // `previousButtons`, which is untouched.
        std::array<uint64_t, Controller::maxPlayers> previousSeatButtons{};
        // This frame's held frets per player, so the render can light the fret
        // buttons each of them is holding.
        std::array<uint8_t, Controller::maxPlayers> seatFretsNow{};
        // Celebrations are per player: a streak is one player's, and shouting
        // it across all four boards would tell the other three nothing.
        std::array<std::string, Controller::maxPlayers> seatCallout{};
        std::array<double, Controller::maxPlayers> seatCalloutAt{};
        std::array<int, Controller::maxPlayers> seatMilestone{};
        std::array<int, Controller::maxPlayers> seatShownMisses{};
        std::array<bool, Controller::maxPlayers> seatWasPower{};
        size_t selected = 0, trackIndex = 0;
        // Song list order, and the groups left/right jump between: first letters
        // of the title or artist, or star counts when sorted by best stars.
        static const char *const sortNames[] = {"TITLE", "ARTIST", "STARS"};
        auto groupOf = [&](const Entry &e) -> std::string {
            if (settings.sortMode == 2) {
                const int stars = scores.bestStars(e.folder.filename().string());
                return stars < 0 ? "NEW" : std::to_string(stars) + "*";
            }
            return std::string(1, jumpLetter(sortKey(settings.sortMode == 1 ? e.artist : e.name)));
        };
        auto sortEntries = [&]() {
            const fs::path keep = selected < entries.size() ? entries[selected].folder : fs::path();
            struct Keyed {
                std::string primary, title;
                int stars;
                Entry entry;
            };
            std::vector<Keyed> keyed;
            keyed.reserve(entries.size());
            for (auto &e : entries)
                keyed.push_back({sortKey(settings.sortMode == 1 ? e.artist : e.name), sortKey(e.name),
                                 settings.sortMode == 2 ? scores.bestStars(e.folder.filename().string()) : 0, std::move(e)});
            std::stable_sort(keyed.begin(), keyed.end(), [&](const Keyed &a, const Keyed &b) {
                if (a.stars != b.stars)
                    return a.stars > b.stars; // most stars first, unplayed last
                if (a.primary != b.primary)
                    return a.primary < b.primary;
                return a.title < b.title;
            });
            entries.clear();
            for (auto &k : keyed)
                entries.push_back(std::move(k.entry));
            for (size_t i = 0; i < entries.size(); ++i)
                if (entries[i].folder == keep)
                    selected = i;
        };
        std::string jumpLabel;
        double jumpShownAt = -1;
        sortEntries();
        // Open the list on the song played last.
        for (size_t i = 0; i < entries.size(); ++i)
            if (!settings.lastSong.empty() && entries[i].folder.filename().string() == settings.lastSong)
                selected = i;
        int settingRow = 0, remapping = -1;
        // Menu cursors. optionsPage is -1 on the category list.
        int mainRow = 0, pauseRow = 0, resultRow = 0, optionsPage = -1, optionsTop = 0;
        // The main menu and its Play page (see Screen::Main in the input handling).
        bool playMenu = false;
        // Multiplayer's own page: versus, knockout, or a one-on-one duel.
        bool multiMenu = false;
        int multiRow = 0;
        // Knockout versus: a player whose meter empties is out. A duel is a
        // two-player battle with attacks, side by side.
        bool versusKO = false, duelPvp = false;
        int topRow = 0, playRow = 0;
        std::string downloadNote; // why the downloads were opened, when Career sent the player there
        bool confirmReset = false;
        // Deleting a song from the list asks first; row 0 keeps it.
        bool confirmDelete = false;
        int deleteRow = 0;
        // Resuming from pause counts 3-2-1 first, from here.
        double countdownAt = -1;
        // How long the results screen ignores buttons after a song ends.
        constexpr double resultsLockout = 1.0;
        int countdownShown = 0;
        // Where the options and download screens hand back to.
        Screen optionsReturn = Screen::Main, downloadReturn = Screen::Main;
        // Song setup, as Guitar Hero asks it: which part, then how hard.
        std::vector<std::string> parts;
        int selectStep = 1, partRow = 0, diffRow = 3;
        uint64_t previousButtons = 0;
        // Holding a direction (or the strum bar) in a menu repeats it: once
        // after a pause, then faster the longer it is held. When each held
        // direction started, and when it next repeats; since < 0 when released.
        struct Repeat {
            double since = -1, next = 0;
        };
        std::array<Repeat, 4> repeats{};
        std::array<bool, SDL_NUM_SCANCODES> previousKeys{};
        bool running = true;
        std::string message;
        // The last message that reported success rather than a problem. It
        // draws green while it is still the message shown; anything else is red.
        std::string goodNews;
        auto messageInk = [&] { return message == goodNews ? ink::acid : ink::blood; };
        int smokeFrames = 0;
        double frozen = 0;
        SmoothClock clock;
        // The song clock is read once per frame so judgement and drawing agree.
        bool clockRead = false;
        double frameTime = 0;
        uint32_t clockTicks = 0, previousClockTicks = 0;
        // When this frame's presses really happened. Only SDL events carry a
        // timestamp; polled libnx input is judged at the frame.
        uint32_t pressedAt = 0;
        bool pressStamped = false;
        // The Switch input thread stamps presses on the now() clock instead.
        double pressedAtSeconds = -1, clockSeconds = 0, previousClockSeconds = 0;
        auto readClock = [&](double audioTime) {
            if (!clockRead) {
                frameTime = clock.sync(audioTime, now());
                previousClockTicks = clockTicks;
                clockTicks = SDL_GetTicks();
                previousClockSeconds = clockSeconds;
                clockSeconds = now();
                clockRead = true;
            }
            return frameTime;
        };
        auto songTime = [&]() { return readClock(audio.position() - song->offset - settings.audioMs / 1000); };
        auto restartClock = [&]() {
            clock.reset();
            clockRead = false;
        };
        // A stamp from before the previous clock read belongs to an earlier
        // frame; clamp the age so a stalled event queue cannot throw a press far
        // into the past.
        auto pressTime = [&](double time) {
            if (pressedAtSeconds >= 0 && pressedAtSeconds >= previousClockSeconds)
                return time - std::min(.05, std::max(0.0, clockSeconds - pressedAtSeconds));
            if (pressStamped && !SDL_TICKS_PASSED(previousClockTicks, pressedAt))
                return time - std::min(.05, (clockTicks - pressedAt) / 1000.0);
            return time;
        };
        // The same conversion for a multiplayer seat, whose stamp comes back
        // from its own pad rather than the shared one. The stamp is an absolute
        // now() reading; what Session wants is when the press happened on the
        // song clock. Handing it the raw stamp made every press judge at the
        // frame instead - up to a frame late, and throwing away the whole point
        // of sampling the pads every millisecond.
        //
        // Calibration is deliberately shared: the audio and video offsets are
        // properties of the console and the television, not of a controller, so
        // player one's calibration is the right answer for all four.
        auto seatPressTime = [&](double time, double stamp) {
            if (stamp >= 0 && stamp >= previousClockSeconds)
                return time - std::min(.05, std::max(0.0, clockSeconds - stamp));
            return time;
        };
        // Offset calibration. Audio: tap along to clicks with nothing on screen
        // to follow. Video: the clicks go silent and notes scroll down a highway;
        // tap as they cross the line.
        TapCalibration calibration;
        bool calibratingVideo = false;
        uint8_t calibrationFrets = 0;
        Song calibrationSong;
        calibrationSong.tempos = {{0, 120, 0}};
        Track calibrationTrack;
        for (int beat = 0; beat < 600; ++beat) {
            Note n;
            n.tick = beat * calibrationSong.resolution;
            n.time = beat * .5;
            n.mask = uint8_t(1 << (beat % 4 == 0 ? 2 : beat % 2 ? 1 : 3));
            n.end.fill(n.time);
            calibrationTrack.notes.push_back(n);
        }
        std::unique_ptr<Session> calibrationSession;
        // The Customize page's live preview: a short chart played by itself on
        // a highway drawn into a texture, so a theme or palette is seen moving.
        Song previewSong;
        previewSong.tempos = {{0, 120, 0}};
        Track previewTrack;
        {
            struct Step {
                double beat;
                uint8_t mask;
                double hold = 0; // beats
                Kind kind = Kind::Strum;
                bool star = false;
            };
            // A run up the neck, hammer-ons back down, a star phrase with a
            // sustained chord, an open note, and a closing chord.
            const Step steps[] = {{0, 1},         {.5, 2},   {1, 4},    {1.5, 8},    {2, 16},
                                  {2.5, 8, 0, Kind::Hopo}, {3, 4, 0, Kind::Hopo},   {3.5, 2, 0, Kind::Hopo},
                                  {4, 5, 1.2, Kind::Strum, true}, {5.5, 10, 0, Kind::Strum, true},
                                  {6.5, 32},      {7, 24, .8}};
            const int res = previewSong.resolution;
            for (const auto &st : steps) {
                Note n;
                n.tick = Tick(st.beat * res), n.time = st.beat * .5, n.mask = st.mask, n.kind = st.kind;
                n.phrase = st.star ? 0 : -1;
                for (int l = 0; l < 6; ++l) {
                    const bool held = (st.mask & (1 << l)) && st.hold > 0;
                    n.end[size_t(l)] = n.time + (held ? st.hold * .5 : 0);
                    n.endTick[size_t(l)] = n.tick + (held ? Tick(st.hold * res) : 0);
                }
                previewTrack.notes.push_back(n);
            }
            previewTrack.phrases = {{Tick(4 * res), Tick(6 * res)}};
        }
        std::unique_ptr<Session> previewSession;
        double previewClock = 1e9;
        SDL_Texture *previewTarget = nullptr;
        // The live highway preview of Options > Customize, also used by the shop:
        // `theme` carries the highway to show (the note colours are look::lanes).
        auto drawHighwayPreview = [&](const Settings &theme, float cx, float top, float h, double ui) {
                        // Autoplay: frets go down as notes reach the line and stay
                        // down through sustains; the chart restarts every loop.
                        const double loop = 5.6, t = std::fmod(ui, loop) - 1.6;
                        if (!previewSession || t < previewClock)
                            previewSession = std::make_unique<Session>(previewSong, previewTrack);
                        previewClock = t;
                        uint8_t held = 0;
                        bool open = false;
                        for (const auto &n : previewTrack.notes) {
                            if (std::abs(n.time - t) < .03) {
                                open = open || n.mask == 32;
                                held |= n.mask & 31;
                            }
                            for (int l = 0; l < 5; ++l)
                                if ((n.mask & (1 << l)) && n.time <= t && t < n.end[size_t(l)])
                                    held |= uint8_t(1 << l);
                        }
                        previewSession->update(t, held, false, open);
                        if (!previewTarget)
                            previewTarget = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                                                              SDL_TEXTUREACCESS_TARGET, W, H);
                        look::flush();
                        if (previewTarget && SDL_SetRenderTarget(renderer, previewTarget) == 0) {
                            SDL_SetRenderDrawColor(renderer, 10, 10, 14, 255);
                            SDL_RenderClear(renderer);
                            // Sustains are drawn while their head is within this of the line.
                            const double keep = longestSustain;
                            longestSustain = std::max(keep, 1.0);
                            highway(previewSong, *previewSession, theme, t, held, ui);
                            longestSustain = keep;
                            look::flush();
                            SDL_SetRenderTarget(renderer, nullptr);
                            // The board and fret buttons, cropped from the full frame.
                            const SDL_Rect crop{300, 96, 680, 604};
                            const float w = h * crop.w / crop.h;
                            const SDL_FRect dest{cx - w / 2, top, w, h};
                            rect(dest.x - 4, dest.y - 4, dest.w + 8, dest.h + 8, {0, 0, 0, 170});
                            look::flush();
                            SDL_RenderCopyF(renderer, previewTarget, &crop, &dest);
                        }
                            };
        auto startCalibration = [&](bool video) {
            calibratingVideo = video;
            calibration = TapCalibration{};
            calibration.period = .5; // 120 BPM
            calibrationFrets = 0;
            calibrationSession = std::make_unique<Session>(calibrationSong, calibrationTrack);
            look::prepareGems();
            try {
                audio.loadClicks(120);
                audio.silence(video);
                restartClock();
                message.clear();
                screen = Screen::Calibrate;
            } catch (const std::exception &e) {
                audio.stop();
                message = e.what();
            }
        };
        // Audio is measured on the raw song clock, so its result is the offset
        // itself. Video is measured with the audio offset applied, so its result
        // corrects the current visual offset.
        auto calibrationTime = [&]() {
            return readClock(audio.position() - (calibratingVideo ? settings.audioMs / 1000 : 0));
        };
        auto calibrationResult = [&]() {
            const double ms = std::round(calibration.median() * 1000);
            return std::clamp(calibratingVideo ? settings.videoMs - ms : ms, -500.0, 500.0);
        };
        // Chart downloads from Chorus Encore. Created on first use, which is also
        // when networking starts.
        std::unique_ptr<Downloader> downloader;
        Downloader::View downloads;
        // FTP mode (Plus on the download screen): a server sharing the songs
        // folder only. Declared after the downloader, whose network it uses,
        // so it is stopped before that network goes down.
        std::unique_ptr<FtpServer> ftp;
        FtpServer::Status ftpStatus; // read once a frame
        bool ftpCardChanged = false; // files changed over FTP: check the library again
        auto ftpRunning = [&]() { return ftp && ftpStatus.running; };
        auto setFtp = [&](bool on) {
#ifdef __SWITCH__
            // A long copy must not be cut off by the console going to sleep.
            appletSetMediaPlaybackState(on);
#endif
            if (!on) {
                if (ftp) {
                    ftp->stop();
                    ftpStatus = ftp->status();
                    ftpCardChanged = ftpCardChanged || ftpStatus.changes > 0;
                }
                return;
            }
            try {
                if (!downloader)
                    throw std::runtime_error("Networking is not available");
                downloader->startNetwork();
                if (!ftp)
                    ftp = std::make_unique<FtpServer>(root);
                ftp->start();
                ftpStatus = ftp->status();
                message.clear();
            } catch (const std::exception &e) {
#ifdef __SWITCH__
                appletSetMediaPlaybackState(false);
#endif
                message = e.what();
            }
        };
        std::string query;
        bool typing = false; // desktop only; the Switch uses the system keyboard
        size_t downloadRow = 0;
        // The chart being listened to on the download screen (its md5), and why
        // the last one would not play.
        std::string listenMd5, listenError;
        int downloadsSeen = 0;
        // Cover of the highlighted chart: requested once the cursor rests on it,
        // decoded off the main thread, then uploaded here.
        std::string artUrl;
        double artUrlAt = 0;
        bool artRequested = false, artSettled = false;
        SDL_Texture *downloadArt = nullptr;
        std::future<look::Image> artDecoding;
        std::vector<std::future<look::Image>> staleArt;
        std::vector<bool> owned; // which results are already in the library
        size_t ownedFor = 0;
        int ownedAt = -1;
        auto openSearch = [&]() {
#ifdef __SWITCH__
            if (askText(tr("Song, artist or charter"), query)) {
                downloader->search(query);
                downloadRow = 0;
            }
#else
            typing = true;
            SDL_StartTextInput();
#endif
        };
        SDL_Texture *albumArt = nullptr;
        // Covers that are done with. Destroying a texture that this frame's
        // queued draws still use makes the renderer stop and flush, which cost a
        // whole frame per cursor step; they go after the frame is presented.
        std::vector<SDL_Texture *> retired;
        auto retire = [&](SDL_Texture *&t) {
            if (t)
                retired.push_back(t);
            t = nullptr;
        };
        // Song preview on the song list: which song is playing, since when, and
        // when the cursor last moved (a preview waits for it to settle).
        std::string previewFolder;
        bool previewActive = false;
        // Stems for the next preview, opened and seeked off the main thread.
        std::future<std::shared_ptr<Audio::Prepared>> previewLoading;
        std::string previewLoadingFolder;
        std::vector<std::future<std::shared_ptr<Audio::Prepared>>> stalePreviews;
        double previewStartedAt = 0, selectionChangedAt = 0;
        // Charts load in the background. Moving the cursor only asks for the
        // song; once it rests for a moment a loader thread parses the chart and
        // decodes the cover, and the result is installed if it is still wanted.
        // Parsing on every step used to hitch the list on each move.
        std::future<Loaded> loading;
        std::vector<std::future<Loaded>> staleLoads; // superseded; dropped once done
        bool loadPending = false, messageFromLoad = false;
        auto install = [&](Loaded &&l) {
            retire(albumArt);
            albumArt = look::uploadArtwork(l.art);
            if (l.song) {
                song = std::move(l.song);
                longestSustain = 0;
                for (const auto &track : song->tracks)
                    for (const auto &note : track.notes)
                        for (double end : note.end)
                            longestSustain = std::max(longestSustain, end - note.time);
            } else {
                message = l.error, messageFromLoad = true;
                if (selected < entries.size())
                    entries[selected].error = l.error;
            }
        };
        // The cursor moved: drop the old song and queue the new one.
        auto selectEntry = [&]() {
            selectionChangedAt = now();
            song.reset();
            trackIndex = 0;
            retire(albumArt);
            if (messageFromLoad)
                message.clear(), messageFromLoad = false;
            if (loading.valid())
                staleLoads.push_back(std::move(loading));
            loadPending = !entries.empty();
        };
        // Loads the selected song right now, for the places that need it at once.
        auto loadSelected = [&]() {
            selectEntry();
            loadPending = false;
            if (!entries.empty())
                install(loadEntry(entries[selected].folder));
        };
        auto loadInFlight = [&]() { return loadPending || loading.valid(); };
        // Finishes whatever load the selection is waiting on, blocking if it must.
        auto finishLoad = [&]() {
            if (loadPending)
                loadSelected();
            else if (loading.valid()) {
                auto l = loading.get();
                if (selected < entries.size() && entries[selected].folder == l.folder && !song)
                    install(std::move(l));
            }
        };
        // Automatic practice chunks are named "Part N" by the core; translate those.
        auto sectionName = [](const std::string &name) {
            return name.rfind("Part ", 0) == 0 ? tr("Part {}", name.substr(5)) : name;
        };
        // Practice mode: a chosen run of sections, looped. `runStart` is where
        // the count-in counts down to: 0 for a whole song, the section otherwise.
        bool practiceMode = false;
        std::vector<Section> practiceList;
        size_t practiceFirst = 0, practiceLast = 0;
        int practiceStep = 0; // 0 choosing the first section, 1 the last
        size_t sectionRow = 0;
        double practiceFrom = 0, practiceTo = 0, runStart = 0;
        int practiceLoops = 0, lastLoopPct = -1;
        std::map<std::string, std::pair<size_t, size_t>> practiceMemory; // by song folder, this session
        constexpr double practicePreroll = 2.0, practiceLead = .6;
        // Where the audio restarts for a loop, and the silence before it.
        auto practiceAudio = [&](double &lead) {
            double at = practiceFrom - practicePreroll + song->offset;
            lead = practiceLead;
            if (at < 0)
                lead -= at, at = 0;
            return at;
        };
        // The solo call-out's second line ("+2,300"), and the last solo shown.
        std::string calloutSub;
        double shownSoloAt = -1e9, lastMissRumble = -1e9;
        // The final boss's song: Shout at the Devil when the library has it,
        // otherwise the heaviest chart the library has.
        auto bossSong = [&](const std::vector<career::Tier> &tiers) {
            for (const auto &e : entries) {
                std::string n = e.name;
                for (auto &ch : n)
                    ch = char(std::tolower(static_cast<unsigned char>(ch)));
                if (e.error.empty() && n.find("shout at the devil") != std::string::npos)
                    return career::Gig{e.folder.filename().string(), e.name, e.artist, -1};
            }
            career::Gig heaviest;
            for (const auto &t : tiers)
                for (const auto &g : t.songs)
                    if (heaviest.folder.empty() || g.rating > heaviest.rating)
                        heaviest = g;
            return heaviest;
        };
        // Setlists for a new (or rebuilt) career; a band career saves its boss's
        // song for the Inferno instead of a venue.
        size_t chartedSongs = 0; // songs with a guitar chart at the last difficulty dealt
        auto buildTiers = [&](int difficulty) {
            std::vector<std::pair<fs::path, std::pair<std::string, std::string>>> pool;
            // Band careers and Expert careers end in the Inferno, against Lived.
            const bool inferno = bandCareer || difficulty == 3;
            career::Gig boss;
            if (inferno)
                boss = bossSong({});
            for (const auto &e : entries)
                if (e.error.empty() && (boss.folder.empty() || e.folder.filename().string() != boss.folder))
                    pool.push_back({e.folder, {e.name, e.artist}});
            auto tiers = career::buildSetlists(pool, difficulty, &chartedSongs);
            if (inferno && !tiers.empty()) {
                if (boss.folder.empty())
                    boss = bossSong(tiers);
                career::addFinalBoss(tiers, boss);
            }
            return tiers;
        };
        // A rival is open in the Battle menu once a career has reached them.
        career::Career soloSave, bandSave;
        auto rivalReached = [&](const career::Career &c, int r) {
            if (c.beaten.count(r))
                return true;
            for (size_t t = 0; t < c.tiers.size(); ++t)
                if (c.tiers[t].rival == r && c.duelOpen(scores, t))
                    return true;
            return false;
        };
        auto rivalSong = [&](const career::Career &c, int r) {
            for (const auto &t : c.tiers)
                if (t.rival == r)
                    return t.duel;
            return career::Gig{};
        };
        auto openBattle = [&]() {
            // Read both careers as they are on the card, whichever one `career` holds.
            if (bandCareer)
                bandSave = career, soloSave.load(careerPath);
            else
                soloSave = career, bandSave.load(bandPath);
            bandSave.bandMode = true;
            battleRow = std::min<size_t>(battleRow, duel::rivals().size());
            screen = Screen::Battle;
        };
        // The Battle menu lists rivals in the order a career meets them, Lived last.
        auto battleRival = [&](size_t row) {
            static const int order[7] = {0, 1, 2, 4, 5, 6, duel::finalBoss};
            return row < 7 ? order[row] : -1;
        };
        auto battleOpen = [&](int r) {
            const bool band = duel::rivals()[size_t(r)].bandOnly;
            return rivalReached(bandSave, r) || (!band && rivalReached(soloSave, r));
        };
        // Fresh run state shared by a whole song and each practice loop.
        auto newRun = [&]() {
            session = std::make_unique<Session>(*song, song->tracks[trackIndex]);
            session->gamepadMode = settings.gamepad && !settings.wiiGuitar;
            session->noFail = (settings.noFail || practiceMode) && !duelRun;
            duelState.reset();
            duelOutcome = 0;
#ifndef __SWITCH__
            if (const char *d = std::getenv("SWITCH_HERO_DUEL"))
                duelRun = true, duelRival = std::atoi(d) % 7, session->noFail = true;
#endif
            if (duelRun)
                duelState = std::make_unique<duel::Duel>(*session->track, duelRival, uint32_t(SDL_GetTicks()));
#ifndef __SWITCH__
            if (const char *fx = std::getenv("SWITCH_HERO_DUEL_FX"); fx && duelState) {
                const std::string f = fx;
                auto &e = duelState->onPlayer;
                e.kind = f == "lefty" ? duel::Attack::Lefty : f == "speed" ? duel::Attack::Speed
                       : f == "blackout" ? duel::Attack::Blackout : duel::Attack::String;
                e.from = 0, e.until = 1e9, e.lane = 1, e.presses = 4;
                duelState->armed = 1;
            }
#endif
            session->window = Session::windowFor(session->track->difficulty, settings.hitWindow);
            if (practiceMode)
                session->startAt(practiceFrom);
            callout.clear(), calloutSub.clear(), calloutAt = -1, milestone = 0, wasPower = false;
            shownMisses = 0, shownCount = -1, shownScore = 0, shownMultiplier = 1, shownSoloAt = -1e9;
        };
        auto start = [&]() {
            if (!song)
                return;
            try {
                look::prepareGems();
                if (practiceMode) {
                    double lead;
                    const double at = practiceAudio(lead);
                    audio.loadAt(*song, at, lead);
                    runStart = practiceFrom;
                    practiceLoops = 0, lastLoopPct = -1;
                } else {
                    audio.load(*song);
                    runStart = 0;
                }
                multi.reset(); // single player owns the screen again
                newRun();
                openVideo();
                previewActive = false, previewFolder.clear(); // load() replaced the preview
                settings.lastSong = song->folder.filename().string();
                audio.pause(false);
                restartClock();
                newBest = false, previousBest = -1;
                screen = Screen::Playing;
                message.clear();
            } catch (const std::exception &e) {
                audio.stop();
                message = e.what();
                screen = Screen::Library;
            }
        };
        // The rows a seat's part cycles through: the song's own parts, or
        // every part there is while the song is still to be picked.
        auto seatParts = [&]() {
            lobbyParts = song && !lobbyFirst ? songParts(*song) : std::vector<std::string>(partNames.begin(), partNames.end());
            for (auto &s : seats) {
                int row = -1;
                for (size_t i = 0; i < lobbyParts.size(); ++i)
                    if (lobbyParts[i] == s.wantPart)
                        row = int(i);
                if (row < 0) // a part this song lacks: guitar, else its first part
                    for (size_t i = 0; i < lobbyParts.size(); ++i)
                        if (row < 0 && lobbyParts[i] == "Guitar")
                            row = int(i);
                s.partRow = std::max(row, 0);
                s.diffRow = song && !lobbyFirst && !lobbyParts.empty()
                                ? nearestDifficulty(*song, lobbyParts[size_t(s.partRow)], s.wantDiff)
                                : s.wantDiff;
            }
        };
        // Everyone's asked-for part and difficulty, fitted to the song just picked.
        auto fitSeats = [&]() {
            const bool was = lobbyFirst;
            lobbyFirst = false;
            seatParts();
            lobbyFirst = was;
        };
        auto openLobby = [&]() {
            if (!song && !lobbyFirst)
                return;
            for (auto &s : seats) {
                // A fresh seat, keeping the player's highway, colours and hand.
                const int highway = s.highway < 0 ? settings.highway : s.highway;
                const int palette = s.palette < 0 ? settings.palette : s.palette;
                const int lefty = s.lefty;
                s = Seat{};
                s.highway = highway, s.palette = palette, s.lefty = lefty;
                s.wantPart = partNames[size_t(std::clamp(settings.part, 0, int(partNames.size()) - 1))];
                s.wantDiff = careerRun ? career.difficulty : settings.difficulty;
            }
            // Player one starts with their solo lefty setting; everyone else
            // starts right-handed. Each seat keeps its pick between songs.
            for (size_t i = 0; i < seats.size(); ++i)
                if (seats[i].lefty < 0)
                    seats[i].lefty = i == 0 && settings.lefty ? 1 : 0;
            // Player one is already here: they are the one who picked the song.
            seats[0].joined = true;
            seatParts();
            seatsReady = false, lobbySettle = true;
            lobbyRow = 0;
            message.clear();
            screen = Screen::Lobby;
        };
        // Multiplayer attacks: a band throws at the rival, battlers at each other.
        auto throwAttack = [&](size_t i, double time) {
            --seatArmed[i];
            // The oldest attack in hand goes first.
            const duel::Attack held = seatHand[i][0];
            seatHand[i][0] = seatHand[i][1], seatHand[i][1] = duel::Attack::None;
            if (multiMode == MultiMode::BandDuel && duelState) {
                duelState->armed = 1;
                seatThrown[i] = duelState->fire(time), seatThrownAt[i] = time;
                // An attack also pulls any bandmate who dropped out back in.
                for (size_t k = 0; k < multi->size(); ++k)
                    if (multi->isOut(k))
                        multi->out[k] = 0, (*multi)[k].meter = MultiSession::reviveMeter, multi->savedAt = time;
                audio.playSfx(Sfx::StarPower);
                return;
            }
            // Battle: it lands on the leader among the others still standing.
            int target = -1;
            for (size_t k = 0; k < multi->size(); ++k)
                if (k != i && !multi->isOut(k) && (target < 0 || (*multi)[k].score > (*multi)[size_t(target)].score))
                    target = int(k);
            if (target < 0)
                return;
            duel::Effect e;
            e.kind = held != duel::Attack::None ? held : duel::pickAttack(uint64_t(time * 1000) * 4 + i);
            e.from = time, e.until = time + duel::Duel::attackLife;
            if (e.kind == duel::Attack::String)
                e.lane = int(uint64_t(time * 977) % 3), e.presses = duel::Duel::stringPresses,
                e.until = time + duel::Duel::attackLife * 1.5;
            seatFx[size_t(target)] = e, seatFrom[size_t(target)] = int(i), seatStruckAt[size_t(target)] = time;
            auto &victim = (*multi)[size_t(target)];
            victim.meter = std::max(0.0, victim.meter - duel::Duel::attackDamage * .75);
            seatThrown[i] = e.kind, seatThrownAt[i] = time;
            audio.playSfx(Sfx::StarPower);
        };
        // Where a multiplayer run goes back to.
        auto multiHome = [&]() {
            return careerRun ? Screen::Career : battleRun && !lobbyFirst ? Screen::Battle : Screen::Library;
        };
        // The end of a band or battle run: stars, the winner, and what the career makes of it.
        auto finishMulti = [&](bool failed) {
            std::vector<int> stars;
            for (size_t i = 0; i < multi->size(); ++i) {
                seatStars[i] = failed ? 0 : starsFor((*multi)[i].accuracy(), false);
                stars.push_back(seatStars[i]);
            }
            bandStarsNow = failed ? 0 : career::bandAverage(stars);
            if (multiMode == MultiMode::Battle) {
                // The last one standing, or the fullest meter, then the best score.
                battleWinner = 0;
                for (size_t i = 1; i < multi->size(); ++i) {
                    const auto &a = (*multi)[i], &b = (*multi)[size_t(battleWinner)];
                    const bool aIn = !multi->isOut(i), bIn = !multi->isOut(size_t(battleWinner));
                    if (std::make_tuple(aIn, a.meter, a.score) > std::make_tuple(bIn, b.meter, b.score))
                        battleWinner = int(i);
                }
                return;
            }
            const bool isDuel = multiMode == MultiMode::BandDuel && duelState;
            if (isDuel)
                duelOutcome = !failed && (duelState->rivalOut() || multi->bandMeter() >= duelState->rivalMeter) ? 1 : -1;
            if (!careerRun || careerTier >= career.tiers.size())
                return;
            const auto &tier = career.tiers[careerTier];
            careerCash.clear(), careerNewsAt = now();
            if (isDuel) {
                const auto &rv = duel::rivals()[size_t(duelRival)];
                if (duelOutcome > 0) {
                    if (!career.beaten.count(duelRival)) {
                        career.beaten.insert(duelRival);
                        const int prize = career::Career::duelPrize(duelRival);
                        career.cash += prize;
                        careerCash = tr("+${} prize", grouped(prize));
                    }
                    if (duelRival == duel::finalBoss)
                        careerNews = tr("{} sent {} back downstairs. Legends forever!", career.band, rv.name);
                    else if (careerTier + 1 < career.tiers.size())
                        careerNews = tr("You beat {}! NEW VENUE: {}", rv.name,
                                        tr(career::venues()[size_t(career.tiers[careerTier + 1].venue)].name));
                    else
                        careerNews = tr("You beat {}! {} rules the world", rv.name, career.band);
                } else
                    careerNews = tr("{} wins this one. Throw more attacks!", rv.name);
            } else if (failed || tier.songs.empty()) {
                careerNews = tr("The crowd booed the band off. Everyone has to play!");
            } else {
                const auto &gig = tier.songs[std::min(careerSong, tier.songs.size() - 1)];
                career.recordBand(gig, bandStarsNow);
                const int earned = career.award(gig, careerTier, bandStarsNow);
                careerCash = earned ? tr("+${} cash", grouped(earned)) : std::string();
                if (!careerHadNext && career.tierOpen(scores, careerTier + 1))
                    careerNews = tr("NEW VENUE: {}", tr(career::venues()[size_t(career.tiers[careerTier + 1].venue)].name));
                else if (!careerHadEncore && career.encoreOpen(scores, careerTier))
                    careerNews = tr("ENCORE! The crowd wants one more");
                else
                    careerNews = tr("Gig done at {}", tr(career::venues()[size_t(tier.venue)].name));
            }
            saveCareer();
        };
        auto startMulti = [&]() {
            if (!song)
                return;
            std::vector<const Track *> tracks;
            std::vector<size_t> whose; // seat index behind each track, in order
            for (size_t p = 0; p < seats.size(); ++p) {
                if (!seats[p].joined)
                    continue;
                const std::string part =
                    lobbyParts.empty() ? std::string() : lobbyParts[size_t(seats[p].partRow)];
                const int index = findTrack(*song, part, seats[p].diffRow);
                if (index < 0) {
                    message = tr("Player {} has no chart for that difficulty", p + 1);
                    audio.playSfx(Sfx::Back);
                    return;
                }
                seats[p].track = size_t(index);
                tracks.push_back(&song->tracks[size_t(index)]);
                whose.push_back(p);
            }
            if (tracks.size() < 2) {
                message = tr("Multiplayer needs at least two players");
                audio.playSfx(Sfx::Back);
                return;
            }
            try {
                // Every player's gems, fret buttons and highway surface are made
                // now: fret buttons cannot be baked while a pane is being drawn,
                // and painting a surface there would stall that frame.
                for (size_t p : whose) {
                    look::preparePalette(size_t(seats[p].palette));
                    look::prepareBoard(highwayThemes[size_t(seats[p].highway)].surface);
                }
                look::preparePalette(size_t(settings.palette));
                audio.load(*song);
                multi = std::make_unique<MultiSession>(*song, tracks, settings.hitWindow);
                lobbySeats = whose;
                openVideo();
                // Band rules, attacks and the rival, for the modes that have them.
                multi->band = multiMode == MultiMode::Band || multiMode == MultiMode::BandDuel;
                seatFx.fill(duel::Effect{}), seatArmed.fill(0), seatThrown.fill(duel::Attack::None);
                for (auto &h : seatHand)
                    h.fill(duel::Attack::None);
                seatThrownAt.fill(-1e9), seatStruckAt.fill(-1e9), seatLastFrets.fill(0), seatStars.fill(0), seatFrom.fill(-1);
                lastRivalStrike = -1e9, bandStarsNow = 0, battleWinner = -1, duelOutcome = 0;
                duelState.reset();
                if (multiMode == MultiMode::BandDuel)
                    duelState = std::make_unique<duel::Duel>(*tracks.front(), duelRival, uint32_t(SDL_GetTicks()));
                stage::reset();
                for (auto &p : multi->players)
                    p.gamepadMode = settings.gamepad && !settings.wiiGuitar;
                // The rock meter still moves and still reads red on a player's own
                // board, but nobody is ejected: see MultiSession's comment.
                session.reset();
                previewActive = false, previewFolder.clear();
                settings.lastSong = song->folder.filename().string();
                audio.pause(false);
                restartClock();
                callout.clear(), calloutAt = -1, milestone = 0, wasPower = false;
                newBest = false, previousBest = -1;
                shownMisses = 0, shownCount = -1, shownScore = 0, shownMultiplier = 1;
                // One shared stream for everyone, so the guitar is never ducked:
                // muting it because one of four players is struggling would
                // punish the other three for their mistake.
                audio.muteGuitar(false);
                // Count everyone in, as resuming does. Four players cannot all
                // be watching the moment the song is picked, and the first notes
                // arrive too soon for whoever looked away.
                audio.pause(true);
                countdownAt = now(), countdownShown = 0;
                pauseRow = 0;
                seatCallout.fill(std::string());
                seatCalloutAt.fill(-1);
                seatMilestone.fill(0);
                seatShownMisses.fill(0);
                seatWasPower.fill(false);
                screen = Screen::Countdown;
                message.clear();
            } catch (const std::exception &e) {
                audio.stop();
                multi.reset();
                message = e.what();
                screen = Screen::Library;
            }
        };
        // The difficulty rows run easy to expert, top to bottom.
        auto selectedPart = [&]() { return parts.empty() ? std::string() : parts[size_t(partRow)]; };
        auto openSelect = [&](bool askPart) {
            if (!song)
                return;
            parts = songParts(*song);
            partRow = 0;
            for (size_t i = 0; i < parts.size(); ++i)
                if (partIndex(parts[i]) == settings.part)
                    partRow = int(i);
            diffRow = nearestDifficulty(*song, selectedPart(), settings.difficulty);
            // A song with one part goes straight to its difficulties.
            selectStep = askPart && parts.size() > 1 ? 0 : 1;
            message.clear();
            screen = Screen::Select;
        };
        // Practice: the next loop starts at once from the open streams.
        auto restartLoop = [&]() {
            double lead;
            const double at = practiceAudio(lead);
            audio.rewind(at, lead);
            newRun();
            audio.pause(false);
            restartClock();
            screen = Screen::Playing;
        };
        auto openSections = [&]() {
            practiceList = practiceSections(*song);
            const auto remembered = practiceMemory.find(song->folder.string());
            if (remembered != practiceMemory.end() && remembered->second.second < practiceList.size())
                practiceFirst = remembered->second.first, practiceLast = remembered->second.second;
            else
                practiceFirst = practiceLast = 0;
            sectionRow = practiceFirst, practiceStep = 0;
            message.clear();
            screen = Screen::Sections;
        };
        // The title menu opens straight away; the selected chart loads in the
        // background like any cursor move, so a big chart or a slow cover never
        // holds the game on the finished loading screen. The smoke test plays
        // at once, so it loads up front.
        if (smoke)
            loadSelected();
        else
            selectEntry();
        if (smoke) {
            if (!song)
                throw std::runtime_error("Smoke test needs a valid song");
            start();
            if (screen != Screen::Playing)
                throw std::runtime_error(message);
        }
        while (running) {
#ifdef __SWITCH__
            if (!appletMainLoop())
                break;
#endif
            clockRead = false;
            pressStamped = false;
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                const bool pressEvent =
                    event.type == SDL_CONTROLLERBUTTONDOWN || (event.type == SDL_KEYDOWN && !event.key.repeat) ||
                    (event.type == SDL_CONTROLLERAXISMOTION && event.caxis.value > 16000 &&
                     (event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ||
                      event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
                if (pressEvent && (!pressStamped || SDL_TICKS_PASSED(pressedAt, event.common.timestamp)))
                    pressedAt = event.common.timestamp, pressStamped = true;
                if (typing && event.type == SDL_TEXTINPUT && query.size() < 100)
                    query += event.text.text;
                if (typing && event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_BACKSPACE)
                    while (!query.empty()) {
                        // Drop one whole UTF-8 character.
                        const bool lead = (static_cast<unsigned char>(query.back()) & 0xC0) != 0x80;
                        query.pop_back();
                        if (lead)
                            break;
                    }
                if (event.type == SDL_QUIT)
                    running = false;
                if (event.type == SDL_RENDER_TARGETS_RESET || event.type == SDL_RENDER_DEVICE_RESET) {
                    look::rebuild();
                    SDL_DestroyTexture(previewTarget); // made again on the next preview frame
                    previewTarget = nullptr;
                }
                if (!smoke && event.type == SDL_WINDOWEVENT &&
                    event.window.event == SDL_WINDOWEVENT_FOCUS_LOST && screen == Screen::Playing) {
                    frozen = audio.position() - song->offset;
                    audio.pause(true);
                    screen = Screen::Paused;
                }
                if (event.type == SDL_CONTROLLERDEVICEREMOVED && screen == Screen::Playing) {
                    frozen = audio.position() - song->offset;
                    audio.pause(true);
                    screen = Screen::Paused;
                    message = tr("Controller disconnected");
                }
            }
            if (virtualPad && session && screen == Screen::Playing) {
                for (int b = 0; b < 15; ++b)
                    SDL_JoystickSetVirtualButton(virtualPad, b, 0);
                SDL_JoystickSetVirtualAxis(virtualPad, 4, -32768);
                SDL_JoystickSetVirtualAxis(virtualPad, 5, -32768);
                if (session->next < session->track->notes.size()) {
                    const auto &note = session->track->notes[session->next];
                    double t = audio.position() - song->offset;
                    if (t >= note.time - .015 && t <= note.time + .08) {
                        if (smokeGuitar)
                            SDL_JoystickSetVirtualButton(virtualPad, 11, 1);
                        else if (note.mask == 32)
                            SDL_JoystickSetVirtualButton(virtualPad, settings.controls().open, 1);
                        for (int l = 0; l < 5; ++l)
                            if (note.mask & (1 << l)) {
                                int b = settings.controls().frets[size_t(l)];
                                if (b >= 32)
                                    SDL_JoystickSetVirtualAxis(virtualPad, b - 28, 32767);
                                else
                                    SDL_JoystickSetVirtualButton(virtualPad, b, 1);
                            }
                    }
                }
                SDL_JoystickUpdate();
            }
            controller.updateRumble();
            const bool wasConnected = controller.connected();
            float whammyInput = 0;
            uint64_t buttons = controller.read(settings.wiiGuitar, screen == Screen::Playing || screen == Screen::Calibrate,
                                               &pressedAtSeconds, 0, &whammyInput),
                     pressed = buttons & ~previousButtons;
            if (wasConnected && !controller.connected() && screen == Screen::Playing) {
                frozen = audio.position() - song->offset;
                audio.pause(true);
                screen = Screen::Paused;
                message = tr("Controller disconnected");
            }
            const auto *keys = SDL_GetKeyboardState(nullptr);
            auto key = [&](SDL_Scancode k) { return keys[k] && !previousKeys[k]; };
            auto press = [&](int b) { return bool(pressed & bit(b)); };
            bool up = press(11) || key(SDL_SCANCODE_UP), down = press(12) || key(SDL_SCANCODE_DOWN),
                 left = press(13) || key(SDL_SCANCODE_LEFT), right = press(14) || key(SDL_SCANCODE_RIGHT);
            {
                // Not where up and down strum (a song, the count-in, calibration),
                // and not on the delete prompt, where holding would flip the answer.
                const bool menu = screen != Screen::Playing && screen != Screen::Countdown &&
                                  screen != Screen::Calibrate && !confirmDelete && remapping < 0 && !typing;
                const std::array<std::pair<int, SDL_Scancode>, 4> held = {
                    std::pair{11, SDL_SCANCODE_UP}, {12, SDL_SCANCODE_DOWN}, {13, SDL_SCANCODE_LEFT}, {14, SDL_SCANCODE_RIGHT}};
                bool *fire[4] = {&up, &down, &left, &right};
                const double t = now();
                for (size_t i = 0; i < 4; ++i) {
                    auto &r = repeats[i];
                    if (!menu || !((buttons & bit(held[i].first)) || keys[held[i].second])) {
                        r.since = -1;
                        continue;
                    }
                    if (r.since < 0) {
                        // The press itself already counted; the first repeat waits.
                        r.since = t, r.next = t + .35;
                    } else if (t >= r.next) {
                        *fire[i] = true;
                        r.next = t + (t - r.since > 1.6 ? .045 : .09);
                    }
                }
            }
            bool accept = press(1) || key(SDL_SCANCODE_RETURN), back = press(4) || key(SDL_SCANCODE_ESCAPE),
                 pause = press(6) || key(SDL_SCANCODE_P);
            // Guitar frets act as menu shortcuts only outside gameplay.
            // Holding Minus for two seconds always gets back to the song list on
            // normal controls, whatever the controller mode is set to.
            if (buttons & bit(4)) {
                if (!escapeStart)
                    escapeStart = SDL_GetTicks64();
                else if (SDL_GetTicks64() - escapeStart > 2000 && screen != Screen::Library &&
                         screen != Screen::Main && screen != Screen::Language) {
                    escapeStart = 0;
                    settings.wiiGuitar = false;
                    audio.stop();
                    audio.playSfx(Sfx::Back);
                    remapping = -1;
                    message = goodNews = tr("Controller mode reset to press-to-hit");
                    screen = Screen::Library;
                }
            } else
                escapeStart = 0;
            // While calibration is taking taps the guitar is an instrument, not a menu.
            bool guitarMenu = settings.wiiGuitar && screen != Screen::Playing &&
                              !(screen == Screen::Calibrate && !calibration.done());
            // The guitar's menu shortcuts follow its fret layout, so a guitar
            // whose buttons arrive elsewhere still gets green confirm, red back.
            const Controls &ctl = settings.controls();
            const int greenFret = settings.guitar.frets[0], redFret = settings.guitar.frets[1],
                      yellowFret = settings.guitar.frets[2], blueFret = settings.guitar.frets[3];
            accept = accept || (guitarMenu && press(greenFret));
            back = back || (guitarMenu && press(redFret));
            // B backs out of menus, as everywhere else on the Switch (button 0 is
            // the B position on both backends). Not where B is a fret: during
            // play and the resume count-in, while calibration takes taps, while
            // rebinding a fret (B may be the button being bound), in the
            // controller test (B is pressed to test it), or in Wii guitar mode,
            // where it is the orange fret. Minus still works everywhere.
            const bool bBacks = !settings.wiiGuitar && screen != Screen::Playing && screen != Screen::Countdown &&
                                !(screen == Screen::Calibrate && !calibration.done()) && remapping < 0 && !diagnostics;
            back = back || (bBacks && press(0));
            bool secondary = press(2) || (guitarMenu && press(yellowFret));
            uint8_t frets = fretsHeld(buttons, ctl.frets);
            SDL_Scancode fretKeys[] = {SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_F,
                                       SDL_SCANCODE_G};
            for (int i = 0; i < 5; ++i)
                if (keys[fretKeys[i]])
                    frets |= uint8_t(1 << i);
            auto openDownloads = [&]() {
                audio.playSfx(Sfx::Select, .7f);
                downloadNote.clear();
                try {
                    if (!downloader) {
                        downloader = std::make_unique<Downloader>(root);
                        downloader->search(""); // newest charts until the player searches
                    }
                    downloadsSeen = downloader->view().downloads;
                    downloadReturn = screen;
                    message.clear();
                    screen = Screen::Download;
                } catch (const std::exception &e) {
                    message = e.what();
                }
            };
            // Opens the career in save slot `slot` (Career and Band Career have
            // three each): a blank tape starts the guitarist creator.
            // The furthest venue open on the current tape.
            auto furthestTier = [&]() {
                int f = -1;
                for (size_t t = 0; t < career.tiers.size(); ++t)
                    if (career.tierOpen(scores, t))
                        f = int(t);
                return f;
            };
            auto storyPending = [&]() {
                return career.active && careerSetup < 0 && !pickSlot && furthestTier() > career.storySeen;
            };
            // Awards earned since last time: paid out and announced on the career screen.
            auto checkAwards = [&]() {
                if (!career.active || careerSetup >= 0)
                    return;
                int fives = 0;
                bool encore = false, stadium = false, legend = !career.tiers.empty();
                for (size_t t = 0; t < career.tiers.size(); ++t) {
                    const auto &tier = career.tiers[t];
                    for (size_t i = 0; i < tier.songs.size(); ++i) {
                        const int st = career.stars(scores, tier.songs[i]);
                        fives += st >= 5;
                        encore = encore || (st > 0 && i + 1 == tier.songs.size() && tier.songs.size() > 1);
                        stadium = stadium || (st > 0 && tier.venue == 7);
                    }
                    if (!tier.songs.empty() && !career.cleared(scores, tier.songs.back()))
                        legend = false;
                }
                const int f = furthestTier(), beaten = int(career.beaten.size());
                auto earned = [&](const std::string &id) {
                    if (id == "first-gig") return career.totalStars(scores) > 0;
                    if (id == "streak-100") return career.bestStreak >= 100;
                    if (id == "streak-300") return career.bestStreak >= 300;
                    if (id == "full-combo") return career.fullCombos > 0;
                    if (id == "five-stars") return fives > 0;
                    if (id == "encore") return encore;
                    if (id == "rival") return beaten >= 1;
                    if (id == "three-rivals") return beaten >= 3;
                    if (id == "half-way") return f >= 4;
                    if (id == "stars-100") return career.totalStars(scores) >= 100;
                    if (id == "stadium") return stadium;
                    if (id == "legend") return legend;
                    return false;
                };
                std::string got;
                int cash = 0;
                for (const auto &a : career::achievementList())
                    if (!career.achievements.count(a.id) && earned(a.id)) {
                        career.achievements.insert(a.id);
                        cash += a.cash;
                        got += (got.empty() ? "" : ", ") + std::string(tr(a.name));
                    }
                if (got.empty())
                    return;
                career.cash += cash;
                careerNews = tr("AWARD: {}", got);
                careerCash = tr("+${} cash", grouped(cash));
                careerNewsAt = now();
                audio.playSfx(Sfx::Win, .5f);
                saveCareer();
            };
            auto enterCareer = [&](int slot) {
                saveSlot = slot;
                useCareer(bandCareer);
                pickSlot = false;
                        if (!career.active) {
                            careerSetup = 1, careerBand = career::bandName(careerSeed);
                            charSetup = true, charRow = 0, charStarter = 0, charDraft = avatar::Avatar{};
                        } else {
                            careerSetup = -1;
                            if (career.stale) {
                                // Setlists from before they were weighed by their charts: deal them
                                // again as a ladder, keeping the band, cash, shop and beaten rivals.
                                auto tiers = buildTiers(career.difficulty);
                                if (!tiers.empty()) {
                                    career.tiers = std::move(tiers);
                                    career.stale = false;
                                    saveCareer();
                                    careerNews = career.staleFrom == 2
                                                     ? tr("New venues and bosses for your difficulty: the road goes on past the stadium")
                                                     : tr("Setlists rebuilt: easiest charts first, harder every venue");
                                    career.staleFrom = 0;
                                    careerCash.clear(), careerNewsAt = now();
                                }
                            }
                            // Open on the furthest venue reached.
                            careerTier = 0;
                            for (size_t t = 0; t < career.tiers.size(); ++t)
                                if (career.tierOpen(scores, t))
                                    careerTier = t;
                            careerSong = 0;
                        }
                screen = Screen::Career;
            };
            auto openOptions = [&]() {
                audio.playSfx(Sfx::Select, .7f);
                optionsReturn = screen;
                optionsPage = -1, confirmReset = false;
                message.clear();
                screen = Screen::Settings;
            };
            if (screen == Screen::Language) {
                // Moving the cursor switches the language at once, so each
                // choice previews itself. There is nothing to back out to.
                if (up || down) {
                    languageRow = (languageRow + lang::Count + (down ? 1 : -1)) % lang::Count;
                    lang::set(lang::Language(languageRow));
                    audio.playSfx(Sfx::Move);
                }
                if (accept) {
                    settings.language = languageRow;
                    try {
                        settings.save(config);
                    } catch (const std::exception &e) {
                        SDL_Log("Switch Hero: %s", e.what());
                    }
                    audio.playSfx(Sfx::Select, .7f);
                    screen = settings.welcomed ? Screen::Main : Screen::Welcome;
                }
            } else if (screen == Screen::Welcome) {
                // Three steps: get songs, calibrate, play. Any of them can be skipped.
                if (left || right || up || down) {
                    welcomeRow = (welcomeRow + 3 + (right || down ? 1 : -1)) % 3;
                    audio.playSfx(Sfx::Move);
                }
                auto seen = [&]() {
                    settings.welcomed = true;
                    try {
                        settings.save(config);
                    } catch (const std::exception &e) {
                        SDL_Log("Switch Hero: %s", e.what());
                    }
                };
                if (back || press(6) || key(SDL_SCANCODE_SPACE)) {
                    seen();
                    audio.playSfx(Sfx::Back);
                    message.clear();
                    screen = Screen::Main;
                } else if (accept) {
                    seen();
                    if (welcomeRow == 0) {
                        openDownloads();
                    } else if (welcomeRow == 1) {
                        // Straight to the sync page; backing out comes back here.
                        openOptions();
                        optionsTop = optionsPage = 2, settingRow = 0;
                    } else {
                        audio.playSfx(Sfx::Select, .7f);
                        message.clear();
                        screen = Screen::Main, playMenu = true, playRow = 2;
                    }
                }
            } else if (screen == Screen::Main && multiMenu) {
                if (up || down) {
                    multiRow = (multiRow + 3 + (down ? 1 : -1)) % 3;
                    audio.playSfx(Sfx::Move);
                }
                if (back) {
                    multiMenu = false;
                    audio.playSfx(Sfx::Back);
                    message.clear();
                } else if (accept) {
                    if (!platform::docked()) {
                        audio.playSfx(Sfx::Back);
                        message = tr("Multiplayer needs the console in its dock");
                    } else {
                        audio.playSfx(Sfx::Select, .7f);
                        message.clear();
                        careerRun = false, duelRun = false, battleRun = false, practiceMode = false;
                        versusKO = multiRow == 1, duelPvp = multiRow == 2;
                        multiMode = duelPvp ? MultiMode::Battle : MultiMode::Versus;
                        multiplayer = true;
                        // Players first, the song after.
                        lobbyFirst = true;
                        openLobby();
                    }
                }
            } else if (screen == Screen::Main) {
                // Two levels: the main menu (play, practice, download, options, quit)
                // and its Play page (career, band career, quickplay, multiplayer,
                // battle). Both pick one of the original actions, numbered as before
                // (0 career ... 8 quit), so everything below stays as it was.
                constexpr int quitRow = 8;
                static constexpr int topActions[5] = {-1, 3, 6, 7, quitRow};
                static constexpr int playActions[5] = {0, 1, 2, 4, 5};
                bool fire = false;
                if (up || down) {
                    int &row = playMenu ? playRow : topRow;
                    row = (row + 5 + (down ? 1 : -1)) % 5;
                    audio.playSfx(Sfx::Move);
                }
                mainRow = playMenu ? playActions[playRow] : topRow == 0 ? 2 : topActions[topRow];
                if (playMenu) {
                    if (back) {
                        playMenu = false, topRow = 0;
                        audio.playSfx(Sfx::Back);
                        message.clear();
                    } else if (accept)
                        fire = true;
                } else if (back && topRow != 4) {
                    // Back walks to Quit rather than quitting, so mashing back never exits.
                    topRow = 4;
                    audio.playSfx(Sfx::Move);
                } else if (accept || (back && topRow == 4)) {
                    if (topRow == 0) {
                        playMenu = true, playRow = 0;
                        audio.playSfx(Sfx::Select, .7f);
                        message.clear();
                    } else
                        fire = true;
                }
                if (fire) {
                    careerRun = false, duelRun = false, battleRun = false, multiMode = MultiMode::Versus;
                    lobbyFirst = false, versusKO = false, duelPvp = false;
                    const int playable = int(std::count_if(entries.begin(), entries.end(),
                                                           [](const auto &e) { return e.error.empty(); }));
                    if (mainRow <= 1 && playable < career::minimumSongs) {
                        // Not enough songs for the eight venues: say how many are
                        // missing and go straight to the downloads.
                        openDownloads();
                        if (screen == Screen::Download)
                            downloadNote = tr("Career needs {} songs: you have {}. Grab {} more here.", career::minimumSongs,
                                              playable, career::minimumSongs - playable);
                    } else if (mainRow <= 1) {
                        audio.playSfx(Sfx::Select, .7f);
                        message.clear();
                        practiceMode = false, multiplayer = false;
                        bandCareer = mainRow == 1;
                        loadSlots();
                        pickSlot = true, eraseArmed = false;
                        slotRow = std::clamp(saveSlot, 0, 2);
                        screen = Screen::Career;
                    } else if (mainRow <= 3) {
                        // Practice picks a song the same way, then its sections.
                        practiceMode = mainRow == 3;
                        multiplayer = false;
                        audio.playSfx(Sfx::Select, .7f);
                        message.clear();
                        screen = Screen::Library;
                    } else if (mainRow == 4) {
                        // Multiplayer is docked-only: four boards on the handheld
                        // screen are unreadable, and players two to four have no
                        // way to hold a Joy-Con that is attached to the console.
                        if (!platform::docked()) {
                            audio.playSfx(Sfx::Back);
                            message = tr("Multiplayer needs the console in its dock");
                        } else {
                            // Versus, knockout or duel, on a page of their own.
                            audio.playSfx(Sfx::Select, .7f);
                            message.clear();
                            multiMenu = true, multiRow = 0;
                        }
                    } else if (mainRow == 5) {
                        audio.playSfx(Sfx::Select, .7f);
                        message.clear();
                        practiceMode = false, multiplayer = false;
                        openBattle();
                    } else if (mainRow == 6)
                        openDownloads();
                    else if (mainRow == 7)
                        openOptions();
                    else
                        running = false;
                }
            } else if (screen == Screen::Career && pickSlot) {
                // The three tapes: pick one to play, a blank one to start, X twice to erase.
                if (up || down) {
                    slotRow = (slotRow + 3 + (down ? 1 : -1)) % 3, eraseArmed = false;
                    audio.playSfx(Sfx::Move);
                }
                if (press(3) || key(SDL_SCANCODE_X)) {
                    if (slots[size_t(slotRow)].active) {
                        if (eraseArmed) {
                            std::error_code ec;
                            fs::remove(slotFile(bandCareer, slotRow), ec);
                            loadSlots();
                            eraseArmed = false;
                            audio.playSfx(Sfx::Back);
                        } else {
                            eraseArmed = true;
                            audio.playSfx(Sfx::Toggle);
                        }
                    }
                } else if (back) {
                    audio.playSfx(Sfx::Back);
                    pickSlot = false, eraseArmed = false;
                    screen = Screen::Main;
                } else if (accept) {
                    eraseArmed = false;
                    audio.playSfx(Sfx::Select, .7f);
                    message.clear();
                    enterCareer(slotRow);
                }
            } else if (screen == Screen::Career && careerSetup >= 0 && charSetup) {
                // Step one of a new career: the guitarist.
                constexpr int rows = 6;
                if (up || down) {
                    charRow = (charRow + rows + (down ? 1 : -1)) % rows;
                    audio.playSfx(Sfx::Move);
                }
                if (left || right) {
                    const int d = right ? 1 : -1;
                    auto wrapTo = [](int v, int n) { return (v % n + n) % n; };
                    switch (charRow) {
                    case 0: charDraft.body = wrapTo(charDraft.body + d, 2); break;
                    case 1: charDraft.skin = wrapTo(charDraft.skin + d, avatar::Skins); break;
                    case 2: charDraft.hair = avatar::hairStyles[wrapTo(avatar::hairChoice(charDraft.hair) + d, avatar::HairChoices)]; break;
                    case 3: charDraft.hairColor = wrapTo(charDraft.hairColor + d, avatar::HairColors); break;
                    case 4: charStarter = wrapTo(charStarter + d, 3); break;
                    default: break;
                    }
                    if (charRow < 5)
                        audio.playSfx(Sfx::Toggle);
                }
                if (back) {
                    audio.playSfx(Sfx::Back);
                    charSetup = false, careerSetup = -1;
                    screen = career.active ? Screen::Career : Screen::Main;
                } else if (accept) {
                    if (charRow < 5)
                        charRow = 5, audio.playSfx(Sfx::Move);
                    else
                        charSetup = false, audio.playSfx(Sfx::Select, .7f);
                }
            } else if (screen == Screen::Career && careerSetup >= 0) {
                // A new career: name the band, pick the difficulty, build the setlists.
                if (up || down) {
                    careerSetup = std::clamp(careerSetup + (down ? 1 : -1), 0, 3);
                    audio.playSfx(Sfx::Move);
                }
                if (secondary) {
                    careerBand = career::bandName(++careerSeed);
                    audio.playSfx(Sfx::Toggle);
                }
#ifdef __SWITCH__
                if (press(3)) {
                    std::string typed = careerBand;
                    if (askText(tr("Band name"), typed) && !typed.empty())
                        careerBand = typed.substr(0, 40);
                }
#endif
                if (back) {
                    // Back to the guitarist, step one.
                    audio.playSfx(Sfx::Back);
                    charSetup = true;
                } else if (accept) {
                    auto tiers = buildTiers(careerSetup);
                    static const char *const diffWords[4] = {"Easy", "Medium", "Hard", "Expert"};
                    if (!tiers.empty() && chartedSongs < size_t(career::minimumSongs)) {
                        // The career plays every song at its own difficulty: count only those.
                        audio.playSfx(Sfx::Back);
                        message = tr("Only {} songs have {} charts. Career needs {}: try an easier difficulty or download more.",
                                     int(chartedSongs), tr(diffWords[careerSetup]), career::minimumSongs);
                    } else if (tiers.empty()) {
                        audio.playSfx(Sfx::Back);
                        message = tr("Add some songs first: the career builds its setlists from your library");
                    } else {
                        const auto keep = career; // a restart keeps cash and the shop
                        career = career::Career{};
                        career.active = true, career.band = careerBand, career.difficulty = careerSetup;
                        career.bandMode = bandCareer;
                        career.ownRecord = true;
                        career.tiers = std::move(tiers);
                        if (keep.active)
                            career.cash = keep.cash, career.owned = keep.owned, career.guitar = keep.guitar,
                            career.jacket = keep.jacket, career.pyro = keep.pyro;
                        // The guitarist from step one, with the first guitar picked there.
                        career.avatar = charDraft;
                        career.avatar.shape = avatar::starters[charStarter].shape;
                        career.guitar = avatar::starters[charStarter].item;
                        career.owned.insert(career.guitar);
                        saveCareer();
                        careerSetup = -1, careerTier = 0, careerSong = 0;
                        careerNews = tr("{} is born. First stop: {}", career.band,
                                        tr(career::venues()[size_t(career.tiers[0].venue)].name));
                        careerCash.clear(), careerNewsAt = now();
                        audio.playSfx(Sfx::Win, .6f);
                    }
                }
            } else if (screen == Screen::Career && bookOpen) {
                if (back || accept || press(6) || key(SDL_SCANCODE_TAB)) {
                    bookOpen = false;
                    audio.playSfx(Sfx::Back);
                }
            } else if (screen == Screen::Career && storyPending()) {
                // A note from the promoter of the newest venue: read it, then play.
                if (accept || back) {
                    career.storySeen = furthestTier();
                    saveCareer();
                    audio.playSfx(Sfx::Select, .7f);
                }
            } else if (screen == Screen::Career) {
                checkAwards();
                if (press(6) || key(SDL_SCANCODE_TAB)) {
                    bookOpen = true;
                    audio.playSfx(Sfx::Select, .7f);
                }
                const size_t tiers = career.tiers.size();
                careerTier = std::min(careerTier, tiers ? tiers - 1 : 0);
                const size_t songsHere =
                    tiers ? career.tiers[careerTier].songs.size() + (career.tiers[careerTier].rival >= 0 ? 1 : 0) : 0;
                if ((left || right) && tiers) {
                    const size_t next = left ? (careerTier ? careerTier - 1 : 0) : std::min(tiers - 1, careerTier + 1);
                    if (next != careerTier) {
                        careerTier = next, careerSong = 0;
                        audio.playSfx(Sfx::Move);
                    }
                }
                if ((up || down) && songsHere) {
                    careerSong = (careerSong + songsHere + (down ? 1 : size_t(-1))) % songsHere;
                    audio.playSfx(Sfx::Move);
                }
                if (secondary) {
                    audio.playSfx(Sfx::Select, .7f);
                    shopRow = 0, shopSection = 0, shopCat = 0;
                    screen = Screen::Shop;
                } else if (press(3) || key(SDL_SCANCODE_R)) {
                    // A new career: same cash and shop, new band and setlists.
                    audio.playSfx(Sfx::Select, .7f);
                    careerSetup = career.difficulty, careerBand = career.band;
                    charSetup = true, charRow = 0, charDraft = career.avatar;
                    charStarter = 0;
                } else if (back) {
                    audio.playSfx(Sfx::Back);
                    screen = Screen::Main;
                } else if (accept && songsHere) {
                    const auto &tier = career.tiers[careerTier];
                    const bool isDuel = tier.rival >= 0 && careerSong == tier.songs.size();
                    const bool encore = !isDuel && careerSong + 1 == tier.songs.size() && tier.songs.size() > 1;
                    if (bandCareer && !platform::docked()) {
                        audio.playSfx(Sfx::Back);
                        message = tr("Multiplayer needs the console in its dock");
                    } else if (isDuel && !career.duelOpen(scores, careerTier)) {
                        audio.playSfx(Sfx::Back);
                        message = tr("{} is waiting: play the encore first", duel::rivals()[size_t(tier.rival)].name);
                    } else if (!career.tierOpen(scores, careerTier)) {
                        audio.playSfx(Sfx::Back);
                        message = tr("Locked: play the encore of the venue before this one");
                    } else if (encore && !career.encoreOpen(scores, careerTier)) {
                        audio.playSfx(Sfx::Back);
                        message = tr("The crowd wants more first: clear three songs to unlock the encore");
                    } else {
                        const auto &gig = isDuel ? tier.duel : tier.songs[careerSong];
                        try {
                            auto loaded = std::make_unique<Song>(loadSong(root / gig.folder));
                            const int d = nearestDifficulty(*loaded, "Guitar", career.difficulty);
                            const int t = findTrack(*loaded, "Guitar", d);
                            if (t < 0)
                                throw std::runtime_error(tr("This song has no guitar part"));
                            song = std::move(loaded);
                            trackIndex = size_t(t);
                            longestSustain = 0;
                            for (const auto &track : song->tracks)
                                for (const auto &note : track.notes)
                                    for (double end : note.end)
                                        longestSustain = std::max(longestSustain, end - note.time);
                            careerHadEncore = career.encoreOpen(scores, careerTier);
                            careerHadNext = career.tierOpen(scores, careerTier + 1);
                            practiceMode = false, multiplayer = false, careerRun = true;
                            duelRun = isDuel, duelRival = isDuel ? tier.rival : -1;
                            message.clear();
                            audio.playSfx(Sfx::Select);
                            if (bandCareer) {
                                // The band picks its parts in the lobby, then plays together.
                                duelRun = false, multiplayer = true, lobbyFirst = false, versusKO = false, duelPvp = false;
                                multiMode = isDuel ? MultiMode::BandDuel : MultiMode::Band;
                                openLobby();
                            } else
                                start();
                        } catch (const std::exception &e) {
                            audio.playSfx(Sfx::Back);
                            message = e.what();
                        }
                    }
                }
            } else if (screen == Screen::Battle) {
                // The rivals a career has reached, alone or as a band, and player against player.
                const size_t rows = duel::rivals().size() + 1;
                if (up || down) {
                    battleRow = (battleRow + rows + (down ? 1 : size_t(-1))) % rows;
                    audio.playSfx(Sfx::Move);
                }
                if ((left || right) && battleRow < duel::rivals().size() && !duel::rivals()[size_t(battleRival(battleRow))].bandOnly) {
                    battleBand = 1 - battleBand;
                    audio.playSfx(Sfx::Toggle);
                }
                if (back) {
                    audio.playSfx(Sfx::Back);
                    message.clear();
                    screen = Screen::Main;
                } else if (accept) {
                    const bool pvp = battleRow == duel::rivals().size();
                    const int r = pvp ? -1 : battleRival(battleRow);
                    const bool together = pvp || battleBand == 1 || duel::rivals()[size_t(r)].bandOnly;
                    careerRun = false, practiceMode = false;
                    if (together && !platform::docked()) {
                        audio.playSfx(Sfx::Back);
                        message = tr("Multiplayer needs the console in its dock");
                    } else if (pvp) {
                        audio.playSfx(Sfx::Select, .7f);
                        message.clear();
                        multiplayer = true, multiMode = MultiMode::Battle, battleRun = true, duelRun = false;
                        lobbyFirst = true, versusKO = false, duelPvp = false;
                        openLobby();
                    } else if (!battleOpen(r)) {
                        audio.playSfx(Sfx::Back);
                        message = tr(duel::rivals()[size_t(r)].bandOnly ? "Reach the Inferno in the band career first"
                                                                         : "Reach this rival in a career first");
                    } else {
                        career::Gig gig = rivalSong(rivalReached(bandSave, r) ? bandSave : soloSave, r);
                        if (gig.folder.empty())
                            gig = rivalSong(bandSave, r).folder.empty() ? rivalSong(soloSave, r) : rivalSong(bandSave, r);
                        try {
                            auto loaded = std::make_unique<Song>(loadSong(root / gig.folder));
                            const int t = findTrack(*loaded, "Guitar", nearestDifficulty(*loaded, "Guitar", settings.difficulty));
                            if (t < 0)
                                throw std::runtime_error(tr("This song has no guitar part"));
                            song = std::move(loaded);
                            trackIndex = size_t(t);
                            longestSustain = 0;
                            for (const auto &track : song->tracks)
                                for (const auto &note : track.notes)
                                    for (double end : note.end)
                                        longestSustain = std::max(longestSustain, end - note.time);
                            duelRival = r, battleRun = true;
                            message.clear();
                            audio.playSfx(Sfx::Select);
                            if (together) {
                                multiplayer = true, duelRun = false, multiMode = MultiMode::BandDuel, lobbyFirst = false, versusKO = false, duelPvp = false;
                                openLobby();
                            } else {
                                multiplayer = false, duelRun = true, multiMode = MultiMode::Versus;
                                start();
                            }
                        } catch (const std::exception &e) {
                            audio.playSfx(Sfx::Back);
                            message = e.what();
                        }
                    }
                }
            } else if (screen == Screen::Shop) {
                // Sections with L and R, categories with left and right, items up and down.
                const auto &sections = career::shopSections();
                const bool prevSection = press(9) || key(SDL_SCANCODE_Q), nextSection = press(10) || key(SDL_SCANCODE_E);
                if (prevSection || nextSection) {
                    shopSection = (shopSection + int(sections.size()) + (nextSection ? 1 : -1)) % int(sections.size());
                    shopCat = 0, shopRow = 0;
                    audio.playSfx(Sfx::Move);
                }
                const int cats = int(sections[size_t(shopSection)].categories.size());
                if ((left || right) && cats > 1) {
                    shopCat = (shopCat + cats + (right ? 1 : -1)) % cats, shopRow = 0;
                    audio.playSfx(Sfx::Move);
                }
                const auto list = shopList();
                if ((up || down) && !list.empty()) {
                    shopRow = (shopRow + list.size() + (down ? 1 : size_t(-1))) % list.size();
                    audio.playSfx(Sfx::Move);
                }
                if (back) {
                    audio.playSfx(Sfx::Back);
                    message.clear();
                    screen = Screen::Career;
                } else if (accept && !list.empty()) {
                    const auto &item = *list[std::min(shopRow, list.size() - 1)];
                    message.clear();
                    if (!career.owns(item.id) && !career.unlocked(scores, item)) {
                        audio.playSfx(Sfx::Back);
                        message = item.rival >= 0 ? tr("Beat {} in a duel to win this", duel::rivals()[size_t(item.rival)].name)
                                                  : tr("Needs {} career stars", item.stars);
                    } else if (!career.owns(item.id)) {
                        if (career.cash >= item.price) {
                            career.cash -= item.price;
                            career.owned.insert(item.id);
                            audio.playSfx(Sfx::Win, .5f);
                        } else {
                            audio.playSfx(Sfx::Back);
                            message = tr("Not enough cash yet: play more gigs");
                        }
                    }
                    if (career.owns(item.id) && (item.kind == career::Item::Stage || !shopWorn(item))) {
                        if (item.kind == career::Item::Board || item.kind == career::Item::Notes) {
                            (item.kind == career::Item::Board ? settings.highway : settings.palette) = item.value;
                            if (item.kind == career::Item::Notes)
                                look::setPalette(size_t(item.value));
                            try {
                                settings.save(config);
                            } catch (const std::exception &e) {
                                SDL_Log("Switch Hero: %s", e.what());
                            }
                        } else
                            career::wear(career, career.avatar, item);
                        audio.playSfx(Sfx::Toggle);
                    }
                    saveCareer();
                    refreshUnlocks();
                }
            } else if (screen == Screen::Sections) {
                // Choose where the loop starts, then where it ends.
                const size_t n = practiceList.size();
                const size_t lowest = practiceStep == 1 ? practiceFirst : 0;
                if (n && up && sectionRow > lowest) {
                    --sectionRow;
                    audio.playSfx(Sfx::Move);
                }
                if (n && down && sectionRow + 1 < n) {
                    ++sectionRow;
                    audio.playSfx(Sfx::Move);
                }
                if (accept && n) {
                    if (practiceStep == 0) {
                        practiceFirst = practiceLast = sectionRow;
                        practiceStep = 1;
                        audio.playSfx(Sfx::Select, .7f);
                    } else {
                        practiceLast = sectionRow;
                        practiceMemory[song->folder.string()] = {practiceFirst, practiceLast};
                        practiceFrom = practiceList[practiceFirst].time;
                        practiceTo = practiceLast + 1 < n ? practiceList[practiceLast + 1].time : song->duration;
                        audio.playSfx(Sfx::Select);
                        start();
                    }
                } else if (back) {
                    audio.playSfx(Sfx::Back);
                    if (practiceStep == 1)
                        practiceStep = 0, sectionRow = practiceFirst;
                    else
                        screen = Screen::Select, selectStep = 1;
                }
            } else if (screen == Screen::Lobby) {
                // Done in the lobby: the song now, or the song list when it is still to be picked.
                auto lobbyGo = [&]() {
                    size_t ready = 0;
                    for (const auto &s : seats)
                        ready += s.joined;
                    if (!lobbyFirst) {
                        startMulti();
                    } else if (ready < 2) {
                        message = tr("Multiplayer needs at least two players");
                        audio.playSfx(Sfx::Back);
                    } else {
                        seatsReady = true;
                        message.clear();
                        audio.playSfx(Sfx::Select);
                        screen = Screen::Library;
                    }
                };
                // Every seat is driven by its own pad, so four people configure
                // themselves at once instead of passing one controller around.
                for (size_t p = 0; p < seats.size(); ++p) {
                    double ignoredStamp = -1;
                    const uint64_t held = controller.read(settings.wiiGuitar, false, &ignoredStamp, p);
                    const uint64_t hit = lobbySettle ? 0 : held & ~previousSeatButtons[p];
                    previousSeatButtons[p] = held;
                    auto seatPress = [&](int b) { return bool(hit & bit(b)); };
                    // Player one also answers to the keyboard, for desktop work.
                    const bool pUp = seatPress(11) || (p == 0 && key(SDL_SCANCODE_UP)),
                               pDown = seatPress(12) || (p == 0 && key(SDL_SCANCODE_DOWN)),
                               pLeft = seatPress(13) || (p == 0 && key(SDL_SCANCODE_LEFT)),
                               pRight = seatPress(14) || (p == 0 && key(SDL_SCANCODE_RIGHT)),
                               pAccept = seatAccept(settings.wiiGuitar, hit, greenFret) ||
                                         (p == 0 && key(SDL_SCANCODE_RETURN)),
                               pBack = seatBack(settings.wiiGuitar, hit, redFret) || (p == 0 && key(SDL_SCANCODE_ESCAPE));
                    auto &seat = seats[p];
                    if (duelPvp && p >= 2)
                        continue; // a duel is one on one
                    if (!seat.joined) {
                        // Player one cannot leave: backing out of the lobby is
                        // theirs, and an empty lobby has nothing to go back to.
                        if (pAccept && controller.connected(p)) {
                            seat.joined = true;
                            audio.playSfx(Sfx::Select, .7f);
                        }
                        continue;
                    }
                    // Up/down (or the strum bar) picks a row, left/right changes it.
                    if (pUp || pDown) {
                        seat.field = (seat.field + seatFields + (pDown ? 1 : -1)) % seatFields;
                        audio.playSfx(Sfx::Move);
                    }
                    if (pLeft || pRight) {
                        const int d = pRight ? 1 : -1;
                        const bool fixedSong = song && !lobbyFirst;
                        // Highways and colours step through the ones the careers have unlocked.
                        auto stepOpen = [&](int value, int n, const std::set<int> &open) {
                            for (int k = 1; k <= n; ++k) {
                                const int v = (value + n + d * k) % n;
                                if (open.empty() || open.count(v))
                                    return v;
                            }
                            return value;
                        };
                        if (seat.field == 0 && !lobbyParts.empty()) {
                            const int n = int(lobbyParts.size());
                            seat.partRow = (seat.partRow + n + d) % n;
                            seat.wantPart = lobbyParts[size_t(seat.partRow)];
                            if (fixedSong)
                                seat.diffRow = nearestDifficulty(*song, lobbyParts[size_t(seat.partRow)], seat.wantDiff);
                        } else if (seat.field == 1) {
                            const std::string part = lobbyParts.empty() ? std::string() : lobbyParts[size_t(seat.partRow)];
                            // Step to the next difficulty that this song actually
                            // charts, so a seat can never sit on an empty one.
                            for (int step = 1; step <= 4; ++step) {
                                const int want = (seat.diffRow + 4 + d * step) % 4;
                                if (!fixedSong || findTrack(*song, part, want) >= 0) {
                                    seat.diffRow = want;
                                    break;
                                }
                            }
                            seat.wantDiff = seat.diffRow;
                        } else if (seat.field == 2) {
                            seat.highway = stepOpen(seat.highway, int(highwayThemes.size()), openBoards);
                        } else if (seat.field == 4) {
                            seat.lefty = seat.lefty ? 0 : 1;
                        } else {
                            seat.palette = stepOpen(seat.palette, int(look::palettes().size()), openNotes);
                        }
                        audio.playSfx(Sfx::Move);
                    }
                    if (pBack) {
                        if (p == 0) {
                            audio.playSfx(Sfx::Back);
                            multi.reset();
                            if (lobbyFirst) {
                                multiplayer = false;
                                multiMenu = !battleRun;
                                screen = battleRun ? Screen::Battle : Screen::Main;
                            } else
                                screen = careerRun || battleRun ? multiHome() : Screen::Library;
                        } else {
                            seat.joined = false;
                            audio.playSfx(Sfx::Back);
                        }
                    }
                    // Plus, from any joined seat, starts the song.
                    if (seatPress(6))
                        lobbyGo();
                    if (screen != Screen::Lobby)
                        break;
                }
                if (screen == Screen::Lobby && !lobbySettle && (pause || key(SDL_SCANCODE_SPACE)))
                    lobbyGo();
                lobbySettle = false;
            } else if (screen == Screen::Library && confirmDelete) {
                if (up || down || left || right) {
                    deleteRow = 1 - deleteRow;
                    audio.playSfx(Sfx::Move);
                }
                if (back || (accept && deleteRow == 0)) {
                    confirmDelete = false;
                    audio.playSfx(Sfx::Back);
                } else if (accept && selected < entries.size()) {
                    confirmDelete = false;
                    const auto doomed = entries[selected];
                    // Close everything reading from the folder before removing it:
                    // the Switch will not delete files that are still open.
                    audio.stop();
                    previewActive = false, previewFolder.clear();
                    song.reset();
                    // Background loads may still have the folder's files open.
                    if (loading.valid())
                        loading.wait();
                    if (previewLoading.valid())
                        previewLoading.wait();
                    for (auto &f : staleLoads)
                        f.wait();
                    for (auto &f : stalePreviews)
                        f.wait();
                    loading = {}, previewLoading = {};
                    staleLoads.clear(), stalePreviews.clear();
                    loadPending = false;
                    try {
                        deleteSong(root, doomed.folder);
                        const std::string name = doomed.folder.filename().string();
                        scores.forget(name);
                        try {
                            scores.save(scoresPath);
                        } catch (const std::exception &) {
                        }
                        if (settings.lastSong == name)
                            settings.lastSong.clear();
                        entries.erase(entries.begin() + std::ptrdiff_t(selected));
                        ++libraryVersion;
                        saveLibrary();
                        selected = entries.empty() ? 0 : std::min(selected, entries.size() - 1);
                        ownedAt = -1; // the download list rechecks what is in the library
                        loadSelected();
                        message = goodNews = tr("Deleted {}", plainTitle(doomed.name));
                        audio.playSfx(Sfx::Select, .7f);
                    } catch (const std::exception &e) {
                        loadSelected();
                        message = e.what();
                        audio.playSfx(Sfx::Back);
                    }
                }
            } else if (screen == Screen::Library) {
                // In Wii guitar mode X is the guitar's Minus (the patch maps it
                // there for star power), so only the blue fret deletes.
                if (!entries.empty() && ((!settings.wiiGuitar && press(3)) || (guitarMenu && press(blueFret)) ||
                                         key(SDL_SCANCODE_DELETE) ||
                                         key(SDL_SCANCODE_X))) {
                    confirmDelete = true, deleteRow = 0;
                    audio.playSfx(Sfx::Toggle);
                } else if (back) {
                    audio.playSfx(Sfx::Back);
                    message.clear();
                    multi.reset();
                    if (multiplayer && lobbyFirst) {
                        // Back to the players, who keep their seats and choices.
                        seatParts();
                        lobbySettle = true;
                        screen = Screen::Lobby;
                    } else {
                        // Leaving the list drops out of multiplayer too, so coming
                        // back in through Quickplay is single player again.
                        multiplayer = false;
                        screen = Screen::Main;
                    }
                } else if (!entries.empty()) {
                    if (up || down) {
                        const size_t n = entries.size();
                        selected = (selected + n + (down ? 1 : n - 1)) % n;
                        selectEntry();
                        audio.playSfx(Sfx::Move);
                    }
                    // Left/right jump between letter groups (or star groups): right
                    // to the start of the next one, left back to the start of this
                    // one, or of the previous one when already there.
                    if (left || right) {
                        const size_t n = entries.size();
                        auto startOf = [&](size_t i) {
                            const std::string g = groupOf(entries[i]);
                            while (i > 0 && groupOf(entries[i - 1]) == g)
                                --i;
                            return i;
                        };
                        size_t target = selected;
                        if (right) {
                            const std::string g = groupOf(entries[selected]);
                            target = selected;
                            while (target < n && groupOf(entries[target]) == g)
                                ++target;
                            if (target == n)
                                target = 0;
                        } else {
                            target = startOf(selected);
                            if (target == selected)
                                target = startOf(selected == 0 ? n - 1 : selected - 1);
                        }
                        if (target != selected) {
                            selected = target;
                            selectEntry();
                        }
                        jumpLabel = tr(groupOf(entries[selected])), jumpShownAt = now();
                        audio.playSfx(Sfx::Move);
                    }
                    if ((!settings.wiiGuitar && (press(9) || press(32))) || key(SDL_SCANCODE_R)) {
                        // Can't decide? A random track off the mixtape.
                        const size_t n = entries.size();
                        if (n > 1) {
                            size_t pick = selected;
                            while (pick == selected)
                                pick = size_t(std::rand()) % n;
                            selected = pick;
                            selectEntry();
                        }
                        jumpLabel = tr("random pick!"), jumpShownAt = now();
                        audio.playSfx(Sfx::Toggle);
                    }
                    if (press(settings.wiiGuitar ? settings.guitar.frets[4] : 33) || key(SDL_SCANCODE_Z)) {
                        settings.sortMode = (settings.sortMode + 1) % 3;
                        sortEntries(); // the same song stays selected
                        jumpLabel = tr(sortNames[settings.sortMode]), jumpShownAt = now();
                        audio.playSfx(Sfx::Toggle);
                    }
                    if (accept) {
                        finishLoad(); // pressing A never waits on the rest delay
                        if (song) {
                            audio.playSfx(Sfx::Select);
                            if (multiplayer && lobbyFirst && seatsReady) {
                                fitSeats();
                                startMulti();
                            } else if (multiplayer)
                                openLobby();
                            else
                                openSelect(true);
                        } else
                            audio.playSfx(Sfx::Back);
                    }
                }
                if (screen == Screen::Library && (secondary || key(SDL_SCANCODE_TAB)))
                    openOptions();
                if (screen == Screen::Library && (press(6) || key(SDL_SCANCODE_O)))
                    openDownloads();
            } else if (screen == Screen::Select) {
                if ((!settings.wiiGuitar && press(3)) || (guitarMenu && press(blueFret)) || key(SDL_SCANCODE_N)) {
                    settings.noFail = !settings.noFail;
                    audio.playSfx(Sfx::Toggle);
                }
                if (selectStep == 0) {
                    if (up || down) {
                        const int n = int(parts.size());
                        partRow = (partRow + n + (down ? 1 : -1)) % n;
                        audio.playSfx(Sfx::Move);
                    }
                    if (accept) {
                        diffRow = nearestDifficulty(*song, selectedPart(), settings.difficulty);
                        selectStep = 1;
                        audio.playSfx(Sfx::Select, .7f);
                    } else if (back) {
                        audio.playSfx(Sfx::Back);
                        screen = Screen::Library;
                    }
                } else {
                    // Uncharted difficulties are shown but skipped over.
                    if (up || down) {
                        for (int d = diffRow + (down ? 1 : -1); d >= 0 && d < 4; d += down ? 1 : -1)
                            if (findTrack(*song, selectedPart(), d) >= 0) {
                                diffRow = d;
                                audio.playSfx(Sfx::Move);
                                break;
                            }
                    }
                    if (accept) {
                        const int t = findTrack(*song, selectedPart(), diffRow);
                        if (t >= 0) {
                            trackIndex = size_t(t);
                            settings.part = partIndex(selectedPart());
                            settings.difficulty = diffRow;
                            try {
                                settings.save(config);
                            } catch (const std::exception &e) {
                                SDL_Log("Switch Hero: %s", e.what());
                            }
                            audio.playSfx(Sfx::Select);
                            if (practiceMode)
                                openSections();
                            else
                                start();
                        }
                    } else if (back) {
                        audio.playSfx(Sfx::Back);
                        if (parts.size() > 1)
                            selectStep = 0;
                        else
                            screen = Screen::Library;
                    }
                }
            } else if (screen == Screen::Download && ftpRunning()) {
                // FTP mode owns the screen; Plus (or Back) stops it.
                if (pause || back) {
                    setFtp(false);
                    audio.playSfx(Sfx::Back);
                }
            } else if (screen == Screen::Download) {
                downloads = downloader->view();
                if (downloads.results.size() != ownedFor || downloads.downloads != ownedAt) {
                    // Checking the SD card per row per frame is slow; do it when the list changes.
                    owned.clear();
                    for (const auto &c : downloads.results)
                        owned.push_back(downloader->inLibrary(c));
                    ownedFor = downloads.results.size(), ownedAt = downloads.downloads;
                }
                const size_t count = downloads.results.size();
                downloadRow = count ? std::min(downloadRow, count - 1) : 0;
                {
                    const std::string url = count ? enchor::albumArtUrl(downloads.results[downloadRow]) : std::string();
                    if (url != artUrl) {
                        retire(downloadArt);
                        if (artDecoding.valid())
                            staleArt.push_back(std::move(artDecoding));
                        artUrl = url, artUrlAt = now();
                        artRequested = false, artSettled = url.empty();
                    }
                    // Wait for the cursor to rest, so scrolling past covers never fetches them.
                    if (!artRequested && !artUrl.empty() && now() - artUrlAt > .25) {
                        downloader->wantArt(artUrl);
                        artRequested = true;
                    }
                    if (artRequested && !artSettled && !artDecoding.valid())
                        if (auto bytes = downloader->art(artUrl)) {
                            if (bytes->empty())
                                artSettled = true; // no cover; the panel shows a disc instead
                            else
                                artDecoding = std::async(std::launch::async,
                                                         [bytes] {
                                                             runInBackground();
                                                             return look::decodeImage(*bytes);
                                                         });
                        }
                    if (artDecoding.valid() &&
                        artDecoding.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                        downloadArt = look::uploadArtwork(artDecoding.get());
                        artSettled = true;
                    }
                    staleArt.erase(std::remove_if(staleArt.begin(), staleArt.end(),
                                                  [](auto &f) {
                                                      return f.wait_for(std::chrono::seconds(0)) ==
                                                             std::future_status::ready;
                                                  }),
                                   staleArt.end());
                }
                if (typing) {
                    if (key(SDL_SCANCODE_RETURN) || key(SDL_SCANCODE_KP_ENTER)) {
                        typing = false;
                        downloader->search(query);
                        downloadRow = 0;
                        audio.playSfx(Sfx::Select, .7f);
                    } else if (key(SDL_SCANCODE_ESCAPE))
                        typing = false;
                } else {
                    if (count && (up || down)) {
                        downloadRow = (downloadRow + count + (down ? 1 : -1)) % count;
                        audio.playSfx(Sfx::Move);
                    }
                    // ZR (orange on a guitar) fetches the chart to listen to before
                    // downloading it, or stops listening.
                    if (count && ((!settings.wiiGuitar && press(33)) || (guitarMenu && press(settings.guitar.frets[4])) ||
                                  key(SDL_SCANCODE_V))) {
                        const auto &chart = downloads.results[downloadRow];
                        listenError.clear();
                        if (listenMd5 == chart.md5) {
                            listenMd5.clear();
                            downloader->stopPreview();
                            audio.playSfx(Sfx::Back);
                        } else if (owned[downloadRow])
                            audio.playSfx(Sfx::Back); // already in the list, where it previews anyway
                        else {
                            listenMd5 = chart.md5;
                            downloader->preview(chart);
                            audio.playSfx(Sfx::Select, .7f);
                        }
                    }
                    // Fetch the next page before the player reaches the end of this one.
                    if (count && downloadRow + 4 >= count && downloads.more())
                        downloader->nextPage();
                    // A queues a chart, or takes it back off the queue; the one
                    // downloading now keeps going.
                    if (accept && count) {
                        const auto &chart = downloads.results[downloadRow];
                        const bool queued = std::find(downloads.queued.begin(), downloads.queued.end(), chart.md5) !=
                                            downloads.queued.end();
                        if (owned[downloadRow] || chart.md5 == downloads.current)
                            audio.playSfx(Sfx::Back);
                        else if (queued) {
                            downloader->unqueue(chart.md5);
                            audio.playSfx(Sfx::Toggle);
                        } else {
                            // Downloading what is being heard: the preview's folder
                            // moves into the list, so let go of its files first.
                            if (listenMd5 == chart.md5) {
                                if (previewActive)
                                    audio.stop();
                                previewActive = false;
                                listenMd5.clear();
                            }
                            downloader->download(chart);
                            audio.playSfx(Sfx::Select);
                        }
                    }
                    if (((!settings.wiiGuitar && press(3)) || (guitarMenu && press(blueFret)) || key(SDL_SCANCODE_X)) &&
                        (!downloads.current.empty() || !downloads.queued.empty())) {
                        downloader->cancelAll();
                        audio.playSfx(Sfx::Back);
                    }
                    if (secondary || key(SDL_SCANCODE_SLASH)) {
                        audio.playSfx(Sfx::Select, .7f);
                        openSearch();
                    }
                    if (pause) {
                        audio.playSfx(Sfx::Select, .7f);
                        setFtp(true);
                    }
                    if (back) {
                        // Back always leaves; a queue keeps downloading behind the
                        // menus, and its songs join the list as they finish.
                        audio.playSfx(Sfx::Back);
                        screen = downloadReturn;
                        retire(downloadArt);
                        artUrl.clear();
                        if (!listenMd5.empty()) {
                            listenMd5.clear();
                            downloader->stopPreview();
                        }
                        if (downloads.current.empty() && downloads.queued.empty()) {
                            // Pick up what was downloaded, and land on the newest one.
                            if (downloads.downloads != downloadsSeen) {
                                downloadsSeen = downloads.downloads;
                                scanLibrary(entries);
                                sortEntries();
                                for (size_t i = 0; i < entries.size(); ++i)
                                    if (entries[i].folder.filename() == downloads.lastFolder)
                                        selected = i;
                                selected = entries.empty() ? 0 : std::min(selected, entries.size() - 1);
                                loadSelected();
                                screen = Screen::Library;
                            }
                        }
                    }
                }
            } else if (screen == Screen::Settings) {
                auto leaveOptions = [&]() {
                    try {
                        settings.save(config);
                        message.clear();
                    } catch (const std::exception &e) {
                        message = e.what();
                    }
                    audio.playSfx(Sfx::Back);
                    screen = optionsReturn;
                };
                if (remapping >= 0) {
                    // The first allowed button pressed takes the slot; one that
                    // already had a job swaps with it. Minus is a button to bind
                    // only for star power, and cancels otherwise; Plus always cancels.
                    int got = -1;
                    for (int b = 0; b <= 33 && got < 0; ++b)
                        if (press(b) && controlAllowed(b, remapping))
                            got = b;
                    if (got >= 0) {
                        Controls &c = settings.controls();
                        const Controls before = c;
                        if (assignControl(c, remapping, got)) {
                            message.clear();
                            for (int j = 0; j < Controls::Slots; ++j)
                                if (j != remapping && c.slot(j) != before.slot(j))
                                    message = tr("Swapped: {} is now on {}", bindingName(c.slot(j)),
                                                 optionRows(optionsPage, settings, false)[size_t(j)].label);
                            if (!message.empty())
                                goodNews = message;
                            audio.playSfx(Sfx::Toggle, .8f);
                        } else
                            message = tr("That button cannot go there");
                        remapping = -1;
                    } else if (back || pause)
                        remapping = -1;
                } else if (diagnostics) {
                    if (back || accept) {
                        diagnostics = false; // the panel closes first
                        audio.playSfx(Sfx::Back);
                    }
                } else if (optionsPage < 0) {
                    const int count = int(optionPages.size()) + 1; // the pages, then Back
                    if (up || down) {
                        optionsTop = (optionsTop + count + (down ? 1 : -1)) % count;
                        audio.playSfx(Sfx::Move);
                    }
                    if (back || (accept && optionsTop == count - 1))
                        leaveOptions();
                    else if (accept) {
                        optionsPage = optionsTop, settingRow = 0, confirmReset = false;
                        message.clear();
                        audio.playSfx(Sfx::Select, .7f);
                    }
                } else {
                    const auto rows = optionRows(optionsPage, settings, confirmReset);
                    const int count = int(rows.size());
                    settingRow = std::clamp(settingRow, 0, count - 1);
                    if (up || down) {
                        settingRow = (settingRow + count + (down ? 1 : -1)) % count;
                        confirmReset = false;
                        message.clear();
                        audio.playSfx(Sfx::Move);
                    }
                    const auto &row = rows[size_t(settingRow)];
                    const int delta = right ? 1 : left ? -1 : 0;
                    if (delta && row.adjust)
                        audio.playSfx(Sfx::Toggle, .8f);
                    switch (row.id) {
                    case Opt::Mode:
                        if (delta || accept) {
                            int mode = settings.wiiGuitar ? 2 : settings.gamepad ? 0 : 1;
                            mode = (mode + (delta < 0 ? 2 : 1)) % 3;
                            settings.wiiGuitar = mode == 2;
                            settings.gamepad = mode == 0;
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::NoFail:
                        if (delta || accept) {
                            settings.noFail = !settings.noFail;
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::HitWindow:
                        if (accept) {
                            settings.hitWindow = (settings.hitWindow + 1) % 3;
                            audio.playSfx(Sfx::Toggle, .8f);
                        } else if (delta)
                            settings.hitWindow = std::clamp(settings.hitWindow + delta, 0, 2);
                        break;
                    case Opt::Speed:
                        // Right is faster, which is a shorter trip down the board.
                        settings.travel = std::clamp(settings.travel - delta * 0.05, 0.75, 3.0);
                        break;
                    case Opt::HitRatings:
                        if (delta || accept) {
                            settings.hitRatings = !settings.hitRatings;
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::Rumble:
                        if (delta || accept) {
                            settings.rumble = !settings.rumble;
                            if (settings.rumble)
                                controller.rumble(.7f, .25); // so the player feels what they turned on
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::Lefty:
                        if (delta || accept) {
                            settings.lefty = !settings.lefty;
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::Music:
                        settings.musicVolume = std::clamp(settings.musicVolume + delta, 0, 10);
                        break;
                    case Opt::Effects:
                        settings.sfxVolume = std::clamp(settings.sfxVolume + delta, 0, 10);
                        break;
                    case Opt::MenuMusic:
                        settings.menuMusic = std::clamp(settings.menuMusic + delta, 0, 10);
                        break;
                    case Opt::AudioOffset:
                        settings.audioMs = std::clamp(settings.audioMs + delta * 5, -500.0, 500.0);
                        break;
                    case Opt::VideoOffset:
                        settings.videoMs = std::clamp(settings.videoMs + delta * 5, -500.0, 500.0);
                        break;
                    case Opt::TimingOverlay:
                        if (delta || accept) {
                            settings.timingOverlay = !settings.timingOverlay;
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::Stage:
                        if (delta || accept) {
                            settings.stage = !settings.stage;
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::Lyrics:
                        if (delta || accept) {
                            settings.lyrics = !settings.lyrics;
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::BackgroundVideo:
                        if ((delta || accept) && BackgroundVideo::supported()) {
                            settings.backgroundVideo = !settings.backgroundVideo;
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::FilmGrain:
                        if (delta || accept) {
                            settings.filmGrain = !settings.filmGrain;
                            look::setGrain(settings.filmGrain);
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::CalibrateAudio:
                    case Opt::CalibrateVideo:
                        if (accept) {
                            audio.playSfx(Sfx::Select);
                            startCalibration(row.id == Opt::CalibrateVideo);
                        }
                        break;
                    case Opt::Fret:
                        if (accept) {
                            audio.playSfx(Sfx::Select, .7f);
                            remapping = row.fret;
                        }
                        break;
                    case Opt::Highway:
                        if (delta || accept) {
                            const int n = int(highwayThemes.size());
                            for (int step = 0; step < n; ++step) {
                                settings.highway = (settings.highway + (delta < 0 ? n - 1 : 1)) % n;
                                if (openBoards.count(settings.highway))
                                    break;
                            }
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::Palette:
                        if (delta || accept) {
                            const int n = int(look::palettes().size());
                            for (int step = 0; step < n; ++step) {
                                settings.palette = (settings.palette + (delta < 0 ? n - 1 : 1)) % n;
                                if (openNotes.count(settings.palette))
                                    break;
                            }
                            look::setPalette(size_t(settings.palette));
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::Language:
                        if (delta || accept) {
                            settings.language =
                                (std::max(0, settings.language) + (delta < 0 ? lang::Count - 1 : 1)) % lang::Count;
                            lang::set(lang::Language(settings.language));
                            if (accept)
                                audio.playSfx(Sfx::Toggle, .8f);
                        }
                        break;
                    case Opt::Test:
                        if (accept) {
                            diagnostics = true;
                            audio.playSfx(Sfx::Toggle);
                        }
                        break;
                    case Opt::Reset:
                        if (accept && !confirmReset) {
                            confirmReset = true;
                            audio.playSfx(Sfx::Toggle);
                        } else if (accept) {
                            // Keep what the game remembers rather than what the player
                            // set: last part, difficulty and song, and the list order.
                            const Settings kept = settings;
                            settings = Settings{};
                            settings.part = kept.part, settings.difficulty = kept.difficulty;
                            settings.lastSong = kept.lastSong, settings.sortMode = kept.sortMode;
                            settings.language = kept.language;
                            look::setPalette(size_t(settings.palette));
                            look::setGrain(settings.filmGrain);
                            confirmReset = false;
                            message = goodNews = tr("Options reset to defaults");
                            audio.playSfx(Sfx::Select);
                        }
                        break;
                    }
                    if (back) {
                        optionsPage = -1, confirmReset = false;
                        message.clear();
                        audio.playSfx(Sfx::Back);
                    }
                }
            } else if (screen == Screen::Playing && multi) {
                const double time = songTime();
                // Undocking mid-song cannot be allowed to leave three players
                // holding pads they can no longer see a board for.
                if (!platform::docked()) {
                    frozen = time;
                    audio.pause(true);
                    audio.playSfx(Sfx::Back);
                    message = tr("Dock the console to carry on");
                    screen = Screen::Paused;
                } else if (pause) {
                    frozen = time;
                    audio.pause(true);
                    audio.playSfx(Sfx::Back);
                    screen = Screen::Paused;
                } else {
                    const bool attacking = multiMode == MultiMode::BandDuel || multiMode == MultiMode::Battle;
                    // The rival plays its own chart and throws at one board at a time.
                    if (duelState) {
                        duelState->update(time, 0);
                        if (duelState->receivedAt > lastRivalStrike) {
                            lastRivalStrike = duelState->receivedAt;
                            const size_t n = multi->size();
                            for (size_t k = 1; k <= n; ++k) {
                                const size_t c = (rivalTarget + k) % n;
                                if (!multi->isOut(c)) {
                                    rivalTarget = c;
                                    seatFx[c] = duelState->onPlayer, seatStruckAt[c] = time, seatFrom[c] = -1;
                                    break;
                                }
                            }
                        }
                    }
                    for (size_t i = 0; i < multi->size(); ++i) {
                        const size_t seat = i < lobbySeats.size() ? lobbySeats[i] : i;
                        double seatStamp = -1;
                        float seatWhammy = 0;
                        const uint64_t held =
                            controller.read(settings.wiiGuitar, true, &seatStamp, seat, &seatWhammy);
                        // The frame's general read already took player one's
                        // press stamp, so theirs comes from there.
                        if (seat == 0)
                            seatStamp = pressedAtSeconds;
                        const uint64_t hit = held & ~previousSeatButtons[seat];
                        previousSeatButtons[seat] = held;
                        // Any seat may hold a guitar, so guitar mode gives every
                        // seat the guitar fret layout and the strum bar.
                        uint8_t playerFrets =
                            seatFrets(settings.wiiGuitar, held, settings.pad.frets, settings.guitar.frets);
                        if ((hit & bit(ctl.star)) && !attacking)
                            (*multi)[i].activate();
                        else if ((hit & bit(ctl.star)) && seatArmed[i] > 0 && !multi->isOut(i))
                            throwAttack(i, time);
                        // A broken string kills a fret until it is mashed back on.
                        if (auto &fx = seatFx[i]; fx.kind == duel::Attack::String && time < fx.until) {
                            if ((playerFrets & ~seatLastFrets[i]) & (1 << fx.lane))
                                if (--fx.presses <= 0)
                                    fx.until = time;
                            seatLastFrets[i] = playerFrets;
                            playerFrets = uint8_t(playerFrets & ~(1 << fx.lane));
                        } else
                            seatLastFrets[i] = playerFrets;
                        // Kept for the render: the highway lights the fret a
                        // player is holding from this, so without it their
                        // buttons only lit when a note was actually judged.
                        seatFretsNow[i] = playerFrets;
                        auto &p = (*multi)[i];
                        p.whammy(seatWhammy, time);
                        p.update(time, playerFrets, strummed(hit, ctl.open), bool(hit & bit(ctl.open)),
                                 seatPressTime(time, seatStamp));
                        if (attacking)
                            while (p.power >= .25) { // each star phrase arms an attack instead
                                p.power -= .25;
                                if (seatArmed[i] < 2)
                                    seatHand[i][size_t(seatArmed[i])] = duel::pickAttack(uint64_t(time * 1000) * 7 + i * 31 + size_t(seatArmed[i]));
                                seatArmed[i] = std::min(2, seatArmed[i] + 1);
                            }
                        // One screech per fumble, and the rate limit is shared:
                        // four players dropping notes at once would otherwise
                        // machine-gun the sound.
                        if (p.misses > seatShownMisses[i]) {
                            if (now() - lastMissSound > .4) {
                                audio.playSfx(Sfx::Miss, .75f);
                                lastMissSound = now();
                            }
                            seatShownMisses[i] = p.misses;
                        }
                        // Shout out long streaks and star power, per player.
                        if (p.combo / 50 > seatMilestone[i]) {
                            seatMilestone[i] = p.combo / 50;
                            seatCallout[i] = tr("{} NOTE STREAK!", seatMilestone[i] * 50);
                            seatCalloutAt[i] = now();
                            audio.playSfx(Sfx::Streak);
                        } else if (p.combo < seatMilestone[i] * 50)
                            seatMilestone[i] = p.combo / 50;
                        if (p.powerActive && !seatWasPower[i]) {
                            seatCallout[i] = "STAR POWER!";
                            seatCalloutAt[i] = now();
                            audio.playSfx(Sfx::StarPower);
                        }
                        seatWasPower[i] = p.powerActive;
                    }
                    if (time < 0) {
                        // Count the song in with drumstick clicks, as single
                        // player does over its lead-in.
                        const int count = int(std::ceil(-time));
                        if (count != shownCount) {
                            shownCount = count;
                            audio.playSfx(Sfx::Count, .8f);
                        }
                    }
                    if (multiMode != MultiMode::Versus || versusKO)
                        multi->outRules(time, multiMode == MultiMode::Band);
                    const bool failedBand = multi->band && multi->bandFailed;
                    const bool decided = (duelState && duelState->rivalOut()) ||
                                         ((multiMode == MultiMode::Battle || versusKO) && multi->standing() <= 1);
                    if (auto e = audio.error(); !e.empty()) {
                        audio.pause(true);
                        screen = Screen::Paused;
                        message = e;
                    } else if (failedBand) {
                        audio.pause(true);
                        audio.playSfx(Sfx::Fail);
                        frozen = time;
                        screen = Screen::Results;
                        finishMulti(true);
                    } else if (audio.position() > audio.duration() + 0.3 || decided) {
                        audio.pause(true);
                        audio.playSfx(Sfx::Win);
                        frozen = time;
                        screen = Screen::Results;
                        if (multiMode != MultiMode::Versus)
                            finishMulti(false);
                        // Multiplayer never writes a high score: scores.cfg is
                        // keyed by song, part and difficulty with no room for a
                        // player, and four runs would fight over one record.
                        newBest = false, previousBest = -1;
                    }
                }
            } else if (multi && (screen == Screen::Results || screen == Screen::Paused)) {
                // Multiplayer has no per-run menu: there is no single player's
                // difficulty to change and no high score to chase. A plays the
                // same line-up again, B goes back to the list.
                if (screen == Screen::Results && now() - screenChangedAt >= resultsLockout) {
                    if (accept) {
                        audio.playSfx(Sfx::Select);
                        startMulti();
                    } else if (back) {
                        audio.stop();
                        audio.playSfx(Sfx::Back);
                        multi.reset(), duelState.reset();
                        screen = multiHome();
                    }
                } else if (screen == Screen::Paused) {
                    // The same menu single player has, less the difficulty row:
                    // there are up to four difficulties in play and no one of
                    // them to change.
                    if (up || down) {
                        pauseRow = (pauseRow + 3 + (down ? 1 : -1)) % 3;
                        audio.playSfx(Sfx::Move);
                    }
                    const bool resume = pause || back || (accept && pauseRow == 0);
                    if (resume && platform::docked()) {
                        // Undocking is one of the things that pauses a song;
                        // refuse to resume until the console is back in its dock.
                        message.clear();
                        countdownAt = now(), countdownShown = 0;
                        screen = Screen::Countdown;
                    } else if (accept && pauseRow == 1) {
                        audio.playSfx(Sfx::Select);
                        startMulti();
                    } else if (accept && pauseRow == 2) {
                        audio.stop();
                        audio.playSfx(Sfx::Back);
                        multi.reset(), duelState.reset();
                        message.clear();
                        screen = multiHome();
                    }
                }
            } else if (screen == Screen::Playing) {
                double time = songTime();
                // Minus pauses unless it was bound to star power; Plus always does.
                if (pause || (back && !(ctl.star == 4 && press(4)))) {
                    frozen = time;
                    audio.pause(true);
                    audio.playSfx(Sfx::Back);
                    screen = Screen::Paused;
                } else {
                    const bool throwing = press(ctl.star) || key(SDL_SCANCODE_LSHIFT);
                    if (duelState) {
                        if (throwing && duelState->fire(time) != duel::Attack::None)
                            audio.playSfx(Sfx::StarPower);
                    } else if (throwing)
                        session->activate();
                    uint8_t playFrets = frets;
                    if (duelState) {
                        duelState->update(time, uint8_t(frets & ~duelLastFrets));
                        duelLastFrets = frets;
                        playFrets = duelState->mask(frets, time);
                    }
                    // On a keyboard, holding W wobbles a virtual bar.
                    if (keys[SDL_SCANCODE_W])
                        whammyInput = float(.5 + .5 * std::sin(now() * 25));
                    session->whammy(whammyInput, time);
                    session->update(time, playFrets, up || down || press(ctl.open) || key(SDL_SCANCODE_SPACE),
                                    press(ctl.open) || key(SDL_SCANCODE_SPACE), pressTime(time));
                    if (duelState)
                        while (session->power >= .25) { // each star phrase arms an attack instead
                            session->power -= .25;
                            duelState->armed = std::min(2, duelState->armed + 1);
                        }
                    if (time < runStart) {
                        // Count the song (or the practice loop) in with drumstick clicks.
                        const int count = int(std::ceil(runStart - time));
                        if (count != shownCount) {
                            shownCount = count;
                            audio.playSfx(Sfx::Count, .8f);
                        }
                    }
                    if (session->misses > shownMisses) {
                        // One screech per fumble, not one per note: a dropped run
                        // would otherwise machine-gun the sound.
                        if (now() - lastMissSound > .4) {
                            audio.playSfx(Sfx::Miss, .75f);
                            lastMissSound = now();
                        }
                        if (settings.rumble && now() - lastMissRumble > .15) {
                            controller.rumble(.35f, .06);
                            lastMissRumble = now();
                        }
                        shownMisses = session->misses;
                    }
                    // Shout out long streaks and star power, the moments worth celebrating.
                    if (session->combo / 50 > milestone) {
                        milestone = session->combo / 50;
                        callout = tr("{} NOTE STREAK!", milestone * 50);
                        calloutAt = now();
                        audio.playSfx(Sfx::Streak);
                    } else if (session->combo < milestone * 50)
                        milestone = session->combo / 50;
                    if (session->powerActive && !wasPower) {
                        callout = "STAR POWER!", calloutSub.clear();
                        calloutAt = now();
                        powerFlashAt = now();
                        audio.playSfx(Sfx::StarPower);
                        if (settings.rumble)
                            controller.rumble(1, .35);
                    }
                    // A solo just ended: how much of it landed, and what it paid.
                    if (session->lastSolo.at > shownSoloAt) {
                        shownSoloAt = session->lastSolo.at;
                        const auto &solo = session->lastSolo;
                        const int pct = solo.total ? solo.hit * 100 / solo.total : 0;
                        callout = pct == 100 ? std::string(tr("PERFECT SOLO!")) : tr("SOLO {}%", pct);
                        calloutSub = "+" + grouped(int(solo.bonus));
                        calloutAt = now();
                        audio.playSfx(Sfx::Streak);
                        if (settings.rumble)
                            controller.rumble(.6f, .18);
                    }
                    wasPower = session->powerActive;
                    // Guitar cuts out while the meter is in the red, as in the originals.
                    audio.muteGuitar(session->inRed());
                    if (session->failed) {
                        audio.pause(true);
                        audio.muteGuitar(false);
                        audio.playSfx(Sfx::Fail);
                        frozen = time;
                        screen = Screen::Results;
                        if (duelState) {
                            duelOutcome = -1;
                            careerNews = tr("{} wins this one. Throw more attacks!", duel::rivals()[size_t(duelRival)].name);
                            careerCash.clear(), careerNewsAt = now();
                        }
                    } else if (auto e = audio.error(); !e.empty()) {
                        audio.pause(true);
                        screen = Screen::Paused;
                        message = e;
                    } else if (practiceMode && (time > practiceTo + .4 || audio.position() > audio.duration() + 0.3)) {
                        // End of the loop: note how it went and go round again.
                        const int judged = session->hits + session->misses;
                        lastLoopPct = judged ? session->hits * 100 / judged : 100;
                        ++practiceLoops;
                        restartLoop();
                    } else if (!practiceMode && (audio.position() > audio.duration() + 0.3 ||
                                                 (duelState && duelState->rivalOut()))) {
                        audio.pause(true);
                        audio.playSfx(Sfx::Win);
                        frozen = time;
                        screen = Screen::Results;
                        // Only a finished song is recorded; a failed one never is.
                        const double accuracy =
                            session->state.empty() ? 1 : double(session->hits) / double(session->state.size());
                        const std::string folder = song->folder.filename().string();
                        const auto *before = scores.find(folder, session->track->instrument, session->track->difficulty);
                        previousBest = before ? before->score : -1;
                        newBest = scores.submit(folder, session->track->instrument, session->track->difficulty,
                                                {int(session->score), starsFor(accuracy, false), int(accuracy * 100),
                                                 session->misses == 0});
                        if (careerRun && careerTier < career.tiers.size()) {
                            // A chart without the career's difficulty was played at the nearest
                            // one; it still counts for the career.
                            if (session->track->difficulty != career.difficulty)
                                scores.submit(folder, "Guitar", career.difficulty,
                                              {int(session->score), starsFor(accuracy, false), int(accuracy * 100),
                                               session->misses == 0});
                            const auto &tier = career.tiers[careerTier];
                            if (career.ownRecord && !tier.songs.empty())
                                career.recordBand(tier.songs[std::min(careerSong, tier.songs.size() - 1)],
                                                  starsFor(accuracy, false));
                            career.bestStreak = std::max(career.bestStreak, session->maxCombo);
                            career.fullCombos += session->misses == 0 ? 1 : 0;
                            career.secondsPlayed += song->duration;
                            // The Inferno has no setlist to pay for: only its duel.
                            const int earned = tier.songs.empty() ? 0
                                             : career.award(tier.songs[std::min(careerSong, tier.songs.size() - 1)],
                                                            careerTier, starsFor(accuracy, false));
                            careerCash = earned ? tr("+${} cash", grouped(earned)) : std::string();
                            if (tier.songs.empty()) {
                                careerNews.clear();
                            } else if (!careerHadNext && career.tierOpen(scores, careerTier + 1)) {
                                const auto &v = career::venues()[size_t(career.tiers[careerTier + 1].venue)];
                                careerNews = tr("NEW VENUE: {}", tr(v.name));
                            } else if (!careerHadEncore && career.encoreOpen(scores, careerTier))
                                careerNews = tr("ENCORE! The crowd wants one more");
                            else if (careerTier + 1 == career.tiers.size() &&
                                     career.cleared(scores, tier.songs.back()))
                                careerNews = tr("{} conquered the world", career.band);
                            else
                                careerNews = tr("Gig done at {}", tr(career::venues()[size_t(tier.venue)].name));
                            careerNewsAt = now();
                            if (duelState) {
                                const auto &rv = duel::rivals()[size_t(duelRival)];
                                const bool won = duelState->rivalOut() || session->meter >= duelState->rivalMeter;
                                duelOutcome = won ? 1 : -1;
                                if (won && !career.beaten.count(duelRival)) {
                                    career.beaten.insert(duelRival);
                                    const int prize = career::Career::duelPrize(duelRival);
                                    career.cash += prize;
                                    careerCash = tr("+${} prize", grouped(prize));
                                    // A prize from the shop that only this rival gives away.
                                    for (const auto &item : career::shop())
                                        if (item.rival == duelRival)
                                            careerCash += "   " + std::string(tr("+ {} in the shop", tr(item.name)));
                                }
                                if (won && duelRival == duel::finalBoss)
                                    careerNews = tr("{} sent {} back downstairs. Legends forever!", career.band, rv.name);
                                else if (won && careerTier + 1 < career.tiers.size())
                                    careerNews = tr("You beat {}! NEW VENUE: {}", rv.name,
                                                    tr(career::venues()[size_t(career.tiers[careerTier + 1].venue)].name));
                                else if (won)
                                    careerNews = tr("You beat {}! {} rules the world", rv.name, career.band);
                                else
                                    careerNews = tr("{} wins this one. Throw more attacks!", rv.name),
                                    careerCash.clear();
                            }
                            saveCareer();
                        } else if (duelState) {
                            // A Battle menu rematch: the same rules, nothing to pay out.
                            const auto &rv = duel::rivals()[size_t(duelRival)];
                            const bool won = duelState->rivalOut() || session->meter >= duelState->rivalMeter;
                            duelOutcome = won ? 1 : -1;
                            careerNews = won ? tr("You beat {}!", rv.name) : tr("{} wins this one. Throw more attacks!", rv.name);
                            careerCash.clear(), careerNewsAt = now();
                        }
                        try {
                            scores.save(scoresPath);
                        } catch (const std::exception &e) {
                            message = e.what();
                        }
                    }
                }
            } else if (screen == Screen::Paused) {
                // Resume, restart, change difficulty, quit. Back and Plus resume, so
                // backing out of a pause can never throw the song away.
                if (up || down) {
                    pauseRow = (pauseRow + 4 + (down ? 1 : -1)) % 4;
                    audio.playSfx(Sfx::Move);
                }
                const bool resume = pause || back || (accept && pauseRow == 0);
                if (resume) {
                    if (audio.error().empty()) {
                        // Count back in rather than dropping the player straight into notes.
                        countdownAt = now(), countdownShown = 0;
                        message.clear();
                        screen = Screen::Countdown;
                    } else if (back) {
                        audio.stop();
                        audio.playSfx(Sfx::Back);
                        screen = Screen::Library;
                    }
                } else if (accept && pauseRow == 1) {
                    audio.playSfx(Sfx::Select);
                    if (practiceMode)
                        restartLoop();
                    else
                        start();
                } else if (accept && pauseRow == 2) {
                    audio.stop();
                    audio.playSfx(Sfx::Select, .7f);
                    if (practiceMode)
                        openSections();
                    else
                        openSelect(false);
                } else if (accept && pauseRow == 3) {
                    audio.stop();
                    audio.playSfx(Sfx::Back);
                    screen = careerRun ? Screen::Career : battleRun ? Screen::Battle : Screen::Library;
                    message.clear();
                }
            } else if (screen == Screen::Countdown) {
                const double left = 3 - (now() - countdownAt);
                if (pause || back) {
                    audio.playSfx(Sfx::Back);
                    screen = Screen::Paused;
                } else if (left <= 0) {
                    restartClock();
                    audio.pause(false);
                    screen = Screen::Playing;
                } else if (int(std::ceil(left)) != countdownShown) {
                    countdownShown = int(std::ceil(left));
                    audio.playSfx(Sfx::Count, .8f);
                }
            } else if (screen == Screen::Calibrate) {
                const double time = calibrationTime();
                if (!calibration.done()) {
                    const uint8_t rising = frets & uint8_t(~calibrationFrets);
                    calibrationFrets = frets;
                    if (back) {
                        audio.stop();
                        audio.playSfx(Sfx::Back);
                        screen = Screen::Settings;
                    } else if (rising || up || down || press(1) || key(SDL_SCANCODE_SPACE)) {
                        calibration.tap(pressTime(time));
                        if (calibration.done()) {
                            audio.stop();
                            audio.playSfx(Sfx::Streak);
                        }
                    }
                } else if (accept) {
                    (calibratingVideo ? settings.videoMs : settings.audioMs) = calibrationResult();
                    settings.save(config);
                    audio.playSfx(Sfx::Select);
                    screen = Screen::Settings;
                } else if (secondary || key(SDL_SCANCODE_R)) {
                    audio.playSfx(Sfx::Select, .7f);
                    startCalibration(calibratingVideo);
                } else if (back) {
                    audio.playSfx(Sfx::Back);
                    screen = Screen::Settings;
                }
            } else if (screen == Screen::Results && now() - screenChangedAt < resultsLockout) {
                // The song can end, or fail, in the middle of a run of notes, and
                // B is the orange fret. Presses aimed at the song must not land on
                // this menu and throw the results away, so it waits a moment.
            } else if (screen == Screen::Results) {
                if (secondary && !resultSections.empty()) {
                    showSections = !showSections;
                    audio.playSfx(Sfx::Toggle);
                }
                // Continue, retry, change difficulty.
                if (up || down) {
                    const int rows = offsetTip ? 4 : 3;
                    resultRow = (resultRow + rows + (down ? 1 : -1)) % rows;
                    audio.playSfx(Sfx::Move);
                }
                if (back || (accept && resultRow == 0)) {
                    audio.stop();
                    audio.playSfx(Sfx::Back);
                    screen = careerRun ? Screen::Career : battleRun ? Screen::Battle : Screen::Library;
                } else if (accept && resultRow == 1) {
                    audio.playSfx(Sfx::Select);
                    start();
                } else if (accept && resultRow == 2 && (careerRun || battleRun)) {
                    audio.stop();
                    audio.playSfx(Sfx::Back);
                    screen = careerRun ? Screen::Career : Screen::Battle;
                } else if (accept && resultRow == 2) {
                    audio.stop();
                    audio.playSfx(Sfx::Select, .7f);
                    openSelect(false);
                } else if (accept && resultRow == 3 && offsetTip && !offsetTipApplied) {
                    // Late hits mean the song should be judged later: a positive
                    // audio offset does exactly that, and moves the notes with it.
                    settings.audioMs = std::clamp(settings.audioMs + offsetTip, -500.0, 500.0);
                    offsetTipApplied = true;
                    try {
                        settings.save(config);
                    } catch (const std::exception &e) {
                        message = e.what();
                    }
                    audio.playSfx(Sfx::Select);
                }
            }
            // Downloads finishing while the player is elsewhere: check the card
            // again behind the menus, so the new songs join the list.
            if (ftp)
                ftpStatus = ftp->status();
            if (ftpCardChanged && !ftpRunning() && !refresh.valid()) {
                // Songs copied over FTP join the list once the server stops,
                // the same way finished downloads do.
                ftpCardChanged = false;
                refreshVersion = libraryVersion;
                refresh = std::async(std::launch::async, [&root, known = entries, &stopRefresh] {
                    runInBackground();
                    return fret::scanLibrary(root, known, {}, &stopRefresh);
                });
            }
            if (downloader && screen != Screen::Download && !refresh.valid() && downloader->completed() != downloadsSeen) {
                downloadsSeen = downloader->completed();
                refreshVersion = libraryVersion;
                refresh = std::async(std::launch::async, [&root, known = entries, &stopRefresh] {
                    runInBackground();
                    return fret::scanLibrary(root, known, {}, &stopRefresh);
                });
            }
            // The background check of the card: when it finds the cached list out
            // of date, swap in the fresh one, keeping the cursor on its song.
            if (refresh.valid() && refresh.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                std::vector<Entry> fresh;
                try {
                    fresh = refresh.get();
                } catch (const std::exception &e) {
                    SDL_Log("Switch Hero: %s", e.what());
                    fresh = entries;
                }
                auto byFolder = [](std::vector<Entry> v) {
                    std::sort(v.begin(), v.end(), [](const Entry &a, const Entry &b) { return a.folder < b.folder; });
                    return v;
                };
                // A scan or deletion since it started makes it stale; the next start checks again.
                if (refreshVersion == libraryVersion && byFolder(fresh) != byFolder(entries)) {
                    const fs::path keep = selected < entries.size() ? entries[selected].folder : fs::path();
                    entries = std::move(fresh);
                    bool kept = false;
                    for (size_t i = 0; i < entries.size(); ++i)
                        if (entries[i].folder == keep)
                            selected = i, kept = true;
                    if (!kept)
                        selected = entries.empty() ? 0 : std::min(selected, entries.size() - 1);
                    sortEntries(); // the kept song stays selected
                    ++libraryVersion;
                    ownedAt = -1; // the download list rechecks what is in the library
                    // The song under the cursor went away: load whatever is there now,
                    // unless a song is already chosen and being set up or played.
                    if (!kept && (screen == Screen::Main || screen == Screen::Library))
                        selectEntry();
                    saveLibrary();
                }
            }
            // Background chart loads: start one once the cursor rests, install it
            // when it lands, and let superseded ones finish and drop.
            staleLoads.erase(std::remove_if(staleLoads.begin(), staleLoads.end(),
                                            [](std::future<Loaded> &f) {
                                                return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
                                            }),
                             staleLoads.end());
            if (loadPending && now() - selectionChangedAt > .15 && selected < entries.size()) {
                loading = std::async(std::launch::async, [folder = entries[selected].folder] {
                    runInBackground();
                    return loadEntry(folder);
                });
                loadPending = false;
            }
            if (loading.valid() && loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                auto l = loading.get();
                if (selected < entries.size() && entries[selected].folder == l.folder && !song)
                    install(std::move(l));
            }
            // The preview plays only while picking a song. It starts once the cursor
            // settles, fades in, and fades out again before looping, so browsing
            // quickly never stutters audio on and off.
            audio.setVolumes(settings.musicVolume / 10.0f, settings.sfxVolume / 10.0f);
            // The menu loop plays everywhere but a song and its calibration.
            audio.setMenuMusic(settings.menuMusic / 10.0f,
                               screen != Screen::Playing && screen != Screen::Paused && screen != Screen::Countdown &&
                                   screen != Screen::Results && screen != Screen::Calibrate);
            if (screen == Screen::Library || screen == Screen::Select) {
                const std::string folder = song ? song->folder.string() : std::string();
                if (previewActive && previewFolder != folder) {
                    audio.stop();
                    previewActive = false;
                }
                const double age = now() - previewStartedAt;
                if (previewActive && age > 26.5)
                    previewActive = false, previewFolder.clear(); // loop from the start point
                if (!previewActive && song && folder != previewFolder && now() - selectionChangedAt > .6) {
                    previewFolder = folder;
                    const double at = previewPoint(*song);
                    if (previewLoading.valid())
                        stalePreviews.push_back(std::move(previewLoading));
                    previewLoadingFolder = folder;
                    previewLoading = std::async(std::launch::async,
                                                [stems = song->audio, length = song->duration + song->offset, at] {
                                                    runInBackground();
                                                    return Audio::prepare(stems, length, at);
                                                });
                }
                if (previewLoading.valid() &&
                    previewLoading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                    try {
                        auto prepared = previewLoading.get();
                        if (previewLoadingFolder == folder) {
                            audio.setSongGain(0);
                            audio.playPrepared(std::move(prepared));
                            previewActive = true;
                            previewStartedAt = now();
                        }
                    } catch (const std::exception &) {
                        // A song that cannot preview still plays or reports its
                        // error when started; the list just stays quiet.
                    }
                }
                if (previewActive)
                    audio.setSongGain(float(std::clamp(std::min(age / 1.0, (26.5 - age) / 1.5), 0.0, 1.0)));
            } else if (screen == Screen::Download && downloader && !ftpRunning()) {
                // A chart heard before it is downloaded: the downloader fetches it
                // into a hidden folder, and it plays from its preview point.
                const std::string rowMd5 =
                    downloadRow < downloads.results.size() ? downloads.results[downloadRow].md5 : std::string();
                if (!listenMd5.empty() && listenMd5 != rowMd5) {
                    listenMd5.clear(); // the cursor moved on
                    downloader->stopPreview();
                }
                if (previewActive && previewFolder != listenMd5) {
                    audio.stop();
                    previewActive = false;
                    previewFolder.clear();
                }
                const double age = now() - previewStartedAt;
                if (previewActive && age > 26.5) {
                    // Once through is enough; the fetched chart stays ready to download.
                    audio.stop();
                    previewActive = false;
                    listenMd5.clear();
                }
                if (!listenMd5.empty() && !previewActive && previewFolder != listenMd5 &&
                    downloads.preview == Downloader::View::Preview::Ready && downloads.previewMd5 == listenMd5) {
                    previewFolder = listenMd5;
                    if (previewLoading.valid())
                        stalePreviews.push_back(std::move(previewLoading));
                    previewLoadingFolder = listenMd5;
                    previewLoading = std::async(std::launch::async, [folder = downloads.previewFolder] {
                        runInBackground();
                        const Song heard = loadSong(folder);
                        return Audio::prepare(heard.audio, heard.duration + heard.offset, previewPoint(heard));
                    });
                }
                if (previewLoading.valid() &&
                    previewLoading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                    try {
                        auto prepared = previewLoading.get();
                        if (previewLoadingFolder == listenMd5 && !listenMd5.empty()) {
                            audio.setSongGain(0);
                            audio.playPrepared(std::move(prepared));
                            previewActive = true;
                            previewStartedAt = now();
                        }
                    } catch (const std::exception &e) {
                        if (previewLoadingFolder == listenMd5)
                            listenError = e.what(), listenMd5.clear();
                    }
                }
                if (previewActive)
                    audio.setSongGain(float(std::clamp(std::min(age / 1.0, (26.5 - age) / 1.5), 0.0, 1.0)));
            } else if (previewActive || previewLoading.valid()) {
                if (previewActive)
                    audio.stop();
                if (previewLoading.valid())
                    stalePreviews.push_back(std::move(previewLoading));
                previewActive = false;
                previewFolder.clear();
            }
            stalePreviews.erase(std::remove_if(stalePreviews.begin(), stalePreviews.end(),
                                               [](auto &f) {
                                                   return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
                                               }),
                                stalePreviews.end());
            const double ui = now();
            if (screen != previousScreen) {
                if (screen == Screen::Paused)
                    pauseRow = 0;
                if (screen == Screen::Results) {
                    resultRow = 0, offsetTip = 0, offsetTipApplied = false;
                    showSections = false;
                    resultSections.clear();
                }
                // The timing tip is single player only: in multiplayer `session`
                // is null - every player has their own - and there is no one run
                // to offer a fix for. Reading it unguarded crashed the console
                // the moment any multiplayer song ended.
                if (screen == Screen::Results && session) {
                    resultSections = sectionStats(*song, *session);
                    // The median of the hits' timing errors: one fluffed note
                    // cannot drag it, and it needs enough hits to mean anything.
                    std::vector<double> errors;
                    for (const auto &st : session->state)
                        if (st.result == 1)
                            errors.push_back(st.error);
                    if (errors.size() >= 12) {
                        std::nth_element(errors.begin(), errors.begin() + std::ptrdiff_t(errors.size() / 2), errors.end());
                        const int ms = int(std::lround(errors[errors.size() / 2] * 1000));
                        if (std::abs(ms) >= 6)
                            offsetTip = ms;
                    }
                }
                previousScreen = screen, screenChangedAt = ui;
            }
            if (session) {
                if (session->score > shownScore)
                    scorePopAt = ui;
                if (session->multiplier() != shownMultiplier)
                    multiplierPopAt = ui, shownMultiplier = session->multiplier();
                shownScore = session->score;
            }
            const std::string glyphAccept = acceptGlyph(settings.wiiGuitar), glyphBack = backGlyph(settings.wiiGuitar),
                              glyphAlt = altGlyph(settings.wiiGuitar);
            // The decoder only runs while a song is on screen.
            if (screen != Screen::Playing && screen != Screen::Paused && screen != Screen::Countdown &&
                screen != Screen::Results && video.active())
                video.close();
            if (screen == Screen::Language) {
                wall(ui, ink::crt);
                auto title = stencil(66, ink::chrome, {116, 122, 138, 255});
                title.align = Align::Center;
                text(640, 70, "SWITCH", title);
                auto burning = stencil(66, ink::paper);
                burning.align = Align::Center;
                text(640, 126, "HERO", burning);
                auto head = stencil(44);
                head.align = Align::Center;
                text(640, 262, tr("CHOOSE YOUR LANGUAGE"), head);
                std::vector<std::string> names;
                for (int i = 0; i < lang::Count; ++i)
                    names.push_back(lang::nativeName(lang::Language(i)));
                menu(640, 390, 74, names, languageRow, ui, 420, 36);
                auto sub = body(18, ink::dim);
                sub.align = Align::Center;
                text(640, 600, tr("you can change it later in options"), sub);
                hints({{glyphAccept, tr("SELECT")}});
            } else if (screen == Screen::Welcome) {
                wall(ui, ink::crt);
                text(90, 40, tr("WELCOME"), stencil(76, ink::paper));
                text(90 + measure(tr("WELCOME"), Face::Stencil, 76) + 24, 78, tr("to the mixtape"), marker(28, ink::acid, -5));
                text(94, 136, tr("three quick steps before your first gig. Skip any of them."), body(17, ink::dim));
                const int playable = int(std::count_if(entries.begin(), entries.end(), [](const auto &e) { return e.error.empty(); }));
                struct Step {
                    const char *title, *blurb, *action;
                };
                static const Step steps[3] = {
                    {"Get songs",
                     "Switch Hero plays Clone Hero song folders. Download charts here from Chorus Encore, or copy folders to switch/switch-hero/songs on your SD card.",
                     "DOWNLOAD SONGS"},
                    {"Sync your TV",
                     "Every TV adds a little delay. Tap along to a click once, so notes land right when you hear them. It takes a minute.",
                     "CALIBRATE"},
                    {"Play",
                     "Hold the frets and strum as notes cross the line. Star phrases fill star power: tilt or press its button to double your points.",
                     "QUICKPLAY"},
                };
                const float cw = 340, gap = 30, x0 = 640 - (cw * 3 + gap * 2) / 2;
                for (int i = 0; i < 3; ++i) {
                    const bool on = i == welcomeRow;
                    const float x = x0 + float(i) * (cw + gap), y = on ? 186 : 200, h = 370;
                    card(x, y, cw, h, on ? ink::paperLight : ink::paper);
                    if (on)
                        rect(x + cw / 2 - 60, y - 12, 120, 26, alpha(ink::acid, .85f));
                    char head[16];
                    std::snprintf(head, sizeof head, "TRACK %02d", i + 1);
                    text(x + 28, y + 30, head, body(13, ink::faint));
                    auto t = marker(40, ink::marker, -2);
                    t.size = fitSize(tr(steps[i].title), t, cw - 56);
                    text(x + 28, y + 52 + (40 - t.size) / 2, tr(steps[i].title), t);
                    wrapText(x + 30, y + 118, cw - 60, tr(steps[i].blurb), 15, ink::pencil);
                    dashed(x + 24, x + cw - 24, y + h - 114);
                    // Where the player stands on this step.
                    std::string status;
                    SDL_Color statusInk = ink::pencil;
                    if (i == 0) {
                        status = tr("you have {} songs", playable);
                        statusInk = playable >= career::minimumSongs ? SDL_Color{48, 120, 80, 255} : ink::blood;
                    } else if (i == 1) {
                        status = settings.audioMs == 0 ? std::string(tr("not calibrated yet"))
                                                       : tr("audio offset: {} ms", int(settings.audioMs));
                        statusInk = settings.audioMs == 0 ? ink::blood : SDL_Color{48, 120, 80, 255};
                    } else
                        status = tr("redo any step in Options");
                    auto st = marker(19, statusInk, -1);
                    st.maxWidth = cw - 60;
                    text(x + 30, y + h - 102, status, st);
                    if (i == 0)
                        text(x + 30, y + h - 72, tr("the career needs {}", career::minimumSongs), body(13, ink::faint));
                    if (on) {
                        auto a = stencil(15, ink::marker);
                        a.outlineWidth = 0, a.align = Align::Right;
                        highlight(x + 14, y + h - 40, cw - 28, 30, alpha(ink::acid, .85f));
                        text(x + cw - 30, y + h - 34, std::string("A  ") + tr(steps[i].action), a);
                    }
                }
                if (!message.empty())
                    text(92, 620, message, marker(22, messageInk(), -1));
                hints({{glyphAccept, tr("SELECT")}, {"<>", tr("CHOOSE")}, {glyphBack, tr("SKIP")}}, 58, 680);
            } else if (screen == Screen::Main) {
                wall(ui, ink::crt);
                const SDL_Color yellow = ink::acid;
                if (!playMenu) {
                    auto title = stencil(84, ink::paper);
                    text(90, 44, "SWITCH", title);
                    text(90, 122, "HERO", title);
                    auto tag = marker(28, yellow, -6);
                    text(384, 150, tr("burned mixtape vol. 1"), tag);
                } else if (multiMenu) {
                    text(90, 44, tr("MULTIPLAYER"), stencil(72, ink::paper));
                    text(96, 134, tr("same couch, same song"), marker(26, yellow, -4));
                    auto brand = stencil(20, ink::faint);
                    brand.align = Align::Right, brand.outlineWidth = 0;
                    text(1190, 60, "SWITCH HERO", brand);
                } else {
                    text(90, 44, tr("PLAY"), stencil(84, ink::paper));
                    text(330, 80, tr("pick your gig"), marker(28, yellow, -6));
                    auto brand = stencil(20, ink::faint);
                    brand.align = Align::Right, brand.outlineWidth = 0;
                    text(1190, 60, "SWITCH HERO", brand);
                }
                const std::vector<std::string> topItems = {tr("PLAY"), tr("PRACTICE"), tr("DOWNLOAD SONGS"), tr("OPTIONS"), tr("QUIT")};
                const std::vector<std::string> playItems = {tr("CAREER"), tr("BAND CAREER"), tr("QUICKPLAY"), tr("MULTIPLAYER"), tr("BATTLE")};
                const bool handheld = !platform::docked();
                std::vector<bool> playLive = {true, !handheld, true, !handheld, true};
                const std::vector<std::string> multiItems = {tr("VERSUS"), tr("KNOCKOUT"), tr("DUEL")};
                if (multiMenu)
                    menu(334, 318, 56, multiItems, multiRow, ui, 440, 32, {!handheld, !handheld, !handheld}, "SIDE C",
                         tr("multiplayer"));
                else if (playMenu)
                    menu(334, 318, 56, playItems, playRow, ui, 440, 32, playLive, "SIDE B", tr("game modes"));
                else
                    menu(334, 318, 56, topItems, topRow, ui, 440, 32, {}, "SIDE A", tr("main menu"));
                static const char *const playBlurbs[] = {"from the garage to the stadium",
                                                         "two to four players, one band, all the way to the Inferno",
                                                         "pick a song from your library",
                                                         "two to four players, split screen",
                                                         "rematch the rivals, or battle each other"};
                static const char *const topBlurbs[] = {"career, band, quickplay, multiplayer and battle",
                                                        "loop a section until you nail it", "grab charts from chorus encore",
                                                        "controls, calibration and gameplay", "back to the homebrew menu"};
                if (multiMenu) {
                    // The selected way to play, on the same taped-down note.
                    static const char *const who[] = {"2-4 PLAYERS", "2-4 PLAYERS", "2 PLAYERS"};
                    static const char *const blurbs[] = {
                        "friendly: nobody gets kicked out, the best score wins",
                        "fail out and you're done: the last one standing wins",
                        "one on one: collect attacks and knock your rival out"};
                    static const char *const rules[3][3] = {{"no knockouts", "highest score wins", "star power doubles points"},
                                                            {"empty meter = out", "last one standing", "no rescues"},
                                                            {"attacks instead of star power", "attacks drain the rival's meter", "knockout wins on the spot"}};
                    const float nx = 700, ny = 196, nw = 490, nh = 300;
                    card(nx, ny, nw, nh, ink::paperLight);
                    rect(nx + 180, ny - 14, 130, 28, alpha(yellow, .8f));
                    char head[48];
                    std::snprintf(head, sizeof head, "TRACK %02d  /  %s", multiRow + 1, tr(who[multiRow]));
                    text(nx + 36, ny + 34, head, body(14, ink::faint));
                    auto big = marker(54, ink::marker);
                    big.maxWidth = nw - 72;
                    text(nx + 36, ny + 58, multiItems[size_t(multiRow)], big);
                    wrapText(nx + 38, ny + 136, nw - 76, tr(blurbs[multiRow]), 18, ink::pencil);
                    for (int k = 0; k < 3; ++k) {
                        const float ry = ny + 214 + float(k) * 26;
                        disc(nx + 44, ry + 8, 4, 4, ink::blood, ink::blood, 10);
                        text(nx + 58, ry, tr(rules[multiRow][k]), body(15, ink::marker));
                    }
                    if (multiRow == 2)
                        sticker(nx + nw - 54, ny + 62, 36, 10, ink::blood, tr("NEW"));
                    if (handheld)
                        sticker(nx + nw - 50, ny + nh - 40, 34, -10, ink::blood, tr("DOCK"));
                } else if (playMenu) {
                    // The selected mode on a taped-down note.
                    static const char *const players[] = {"1 PLAYER", "2-4 PLAYERS", "1 PLAYER", "2-4 PLAYERS", "SOLO OR 2-4"};
                    const float nx = 700, ny = 210, nw = 490, nh = 250;
                    card(nx, ny, nw, nh, ink::paperLight);
                    rect(nx + 180, ny - 14, 130, 28, alpha(yellow, .8f));
                    char head[48];
                    std::snprintf(head, sizeof head, "TRACK %02d  /  %s", playRow + 1, tr(players[playRow]));
                    text(nx + 36, ny + 34, head, body(14, ink::faint));
                    auto big = marker(54, ink::marker);
                    big.maxWidth = nw - 72;
                    text(nx + 36, ny + 58, playItems[size_t(playRow)], big);
                    wrapText(nx + 38, ny + 140, nw - 76, tr(playBlurbs[playRow]), 19, ink::pencil);
                    if (!playLive[size_t(playRow)])
                        sticker(nx + nw - 50, ny + nh - 40, 34, -10, ink::blood, tr("DOCK"));
                    const int playable = int(std::count_if(entries.begin(), entries.end(),
                                                           [](const auto &e) { return e.error.empty(); }));
                    if (playRow <= 1 && playable < career::minimumSongs)
                        text(nx + 38, ny + nh - 46, tr("needs {} songs, you have {}", career::minimumSongs, playable),
                             marker(22, ink::blood, -1));
                } else {
                    // A cassette with the library on its label.
                    const float cx = 690, cy = 180, cw = 500, ch = 310;
                    rect(cx + 8, cy + 16, cw, ch, {0, 0, 0, 120});
                    rect(cx, cy, cw, ch, {43, 39, 35, 255});
                    rect(cx, cy, cw, 2, {61, 56, 50, 255});
                    rect(cx, cy + ch - 2, cw, 2, {20, 18, 16, 255});
                    card(cx + 22, cy + 22, cw - 44, 196, ink::paper);
                    rect(cx + 42, cy + 38, cw - 84, 10, yellow);
                    text(cx + 44, cy + 56, tr("My Library"), marker(30, ink::marker));
                    auto sideA = stencil(22, ink::marker);
                    sideA.align = Align::Right, sideA.outlineWidth = 0;
                    text(cx + cw - 44, cy + 60, "A", sideA);
                    // Tape window and two turning reels.
                    const float wy = cy + 130, wx = cx + 92, ww = cw - 184;
                    rect(wx, wy, ww, 76, ink::ground);
                    rect(wx + 90, wy + 24, ww - 180, 28, {74, 59, 44, 255});
                    for (int r = 0; r < 2; ++r) {
                        const float rx = r ? wx + ww - 46 : wx + 46, ry = wy + 38;
                        disc(rx, ry, 27, 27, ink::paper, ink::paper, 32);
                        disc(rx, ry, 19, 19, ink::ground, ink::ground, 32);
                        for (int k = 0; k < 6; ++k) {
                            const float ang = float(ui) * 1.6f + k * 1.0471976f;
                            thickLine(rx, ry, rx + std::cos(ang) * 22, ry + std::sin(ang) * 22, 3, ink::paper);
                        }
                        disc(rx, ry, 7, 7, ink::paper, ink::paper, 16);
                    }
                    auto count = stencil(34, ink::paper);
                    count.align = Align::Center, count.outlineWidth = 0, count.tracking = 3;
                    text(cx + cw / 2, cy + 240, tr(entries.size() == 1 ? "{} SONG" : "{} SONGS", entries.size()), count);
                }
                {
                    auto blurb = body(17, ink::dim);
                    const bool dockWarn = (playMenu && !playLive[size_t(playRow)]) || (multiMenu && handheld);
                    if (dockWarn || !playMenu)
                        text(92, 610, dockWarn ? tr("dock the console to play multiplayer") : tr(topBlurbs[topRow]), blurb);
                }
                if (!message.empty())
                    text(92, 640, message, marker(22, messageInk(), -1));
                hints({{glyphAccept, tr("SELECT")}, {glyphBack, tr(playMenu ? "BACK" : "QUIT")}});
                if (!playMenu && !multiMenu) {
                    // The author's signature, scrawled in the corner of the mixtape,
                    // and the credit for this look under it.
                    auto sign = marker(32, ink::paper, -4);
                    sign.align = Align::Right, sign.glow = alpha(ink::blood, .7f), sign.glowSpread = 1.2f;
                    text(1190, 560, "Rafael Bonaldi", sign);
                    auto design = marker(21, yellow, -4);
                    design.align = Align::Right;
                    text(1186, 604, "Mixtape Edition by Alcalius", design);
                }
                auto version = body(15, ink::faint);
                version.align = Align::Right;
                text(1236, 684, "v" SWITCH_HERO_VERSION, version);
            } else if (screen == Screen::Sections && song) {
                wall(ui, ink::crt);
                text(58, 24, tr("PRACTICE"), stencil(60, ink::chrome, {116, 122, 138, 255}));
                {
                    const auto &track = song->tracks[trackIndex];
                    auto sub = marker(26, {189, 179, 160, 255}, -2);
                    sub.maxWidth = 760;
                    text(72, 104,
                         plainTitle(song->name) + "  /  " + tr(track.instrument) + " " + tr(difficultyName(track.difficulty)),
                         sub);
                }
                photo(albumArt, 250, 380, 250, -7 + hash01(uint32_t(selected) * 977) * 5);
                burnedCd(372, 350, 142, ui);
                plate(600, 150, 620, 480);
                text(630, 170, tr(practiceStep == 0 ? "Pick where the loop starts." : "Pick where the loop ends."),
                     body(18, ink::dim));
                const size_t n = practiceList.size();
                const int rows = 7;
                const int first = std::clamp(int(sectionRow) - rows / 2, 0, std::max(0, int(n) - rows));
                for (int i = 0; i < rows && first + i < int(n); ++i) {
                    const size_t k = size_t(first + i);
                    const float y = 214 + i * 50;
                    const bool on = k == sectionRow;
                    // While choosing the end, the loop so far is lit.
                    const bool inLoop = practiceStep == 1 && k >= practiceFirst && k <= sectionRow;
                    if (inLoop)
                        rect(620, y - 8, 580, 46, alpha(ink::acid, .12f));
                    if (on) // the highlighter, as on every other list
                        highlight(616, y - 8, 588, 46, alpha(ink::acid, .92f));
                    disc(640, y + 14, 6, 6, on ? ink::marker : inLoop ? ink::acid : SDL_Color{56, 51, 45, 255},
                         on ? ink::marker : inLoop ? mix(ink::acid, SDL_Color{0, 0, 0, 255}, .45f) : SDL_Color{32, 29, 26, 255});
                    auto name = body(22, on ? ink::marker : SDL_Color{214, 205, 186, 255});
                    name.maxWidth = 400;
                    text(664, y, sectionName(practiceList[k].name), name);
                    auto at = body(16, on ? ink::marker : ink::dim);
                    at.align = Align::Right;
                    text(1190, y + 4, timeText(practiceList[k].time), at);
                    if (practiceStep == 1 && k == practiceFirst) {
                        auto tag = marker(18, ink::acid, -2);
                        tag.align = Align::Right;
                        text(1130, y + 2, tr("start"), tag);
                    }
                }
                if (first > 0)
                    text(900, 186, "^", marker(24, ink::faint));
                if (first + rows < int(n))
                    text(900, 560, "v", marker(24, ink::faint));
                if (practiceStep == 1 && n) {
                    const double to = sectionRow + 1 < n ? practiceList[sectionRow + 1].time : song->duration;
                    text(630, 594, tr("loop length {}", timeText(to - practiceList[practiceFirst].time)),
                         body(18, ink::dim));
                }
                if (!message.empty())
                    text(600, 640, message, marker(22, messageInk(), -1));
                hints({{glyphAccept, tr(practiceStep == 0 ? "START HERE" : "END HERE")}, {glyphBack, tr("BACK")}});
            } else if (screen == Screen::Select && song) {
                wall(ui, ink::crt);
                const bool askingPart = selectStep == 0;
                text(58, 24, tr(askingPart ? "SELECT INSTRUMENT" : "SELECT DIFFICULTY"), stencil(60, ink::chrome, {116, 122, 138, 255}));
                {
                    auto sub = marker(26, {189, 179, 160, 255}, -2);
                    sub.maxWidth = 760;
                    text(72, 104, plainTitle(song->name) + (askingPart || parts.size() < 2 ? "" : "  /  " + tr(selectedPart())),
                         sub);
                }
                photo(albumArt, 250, 380, 250, -7 + hash01(uint32_t(selected) * 977) * 5);
                burnedCd(372, 350, 142, ui);
                {
                    auto name = marker(28, {226, 228, 236, 255}, -2);
                    name.align = Align::Center, name.maxWidth = 460;
                    text(300, 540, plainTitle(song->name), name);
                    auto by = body(19, ink::dim);
                    by.align = Align::Center, by.maxWidth = 460;
                    text(300, 584, song->artist, by);
                }
                plate(600, 150, 620, 480);
                // One row per choice: the selected one is a strip of tape with the
                // name in Sharpie, the rest stamped on the plate.
                auto row = [&](float cy, bool on, bool live, const std::string &label, int i) {
                    const float angle = (hash01(uint32_t(i) * 131 + 7) - .5f) * 2.5f;
                    if (on) {
                        glow(910, cy, 700, 120, alpha(ink::acid, .22f));
                        tape(910, cy, 580, 78, angle);
                        text(660, cy - 26, label, marker(38, ink::marker, angle));
                        text(616 + 3 * std::sin(float(ui) * 6), cy - 30, ">", marker(44, ink::acid, angle));
                    } else
                        text(664, cy - 20, label, stencil(32, live ? ink::chrome : SDL_Color{84, 77, 68, 255}));
                };
                const char *const *letters = difficultyLetters();
                if (askingPart) {
                    const float spacing = parts.size() > 4 ? 88 : 100;
                    for (int i = 0; i < int(parts.size()); ++i) {
                        const float cy = 214 + i * spacing;
                        const bool on = i == partRow;
                        row(cy, on, true, tr(parts[size_t(i)]), i);
                        for (int d = 0; d < 4; ++d) {
                            const bool has = findTrack(*song, parts[size_t(i)], d) >= 0;
                            const float lx = 1044 + d * 36;
                            disc(lx, cy, 14, 14, has ? SDL_Color{255, 196, 40, 255} : SDL_Color{50, 45, 40, 255},
                                 has ? SDL_Color{160, 96, 10, 255} : SDL_Color{32, 29, 26, 255}, 20);
                            auto l = body(15, has ? ink::marker : ink::faint);
                            l.align = Align::Center;
                            text(lx, cy - 9, letters[d], l);
                        }
                    }
                } else {
                    for (int d = 0; d < 4; ++d) {
                        const float cy = 222 + d * 108;
                        const int t = findTrack(*song, selectedPart(), d);
                        const bool on = d == diffRow, live = t >= 0;
                        row(cy, on, live, tr(difficultyName(d)), d);
                        for (int i = 0; i < 4; ++i)
                            star(1060 + i * 34, cy - (on ? 8 : 4), 13, float(i) * 7,
                                 !live ? SDL_Color{50, 45, 40, 255}
                                 : i <= d ? SDL_Color{255, 196, 40, 255} : SDL_Color{70, 64, 57, 255},
                                 {18, 18, 22, 255});
                        if (live)
                            if (const auto *best = scores.find(song->folder.filename().string(), selectedPart(), d))
                                bestLine(666, cy + 16, *best, on ? SDL_Color{50, 48, 56, 255} : ink::dim);
                        auto count = body(16, on ? SDL_Color{60, 58, 66, 255} : live ? ink::dim : ink::faint);
                        count.align = Align::Right;
                        text(1150, cy + 12, live ? tr("{} notes", song->tracks[size_t(t)].notes.size())
                                                 : std::string(tr("not charted")),
                             count);
                    }
                }
                if (settings.noFail) {
                    tape(1150, 150, 170, 46, 7);
                    auto nf = marker(24, ink::marker, 7);
                    nf.align = Align::Center;
                    text(1150, 134, tr("NO FAIL"), nf);
                }
                if (!message.empty())
                    text(600, 640, message, marker(22, messageInk(), -1));
                hints({{glyphAccept, tr(askingPart ? "SELECT" : "PLAY")},
                       {glyphBack, tr("BACK")},
                       {settings.wiiGuitar ? fretGlyph(3) : "X", tr(settings.noFail ? "NO FAIL: ON" : "NO FAIL: OFF")}});
                auto mode = body(16, ink::dim);
                mode.align = Align::Right;
                text(1222, 680, tr(settings.wiiGuitar ? "wii guitar mode" : settings.gamepad ? "press-to-hit mode" : "strum mode"),
                     mode);
            } else if (screen == Screen::Career || screen == Screen::Shop) {
                // The venue itself plays behind the menus.
                const size_t tiers = career.tiers.size();
                const size_t tierAt = tiers ? std::min(careerTier, tiers - 1) : 0;
                const auto &venueList = career::venues();
                stage::Cues cues;
                cues.time = ui, cues.beat = ui * 2.1, cues.multiplier = 3, cues.meter = .72;
                cues.venue = careerSetup >= 0 || !tiers ? 3 : career.tiers[tierAt].venue;
                if (careerSetup < 0 && tiers && screen == Screen::Career && career.tiers[tierAt].rival == duel::finalBoss)
                    cues.rival = duel::finalBoss, cues.rivalColor = duel::rivals()[size_t(duel::finalBoss)].color,
                    cues.bandDuel = true; // the boss waits on his stage with the band across from him
                const auto shopItems = shopList();
                cues.closeup = (charSetup && careerSetup >= 0) || pickSlot || screen == Screen::Shop;
#ifndef __SWITCH__
                if (std::getenv("SWITCH_HERO_CLOSEUP"))
                    cues.closeup = true; // desktop screenshots of the guitarist
#endif
                if (cues.closeup)
                    cues.venue = 7; // warm white light, so the colours read true
                dress(cues, screen == Screen::Shop && !shopItems.empty() ? shopItems[std::min(shopRow, shopItems.size() - 1)] : nullptr);
                if (pickSlot) {
                    // The highlighted tape's guitarist; the default one on a blank tape.
                    const auto &sl = slots[size_t(slotRow)];
                    cues.custom = sl.active, cues.avatar = sl.avatar;
                    const career::Item *g = career::findItem(sl.guitar), *j = career::findItem(sl.jacket);
                    cues.guitarColor = sl.active && g ? g->color : 0x1f9e99;
                    cues.jacketColor = sl.active && j ? j->color : 0x1a1a1c;
                    cues.venue = 7;
                }
                stage::draw(cues);
                if (cues.closeup) {
                    // Keep the guitarist bright on the right; dim behind the card.
                    rect(0, 0, 700, H, {0, 0, 0, 150});
                    for (int i = 0; i < 20; ++i)
                        rect(700 + i * 10, 0, 10, H, {0, 0, 0, Uint8(150 - i * 7)});
                } else
                    rect(0, 0, W, H, {0, 0, 0, 110});
                auto gold = SDL_Color{255, 196, 40, 255}, lockInk = SDL_Color{120, 111, 98, 255};
                auto wrap = [&](float x, float y, float width, const std::string &textIn, float size, SDL_Color ink) {
                    std::istringstream words(textIn);
                    std::string line, w;
                    float yy = y;
                    while (words >> w) {
                        const std::string tryLine = line.empty() ? w : line + " " + w;
                        if (!line.empty() && measure(tryLine, Face::Body, size) > width) {
                            text(x, yy, line, body(size, ink));
                            yy += size * 1.3f, line = w;
                        } else
                            line = tryLine;
                    }
                    if (!line.empty())
                        text(x, yy, line, body(size, ink));
                };
                auto cashLine = [&]() {
                    auto c = marker(38, ink::mint, -2);
                    c.align = Align::Right;
                    text(1220, 24, "$ " + grouped(career.cash), c);
                };
                static const char *const diffNames[4] = {"EASY", "MEDIUM", "HARD", "EXPERT"};
                if (pickSlot) {
                    // Three tapes to pick from, like save files.
                    text(60, 28, tr(bandCareer ? "BAND CAREER" : "CAREER"), stencil(64, ink::paper));
                    text(60 + measure(tr(bandCareer ? "BAND CAREER" : "CAREER"), Face::Stencil, 64) + 24, 58,
                         tr("pick your tape"), marker(26, ink::acid, -5));
                    static const char *const diffWords[4] = {"Easy", "Medium", "Hard", "Expert"};
                    for (int i = 0; i < 3; ++i) {
                        const auto &sl = slots[size_t(i)];
                        const bool on = i == slotRow;
                        const float x = 64 + (on ? 14 : 0), y = 140 + i * 158.f, w = 620, h = 140;
                        if (!sl.active) {
                            for (float d = x; d < x + w; d += 14)
                                rect(d, y, 8, 2, on ? ink::acid : ink::faint), rect(d, y + h - 2, 8, 2, on ? ink::acid : ink::faint);
                            for (float d = y; d < y + h; d += 14)
                                rect(x, d, 2, 8, on ? ink::acid : ink::faint), rect(x + w - 2, d, 2, 8, on ? ink::acid : ink::faint);
                            auto t = stencil(22, ink::faint);
                            t.outlineWidth = 0;
                            text(x + 30, y + 56, tr("TAPE {}", i + 1), t);
                            text(x + 160, y + 50, tr("+ blank tape: new career"), marker(28, on ? ink::paper : ink::dim));
                            continue;
                        }
                        if (on)
                            rect(x - 4, y - 4, w + 8, h + 8, ink::acid);
                        card(x, y, w, h, on ? ink::paper : SDL_Color{226, 216, 196, 255});
                        rect(x, y, 92, h, on ? ink::marker : ink::pencil);
                        {
                            auto lab = body(12, ink::dim);
                            lab.align = Align::Center, lab.tracking = 2;
                            text(x + 46, y + 40, tr("TAPE"), lab);
                            auto num = stencil(40, on ? ink::acid : ink::paper);
                            num.align = Align::Center, num.outlineWidth = 0;
                            text(x + 46, y + 58, std::to_string(i + 1), num);
                        }
                        auto bn = marker(30, ink::marker);
                        bn.maxWidth = 300;
                        text(x + 114, y + 12, sl.band, bn);
                        if (on && eraseArmed) {
                            auto warn = marker(21, ink::blood, -2);
                            warn.align = Align::Right;
                            text(x + w - 20, y + 14, tr("press X again to erase"), warn);
                        } else {
                            auto d = body(14, SDL_Color{94, 87, 77, 255});
                            d.align = Align::Right;
                            text(x + w - 22, y + 22, tr(diffWords[std::clamp(sl.difficulty, 0, 3)]), d);
                        }
                        int maxStars = 0, rivals = 0;
                        size_t reached = 0;
                        for (size_t t = 0; t < sl.tiers.size(); ++t) {
                            maxStars += 5 * int(sl.tiers[t].songs.size());
                            rivals += sl.tiers[t].rival >= 0;
                            if (sl.tierOpen(scores, t))
                                reached = t;
                        }
                        const float ly = y + 66;
                        star(x + 122, ly + 9, 8, 0, SDL_Color{201, 150, 20, 255}, {0, 0, 0, 0});
                        const std::string st = std::to_string(sl.totalStars(scores)) + " / " + std::to_string(maxStars);
                        text(x + 136, ly, st, body(16, ink::marker));
                        float lx = x + 150 + measure(st, Face::Body, 16) + 22;
                        const std::string cash = "$ " + grouped(sl.cash);
                        text(lx, ly, cash, body(16, SDL_Color{47, 122, 82, 255}));
                        lx += measure(cash, Face::Body, 16) + 26;
                        text(lx, ly, tr("rivals {} / {}", int(sl.beaten.size()), rivals), body(16, SDL_Color{94, 87, 77, 255}));
                        // The road so far, and where the band stands on it.
                        const size_t n = sl.tiers.size();
                        const float px = x + 120, py = y + 112, step = n > 1 ? 210.f / float(n - 1) : 0;
                        for (size_t t = 0; t < n; ++t) {
                            const float cx = px + float(t) * step;
                            if (t + 1 < n)
                                rect(cx, py - 1, step, 2, t < reached ? ink::marker : ink::rule);
                            if (t == reached)
                                disc(cx, py, 7, 7, ink::marker, ink::marker, 16), disc(cx, py, 4, 4, ink::paper, ink::paper, 16);
                            else
                                disc(cx, py, 5, 5, t < reached ? ink::marker : ink::rule, t < reached ? ink::marker : ink::rule, 12);
                        }
                        if (n) {
                            auto vn = body(14, ink::pencil);
                            vn.maxWidth = 240;
                            text(px + 226, py - 9, tr(career::venues()[size_t(sl.tiers[reached].venue)].name), vn);
                        }
                    }
                    const auto &sel = slots[size_t(slotRow)];
                    if (sel.active) {
                        plate(770, 470, 430, 150);
                        text(794, 486, sel.band, marker(24, ink::paper));
                        const int mins = int(sel.secondsPlayed / 60);
                        const std::pair<std::string, std::string> rows[3] = {
                            {tr("best streak"), std::to_string(sel.bestStreak)},
                            {tr("full combos"), std::to_string(sel.fullCombos)},
                            {tr("played"), mins >= 60 ? tr("{} h {} min", mins / 60, mins % 60) : tr("{} min", mins)}};
                        for (int r = 0; r < 3; ++r) {
                            text(794, 528 + r * 28, rows[r].first, body(15, ink::dim));
                            auto v = body(15, ink::paper);
                            v.align = Align::Right;
                            text(1176, 528 + r * 28, rows[r].second, v);
                        }
                    }
                    hints({{glyphAccept, tr("PLAY")}, {"X", tr("ERASE TAPE")}, {glyphBack, tr("BACK")}});
                } else if (careerSetup >= 0 && charSetup) {
                    // Step one of a new career: make the guitarist, previewed live on stage.
                    text(60, 28, tr("NEW CAREER"), stencil(64, ink::paper));
                    text(560, 58, tr("who's holding the guitar?"), marker(24, ink::acid, -5));
                    text(64, 108, tr("step 1 of 2: your guitarist, then the difficulty"), body(16, ink::dim));
                    const float cx = 64, cy = 150, cw = 590;
                    const float rowH = 56;
                    card(cx, cy, cw, 52 + rowH * 6);
                    {
                        auto hs = stencil(16, ink::marker);
                        hs.outlineWidth = 0;
                        text(cx + 24, cy + 16, tr("YOUR GUITARIST"), hs);
                        auto bn = body(13, SDL_Color{111, 103, 91, 255});
                        bn.align = Align::Right;
                        text(cx + cw - 24, cy + 19, careerBand, bn);
                        rect(cx + 22, cy + 42, cw - 44, 2, ink::marker);
                    }
                    auto swatch = [&](float x, float y, unsigned hex, bool on) {
                        const SDL_Color c = {Uint8(hex >> 16), Uint8(hex >> 8), Uint8(hex), 255};
                        if (on)
                            disc(x, y, 17, 17, ink::marker, ink::marker, 24), disc(x, y, 15, 15, ink::paper, ink::paper, 24);
                        disc(x, y, 13, 13, ink::rule, ink::rule, 24);
                        disc(x, y, 12, 12, c, c, 24);
                    };
                    static const char *const labels[6] = {"Body", "Skin", "Hair", "Hair color", "First guitar", "Next: difficulty"};
                    for (int i = 0; i < 6; ++i) {
                        const float y = cy + 50 + rowH * i;
                        const bool on = i == charRow;
                        if (on)
                            highlight(cx + 12, y, cw - 24, rowH - 4);
                        else if (i < 5 && i + 1 != charRow)
                            dashed(cx + 24, cx + cw - 24, y + rowH - 2);
                        char num[4];
                        std::snprintf(num, sizeof num, "%02d", i + 1);
                        text(cx + 28, y + 17, num, body(14, ink::marker));
                        if (i == 5) {
                            text(cx + 70, y + 8, tr(labels[i]), marker(on ? 28 : 25, on ? ink::marker : ink::pencil));
                            auto arrow = body(18, ink::marker);
                            arrow.align = Align::Right;
                            text(cx + cw - 30, y + 15, ">", arrow);
                            continue;
                        }
                        text(cx + 70, y + 15, tr(labels[i]), body(19, on ? ink::marker : ink::pencil));
                        const float right = cx + cw - 34;
                        auto value = [&](const std::string &v) {
                            auto st = marker(on ? 26 : 23, on ? ink::marker : ink::pencil);
                            st.align = Align::Right;
                            text(right - 24, y + 9, v, st);
                            auto ar = body(16, on ? ink::marker : ink::rule);
                            ar.align = Align::Center;
                            text(right - 32 - measure(v, Face::Marker, on ? 26 : 23), y + 15, "<", ar);
                            text(right, y + 15, ">", ar);
                        };
                        if (i == 0)
                            value(tr(avatar::bodyNames[charDraft.body]));
                        else if (i == 2)
                            value(tr(avatar::hairNames[avatar::hairChoice(charDraft.hair)]));
                        else if (i == 4)
                            value(tr(avatar::starters[charStarter].name));
                        else if (i == 1)
                            for (int k = 0; k < avatar::Skins; ++k)
                                swatch(right - 10 - (avatar::Skins - 1 - k) * 38, y + 26, avatar::skinTones[k], k == charDraft.skin);
                        else
                            for (int k = 0; k < avatar::HairColors; ++k)
                                swatch(right - 10 - (avatar::HairColors - 1 - k) * 38, y + 26, avatar::hairTones[k],
                                       k == charDraft.hairColor);
                    }
                    text(cx + 4, cy + 52 + rowH * 6 + 18,
                         tr("first guitars: Teal Offset, Sunburst Single-Cut, Black Double-Cut"), body(15, ink::faint));
                    auto live = marker(22, ink::paper, -3);
                    live.align = Align::Center;
                    text(930, 620, tr("live on stage"), live);
                    hints({{glyphAccept, tr("NEXT")}, {"<>", tr("CHANGE")}, {glyphBack, tr("BACK")}});
                } else if (careerSetup >= 0) {
                    auto head = stencil(64, ink::chrome, {116, 122, 138, 255});
                    head.glow = alpha(ink::crt, .5f);
                    text(60, 28, tr(bandCareer ? "NEW BAND CAREER" : "NEW CAREER"), head);
                    text(64, 118, tr("your band"), marker(26, {189, 179, 160, 255}, -2));
                    auto name = stencil(52, ink::acid);
                    name.maxWidth = 1100;
                    text(64, 150, careerBand, name);
                    menu(330, 330, 66, {tr("EASY"), tr("MEDIUM"), tr("HARD"), tr("EXPERT")}, careerSetup, ui, 420, 32);
                    static const char *const why[4] = {"a gentle start, forgiving crowds", "a real warm-up",
                                                       "the real deal", "every note, no mercy"};
                    auto b = body(18, ink::dim);
                    b.align = Align::Center;
                    text(330, 600, tr(why[careerSetup]), b);
                    // What each step of difficulty adds past the stadium.
                    static const char *const road[4] = {"8 venues and 3 rivals",
                                                        "+ the Harbour Barge and its boss, Capitã Maré",
                                                        "+ the Glacier Festival and its boss, Grizzlo",
                                                        "+ the Orbital Arena, Zorg Nebula, and Lived in the Inferno"};
                    auto rd = body(17, careerSetup ? SDL_Color{255, 196, 40, 255} : ink::dim);
                    rd.align = Align::Center, rd.maxWidth = 600;
                    text(330, 626, tr(road[careerSetup]), rd);
                    plate(700, 300, 520, 250);
                    text(730, 322, tr("HOW IT WORKS"), stencil(28));
                    wrap(730, 368, 460,
                         bandCareer ? tr("Two to four players, each on their own part. The band shares one meter and "
                                         "earns the average of everyone's stars, so nobody gets carried. After the "
                                         "stadium, the Inferno: Lived, the final boss.")
                                    : tr("From a garage to a stadium, and one more venue with its own boss for each step of "
                                         "difficulty. Clear three songs to unlock the encore, play the encore to unlock the "
                                         "next venue. On Expert, Lived waits in the Inferno."),
                         18, ink::white);
                    if (career.active)
                        text(730, 500, tr("Starting over keeps your cash and the shop"), body(16, ink::acid));
                    if (!message.empty()) {
                        auto m = marker(21, messageInk(), -1);
                        m.maxWidth = 1150;
                        text(64, 646, message, m);
                    }
                    std::vector<std::pair<std::string, std::string>> h = {{glyphAccept, tr("START")},
                                                                          {glyphAlt, tr("ANOTHER NAME")}};
#ifdef __SWITCH__
                    h.push_back({"X", tr("TYPE A NAME")});
#endif
                    h.push_back({glyphBack, tr("BACK")});
                    hints(h);
                } else if (screen == Screen::Career) {
                    auto bandStyle = stencil(52, ink::paper);
                    bandStyle.maxWidth = 760;
                    text(60, 26, career.band, bandStyle);
                    text(64, 90, std::string(tr(bandCareer ? "BAND CAREER" : "CAREER")) + "  /  " + tr(diffNames[career.difficulty]),
                         marker(24, ink::acid, -2));
                    cashLine();
                    {
                        int maxStars = 0;
                        for (const auto &t : career.tiers)
                            maxStars += 5 * int(t.songs.size());
                        auto st = body(20, ink::dim);
                        st.align = Align::Right;
                        const std::string line = tr("{} / {} stars", career.totalStars(scores), maxStars);
                        star(1220 - measure(line, Face::Body, 20) - 18, 98, 10, 0, ink::acid, {0, 0, 0, 0});
                        text(1220, 86, line, st);
                    }
                    const SDL_Color starOn = {201, 150, 20, 255}, starOff = {206, 196, 174, 255};
                    const SDL_Color green = {47, 122, 82, 255};
                    if (tiers) {
                        const auto &tier = career.tiers[tierAt];
                        const auto &venue = venueList[size_t(tier.venue)];
                        const bool open = career.tierOpen(scores, tierAt);
                        // The venue on a note taped to the wall.
                        const float vx = 56, vy = 150, vw = 490, vh = 296;
                        card(vx, vy, vw, vh, ink::paperLight);
                        rect(vx + 180, vy - 14, 130, 28, alpha(ink::acid, .8f));
                        text(vx + 30, vy + 28, tr("VENUE {} OF {}", tierAt + 1, tiers), body(15, SDL_Color{111, 103, 91, 255}));
                        auto vn = stencil(36, open ? ink::marker : lockInk);
                        vn.maxWidth = vw - 60, vn.outlineWidth = 0;
                        text(vx + 30, vy + 54, tr(venue.name), vn);
                        wrapText(vx + 32, vy + 112, vw - 64, tr(venue.blurb), 17, open ? ink::pencil : lockInk);
                        dashed(vx + 30, vx + vw - 30, vy + 220);
                        text(vx + 32, vy + 238, tr("capacity {}", grouped(venue.capacity)), body(17, ink::pencil));
                        {
                            auto here = body(17, ink::pencil);
                            here.align = Align::Right;
                            const std::string line = tr("{} / {} stars here", career.tierStars(scores, tierAt), 5 * int(tier.songs.size()));
                            text(vx + vw - 30, vy + 238, line, here);
                            star(vx + vw - 44 - measure(line, Face::Body, 17), vy + 250, 9, 0, starOn, {0, 0, 0, 0});
                        }
                        if (!open)
                            tag(vx + vw - 80, vy + 44, tr("LOCKED"), ink::blood, 8);
                        // The road from the garage to the stadium, one stop per venue.
                        const float lx = 76, lw = 450, ly = 496;
                        const float step = tiers > 1 ? lw / float(tiers - 1) : 0;
                        for (size_t t = 0; t < tiers; ++t) {
                            const float x = lx + float(t) * step;
                            const bool tOpen = career.tierOpen(scores, t);
                            const auto &tt = career.tiers[t];
                            const bool done = tOpen && (tt.songs.empty() ? career.beaten.count(tt.rival) > 0
                                                                         : career.cleared(scores, tt.songs.back()));
                            if (t + 1 < tiers) {
                                if (career.tierOpen(scores, t + 1))
                                    rect(x, ly - 1.5f, step, 3, ink::acid);
                                else
                                    for (float d = x + 10; d < x + step - 10; d += 12)
                                        rect(d, ly - 1.5f, 6, 3, ink::faint);
                            }
                            const bool here = t == tierAt;
                            const float r = here ? 14 : 9;
                            if (done || (tOpen && !here))
                                disc(x, ly, r, r, ink::acid, ink::acid, 24);
                            else if (here) {
                                disc(x, ly, r, r, ink::acid, ink::acid, 24);
                                disc(x, ly, r - 4, r - 4, ink::ground, ink::ground, 24);
                            } else {
                                disc(x, ly, r, r, ink::faint, ink::faint, 20);
                                disc(x, ly, r - 2, r - 2, ink::ground, ink::ground, 20);
                            }
                        }
                        text(lx - 8, ly + 18, tr("garage"), marker(19, ink::dim, -2));
                        {
                            auto end = marker(19, ink::dim, -2);
                            end.align = Align::Right;
                            text(lx + lw + 8, ly + 18, tr("stadium"), end);
                        }
                        auto pipHint = body(14, ink::faint);
                        pipHint.align = Align::Center;
                        text(lx + lw / 2, ly + 50, tr("left / right to change venue"), pipHint);
                        // The setlist on a J-card.
                        const size_t rows = tier.songs.size() + (tier.rival >= 0 ? 1 : 0);
                        const float sx = 590, sy = 140, sw = 636;
                        card(sx, sy, sw, 74.f + 64 * float(rows));
                        {
                            auto hs = stencil(18, ink::marker);
                            hs.outlineWidth = 0;
                            text(sx + 26, sy + 18, tr("SETLIST"), hs);
                            rect(sx + 24, sy + 46, sw - 48, 2, ink::marker);
                        }
                        const bool encoreOpen = career.encoreOpen(scores, tierAt);
                        for (size_t i = 0; i < tier.songs.size(); ++i) {
                            const auto &g = tier.songs[i];
                            const float y = sy + 56 + 64 * float(i);
                            const bool encore = i + 1 == tier.songs.size() && tier.songs.size() > 1;
                            const bool playable = open && (!encore || encoreOpen);
                            if (i == careerSong)
                                highlight(sx + 12, y, sw - 24, 58);
                            else if (i + 1 < rows && i + 1 != careerSong)
                                dashed(sx + 24, sx + sw - 24, y + 61);
                            char num[4];
                            std::snprintf(num, sizeof num, "%02zu", i + 1);
                            text(sx + 28, y + 20, num, body(14, playable ? ink::marker : ink::rule));
                            auto nm = marker(26, playable ? ink::marker : SDL_Color{150, 140, 122, 255});
                            nm.maxWidth = encore ? 300 : 380;
                            text(sx + 66, y + 2, g.name, nm);
                            auto ar = body(15, playable ? ink::pencil : SDL_Color{150, 140, 122, 255});
                            ar.maxWidth = 380;
                            text(sx + 66, y + 36, encore && !encoreOpen && open ? tr("clear 3 songs") : g.artist, ar);
                            if (encore)
                                tag(sx + 416, y + 29, tr("ENCORE"), encoreOpen ? ink::blood : lockInk);
                            const int st = career.stars(scores, g);
                            for (int k = 0; k < 5; ++k)
                                star(sx + 488 + k * 26, y + 29, 10, 0, k < st ? starOn : starOff, {0, 0, 0, 0});
                        }
                        if (tier.rival >= 0) {
                            const auto &rv = duel::rivals()[size_t(tier.rival)];
                            const SDL_Color rc = {Uint8(rv.color >> 16), Uint8(rv.color >> 8), Uint8(rv.color), 255};
                            const float y = sy + 56 + 64 * float(tier.songs.size());
                            const bool dOpen = career.duelOpen(scores, tierAt), beaten = career.beaten.count(tier.rival) > 0;
                            if (careerSong == tier.songs.size())
                                highlight(sx + 12, y, sw - 24, 58);
                            tag(sx + 52, y + 29, tr(rv.bandOnly ? "BOSS" : "DUEL"), dOpen ? mix(rc, {0, 0, 0, 255}, .25f) : lockInk);
                            auto nm = stencil(22, dOpen ? ink::marker : SDL_Color{150, 140, 122, 255});
                            nm.maxWidth = 340, nm.outlineWidth = 0;
                            text(sx + 92, y + 6, rv.name, nm);
                            auto ti = body(14, dOpen ? ink::pencil : SDL_Color{150, 140, 122, 255});
                            ti.maxWidth = 330;
                            text(sx + 92, y + 36, tr(rv.title), ti);
                            auto st = body(16, beaten ? green : dOpen ? ink::marker : SDL_Color{150, 140, 122, 255});
                            st.align = Align::Right;
                            text(sx + sw - 30, y + 20, beaten ? tr("BEATEN") : dOpen ? tr("+${} prize", grouped(career::Career::duelPrize(tier.rival)))
                                                                    : tier.songs.empty() ? tr("beat MK-77 first")
                                                                                         : tr("after the encore"),
                                 st);
                        }
                    }
                    int furthest = -1;
                    for (size_t t = 0; t < tiers; ++t)
                        if (career.tierOpen(scores, t))
                            furthest = int(t);
                    if (!bookOpen && !(career.active && furthest > career.storySeen))
                        hints({{glyphAccept, tr("PLAY")}, {glyphAlt, tr("SHOP")}, {"+", tr("BAND BOOK")}, {"X", tr("NEW CAREER")},
                               {glyphBack, tr("BACK")}});
                    if (career.active && furthest > career.storySeen && !bookOpen) {
                        // The promoter's note for the newest venue, taped over everything.
                        rect(0, 0, W, H, {0, 0, 0, 170});
                        const int venue = career.tiers[size_t(furthest)].venue;
                        const float nx = 330, ny = 170, nw = 620, nh = 330;
                        card(nx, ny, nw, nh, ink::paperLight);
                        rect(nx + 245, ny - 16, 130, 32, alpha(ink::acid, .85f));
                        text(nx + 40, ny + 38, std::string(tr(furthest == 0 ? "FIRST STOP" : "NEW VENUE")) + "  /  " +
                                                   tr("VENUE {} OF {}", furthest + 1, int(tiers)),
                             body(14, SDL_Color{111, 103, 91, 255}));
                        auto vn = stencil(36, ink::marker);
                        vn.outlineWidth = 0, vn.maxWidth = nw - 80;
                        text(nx + 40, ny + 62, tr(venueList[size_t(venue)].name), vn);
                        wrapText(nx + 42, ny + 128, nw - 84, tr(career::storyNote(venue)), 19, ink::pencil);
                        auto sig = marker(24, ink::marker, -3);
                        sig.align = Align::Right;
                        text(nx + nw - 40, ny + nh - 60, tr("- the promoter"), sig);
                        hints({{glyphAccept, tr("LET'S ROCK")}});
                    }
                    if (bookOpen) {
                        // The band book: stats, awards and the posters of every venue played.
                        wall(ui, ink::crt);
                        text(60, 26, tr("BAND BOOK"), stencil(56, ink::paper));
                        text(60 + measure(tr("BAND BOOK"), Face::Stencil, 56) + 22, 50, career.band, marker(26, ink::acid, -4));
                        // Stats.
                        card(56, 120, 340, 500);
                        {
                            auto hs = stencil(16, ink::marker);
                            hs.outlineWidth = 0;
                            text(80, 136, tr("STATS"), hs);
                            rect(78, 162, 296, 2, ink::marker);
                            int maxStars = 0, songs = 0, cleared = 0, rivals = 0;
                            for (const auto &t : career.tiers) {
                                maxStars += 5 * int(t.songs.size());
                                rivals += t.rival >= 0;
                                for (const auto &g : t.songs)
                                    ++songs, cleared += career.cleared(scores, g);
                            }
                            const int mins = int(career.secondsPlayed / 60);
                            const std::pair<std::string, std::string> rows[] = {
                                {tr("stars"), std::to_string(career.totalStars(scores)) + " / " + std::to_string(maxStars)},
                                {tr("songs cleared"), std::to_string(cleared) + " / " + std::to_string(songs)},
                                {tr("venues open"), std::to_string(furthest + 1) + " / " + std::to_string(tiers)},
                                {tr("rivals beaten"), std::to_string(career.beaten.size()) + " / " + std::to_string(rivals)},
                                {tr("best streak"), std::to_string(career.bestStreak)},
                                {tr("full combos"), std::to_string(career.fullCombos)},
                                {tr("cash"), "$ " + grouped(career.cash)},
                                {tr("played"), mins >= 60 ? tr("{} h {} min", mins / 60, mins % 60) : tr("{} min", mins)},
                            };
                            for (int r = 0; r < 8; ++r) {
                                const float y = 178 + r * 52.f;
                                text(80, y + 14, rows[r].first, body(16, ink::pencil));
                                auto v = marker(24, ink::marker);
                                v.align = Align::Right;
                                text(372, y + 6, rows[r].second, v);
                                if (r < 7)
                                    dashed(78, 374, y + 48);
                            }
                        }
                        // Awards.
                        card(416, 120, 420, 500);
                        {
                            auto hs = stencil(16, ink::marker);
                            hs.outlineWidth = 0;
                            text(440, 136, tr("AWARDS"), hs);
                            const auto &list = career::achievementList();
                            auto n = body(13, SDL_Color{111, 103, 91, 255});
                            n.align = Align::Right;
                            text(812, 140, std::to_string(career.achievements.size()) + " / " + std::to_string(list.size()), n);
                            rect(438, 162, 376, 2, ink::marker);
                            for (size_t i = 0; i < list.size(); ++i) {
                                const auto &a = list[i];
                                const bool got = career.achievements.count(a.id) > 0;
                                const float y = 172 + float(i) * 37;
                                if (got)
                                    star(452, y + 16, 9, 0, SDL_Color{201, 150, 20, 255}, {0, 0, 0, 0});
                                else
                                    disc(452, y + 16, 7, 7, ink::rule, ink::rule, 12), disc(452, y + 16, 5, 5, ink::paper, ink::paper, 12);
                                auto nm = got ? marker(19, ink::marker) : body(15, SDL_Color{150, 140, 122, 255});
                                nm.maxWidth = 230;
                                text(470, y + (got ? 2 : 6), tr(a.name), nm);
                                auto how = body(11, SDL_Color{111, 103, 91, 255});
                                how.maxWidth = 240;
                                text(470, y + 22, tr(a.how), how);
                                auto c = body(14, got ? SDL_Color{47, 122, 82, 255} : SDL_Color{150, 140, 122, 255});
                                c.align = Align::Right;
                                text(812, y + 9, "$ " + grouped(a.cash), c);
                            }
                        }
                        // Posters: one for every venue whose encore was played.
                        {
                            auto hs = stencil(16, ink::paper);
                            hs.outlineWidth = 0;
                            text(860, 136, tr("POSTERS"), hs);
                            static const unsigned tints[12] = {0x8a5a3a, 0xc8641e, 0x3f7a4a, 0xd0308c, 0x3a3a44, 0xe08a2a,
                                                               0x3d6bff, 0xd9a93a, 0xb3122e, 0x1ec8aa, 0x9adcff, 0x6a3cff};
                            for (size_t t = 0; t < std::min<size_t>(tiers, 12); ++t) {
                                const auto &tier = career.tiers[t];
                                const float px = 860 + float(t % 2) * 182, py = 168 + float(t / 2) * 74;
                                const bool won = tier.songs.empty() ? career.beaten.count(tier.rival) > 0
                                                                    : career.cleared(scores, tier.songs.back());
                                if (!won) {
                                    for (float d = px; d < px + 170; d += 12)
                                        rect(d, py, 6, 2, ink::faint), rect(d, py + 64, 6, 2, ink::faint);
                                    for (float d = py; d < py + 66; d += 12)
                                        rect(px, d, 2, 6, ink::faint), rect(px + 168, d, 2, 6, ink::faint);
                                    auto q = stencil(20, ink::faint);
                                    q.outlineWidth = 0, q.align = Align::Center;
                                    text(px + 85, py + 20, "?", q);
                                    continue;
                                }
                                const unsigned tint = tints[size_t(tier.venue) % 12];
                                const SDL_Color c = {Uint8(tint >> 16), Uint8(tint >> 8), Uint8(tint), 255};
                                rect(px + 4, py + 6, 170, 66, {0, 0, 0, 110});
                                rect(px, py, 170, 66, c);
                                rect(px + 6, py + 6, 158, 54, alpha(ink::ground, .35f));
                                auto vn = stencil(14, ink::paper);
                                vn.outlineWidth = 0, vn.maxWidth = 150;
                                text(px + 12, py + 10, tr(venueList[size_t(tier.venue)].name), vn);
                                auto live = marker(17, ink::acid, -3);
                                live.maxWidth = 150;
                                text(px + 12, py + 32, career.band + " " + tr("live"), live);
                            }
                        }
                        hints({{glyphBack, tr("CLOSE")}});
                    }
                } else {
                    text(60, 26, tr("SHOP"), stencil(60, ink::paper));
                    text(60 + measure(tr("SHOP"), Face::Stencil, 60) + 22, 52, tr("dress the part"), marker(24, ink::acid, -5));
                    cashLine();
                    const auto &sections = career::shopSections();
                    // Section tabs, L and R either side.
                    float tx = 64;
                    hintButton(tx, 116, "L", "");
                    tx += 40;
                    for (int i = 0; i < int(sections.size()); ++i) {
                        const bool on = i == shopSection;
                        const std::string name = tr(sections[size_t(i)].name);
                        const float w = measure(name, Face::Stencil, on ? 17 : 15) + 32, h = on ? 46 : 38;
                        rect(tx, 154 - h, w, h, on ? ink::paper : SDL_Color{43, 39, 35, 255});
                        auto st = stencil(on ? 17 : 15, on ? ink::marker : ink::dim);
                        st.outlineWidth = 0, st.align = Align::Center;
                        text(tx + w / 2, 154 - h / 2 - (on ? 11 : 10), name, st);
                        tx += w + 6;
                    }
                    hintButton(tx + 6, 116, "R", "");
                    // The list on a J-card, its categories along the top.
                    const float cx = 64, cy = 154, cw = 620;
                    const auto &cats = sections[size_t(shopSection)].categories;
                    const float rowH = 44;
                    // Long categories (highways, note colours) scroll eight rows at a time.
                    const size_t visible = 8;
                    const size_t rows = std::max<size_t>(1, std::min(visible, shopItems.size()));
                    const size_t firstRow = shopItems.size() <= visible ? 0
                                          : std::min(shopItems.size() - visible, shopRow > 3 ? shopRow - 3 : 0);
                    card(cx, cy, cw, 66 + rowH * float(rows) + 44);
                    {
                        float x = cx + 24;
                        if (cats.size() > 1)
                            text(x, cy + 16, "<", body(18, ink::marker)), x += 26;
                        for (int i = 0; i < int(cats.size()); ++i) {
                            const bool on = i == shopCat;
                            const std::string name = tr(cats[size_t(i)].name);
                            auto st = stencil(15, on ? ink::marker : ink::rule);
                            st.outlineWidth = 0;
                            text(x, cy + 18, name, st);
                            const float w = measure(name, Face::Stencil, 15);
                            if (on)
                                rect(x, cy + 40, w, 3, ink::acid);
                            x += w + 22;
                        }
                        if (cats.size() > 1)
                            text(x, cy + 16, ">", body(18, ink::marker));
                        rect(cx + 22, cy + 50, cw - 44, 2, ink::marker);
                    }
                    for (size_t i = firstRow; i < std::min(shopItems.size(), firstRow + visible); ++i) {
                        const auto &it = *shopItems[i];
                        const float y = cy + 58 + rowH * float(i - firstRow);
                        const bool on = i == shopRow;
                        const bool owned = career.owns(it.id), worn = shopWorn(it), open = owned || career.unlocked(scores, it);
                        if (on)
                            highlight(cx + 12, y, cw - 24, rowH - 2);
                        else if (i + 1 < std::min(shopItems.size(), firstRow + visible) && i + 1 != shopRow)
                            dashed(cx + 24, cx + cw - 24, y + rowH - 1);
                        // A swatch: the colour, or a dot for styles.
                        const SDL_Color sw = it.color ? SDL_Color{Uint8(it.color >> 16), Uint8(it.color >> 8), Uint8(it.color), 255}
                                                      : SDL_Color{58, 53, 46, 255};
                        if (it.kind == career::Item::Notes) {
                            // The five fret colours of the palette.
                            const auto &pal = look::palettes()[size_t(it.value)].lanes;
                            for (int l = 0; l < 5; ++l)
                                disc(cx + 30 + l * 7.f, y + 21, 5, 5, pal[size_t(l)], pal[size_t(l)], 10);
                        } else {
                            disc(cx + 42, y + 21, 12, 12, ink::rule, ink::rule, 20);
                            if (it.color || it.value)
                                disc(cx + 42, y + 21, 11, 11, sw, sw, 20);
                            else
                                disc(cx + 42, y + 21, 10, 10, ink::paper, ink::paper, 20);
                        }
                        auto nm = on ? marker(24, ink::marker) : body(18, ink::pencil);
                        nm.maxWidth = 360;
                        text(cx + 68, y + (on ? 6 : 11), tr(it.name), nm);
                        auto pr = body(15, worn ? SDL_Color{47, 122, 82, 255}
                                           : owned ? SDL_Color{94, 87, 77, 255}
                                           : career.cash >= it.price ? ink::marker : SDL_Color{150, 140, 122, 255});
                        pr.align = Align::Right;
                        std::string tagText = worn ? tr("EQUIPPED") : owned ? tr("OWNED") : "$ " + grouped(it.price);
                        if (!open) {
                            pr.top = pr.bottom = SDL_Color{150, 140, 122, 255};
                            tagText = it.rival >= 0 ? tr("beat {}", duel::rivals()[size_t(it.rival)].name)
                                                    : tr("{} stars", it.stars) + "  $ " + grouped(it.price);
                        } else if (!owned && it.stars)
                            tagText = "$ " + grouped(it.price);
                        text(cx + cw - 30, y + 13, tagText, pr);
                    }
                    {
                        int have = 0;
                        for (const auto &i : career::shop())
                            have += career.owns(i.id);
                        auto own = body(14, SDL_Color{111, 103, 91, 255});
                        text(cx + 24, cy + 66 + rowH * float(rows) + 14, tr("{} / {} owned", have, int(career::shop().size())), own);
                        if (shopItems.size() > visible) {
                            auto pos = body(14, SDL_Color{111, 103, 91, 255});
                            pos.align = Align::Right;
                            text(cx + cw - 24, cy + 66 + rowH * float(rows) + 14,
                                 std::to_string(shopRow + 1) + " / " + std::to_string(shopItems.size()), pos);
                        }
                    }
                    if (!shopItems.empty()) {
                        const auto &sel = *shopItems[std::min(shopRow, shopItems.size() - 1)];
                        if (sel.kind == career::Item::Board || sel.kind == career::Item::Notes) {
                            // Highways and note colours: the same live preview as Options > Customize.
                            rect(744, 150, 470, 438, {20, 18, 16, 240});
                            Settings theme = settings;
                            if (sel.kind == career::Item::Board)
                                theme.highway = sel.value;
                            else
                                look::setPalette(size_t(sel.value));
                            drawHighwayPreview(theme, 979, 168, 404, ui);
                            if (sel.kind == career::Item::Notes)
                                look::setPalette(size_t(settings.palette));
                        }
                        auto cap = marker(24, ink::paper, -2);
                        cap.align = Align::Center;
                        text(930, 600, tr(sel.name) + (career.owns(sel.id) ? std::string() : "   $ " + grouped(sel.price)), cap);
                        if (sel.kind == career::Item::Board || sel.kind == career::Item::Notes) {
                            auto pv = body(15, ink::dim);
                            pv.align = Align::Center;
                            text(930, 634, tr("equip it here or switch it in Options > Customize"), pv);
                        } else if (sel.kind == career::Item::Stage) {
                            auto pv = body(15, ink::dim);
                            pv.align = Align::Center;
                            text(930, 634, tr("preview: fire columns in star power"), pv);
                        }
                        const bool owned = career.owns(sel.id);
                        hints({{glyphAccept, tr(owned ? (sel.kind == career::Item::Stage ? "SWITCH ON / OFF" : "EQUIP") : "BUY")},
                               {"<>", tr("CATEGORY")}, {"L R", tr("SECTION")}, {glyphBack, tr("BACK")}});
                    }
                }
                if (ui - careerNewsAt < 6 && !careerNews.empty()) {
                    const float in = std::min(1.0f, float(ui - careerNewsAt) * 4);
                    tape(640, 640, 820 * in, 64, -1.5f);
                    auto n = marker(30, ink::marker, -1.5f);
                    n.align = Align::Center, n.maxWidth = 760;
                    text(640, 616, careerNews + (careerCash.empty() ? "" : "   " + careerCash), n);
                }
                if (!message.empty() && careerSetup < 0 && screen != Screen::Shop)
                    text(60, 590, message, marker(22, messageInk(), -1));
                if (!message.empty() && screen == Screen::Shop) {
                    auto m = marker(22, messageInk(), -1);
                    m.align = Align::Center;
                    text(930, 640, message, m);
                }
            } else if (screen == Screen::Battle) {
                const auto &rv = duel::rivals();
                const bool pvp = battleRow >= rv.size();
                stage::Cues cues;
                cues.time = ui, cues.beat = ui * 2.1, cues.multiplier = 3, cues.meter = .72;
                cues.venue = pvp ? 6 : career::hostVenue(battleRival(battleRow));
                if (!pvp) {
                    const int br = battleRival(battleRow);
                    cues.rival = br, cues.rivalColor = rv[size_t(br)].color;
                    cues.bandDuel = rv[size_t(br)].bandOnly || battleBand == 1;
                }
                dress(cues, nullptr);
                stage::draw(cues);
                rect(0, 0, W, H, {0, 0, 0, 120});
                auto head = stencil(64, ink::chrome, {116, 122, 138, 255});
                head.glow = alpha(ink::crt, .5f);
                text(60, 28, tr("BATTLE"), head);
                text(64, 104, tr("rematch the rivals, or battle each other"), marker(24, {189, 179, 160, 255}, -2));
                const SDL_Color lockInk{110, 110, 120, 255};
                plate(50, 140, 560, 24.f + 58 * float(rv.size() + 1));
                for (size_t i = 0; i <= rv.size(); ++i) {
                    const float y = 156 + 58 * float(i);
                    const bool isPvp = i == rv.size();
                    const int ri = isPvp ? 0 : battleRival(i);
                    const auto &who = rv[size_t(ri)];
                    const bool open = isPvp || battleOpen(ri);
                    const SDL_Color rc = isPvp ? ink::acid : SDL_Color{Uint8(who.color >> 16), Uint8(who.color >> 8), Uint8(who.color), 255};
                    if (i == battleRow) {
                        glow(330, y + 24, 600, 90, alpha(rc, .2f));
                        rect(64, y - 4, 532, 54, {255, 255, 255, 24});
                        rect(64, y - 4, 5, 54, rc);
                    }
                    auto nm = stencil(26, open ? ink::chrome : lockInk, open ? rc : lockInk);
                    const std::string label = isPvp ? std::string(tr("PLAYER VS PLAYER")) : std::string(who.name);
                    nm.size = fitSize(label, nm, 330);
                    text(86, y + (26 - nm.size) / 2, label, nm);
                    auto ti = body(15, open ? ink::dim : SDL_Color{80, 80, 90, 255});
                    ti.maxWidth = 360;
                    text(88, y + 30, isPvp ? tr("two to four players attack each other") : tr(who.title), ti);
                    auto st = body(17, open ? ink::acid : lockInk);
                    st.align = Align::Right;
                    const bool beaten = !isPvp && (bandSave.beaten.count(ri) || soloSave.beaten.count(ri));
                    text(586, y + 6, isPvp ? tr("2-4 PLAYERS") : beaten ? tr("BEATEN") : open ? tr("UNLOCKED") : tr("LOCKED"), st);
                    if (!isPvp && ri == duel::finalBoss)
                        sticker(86 + measure(who.name, Face::Stencil, 26) + 50, y + 14, 22, -6, open ? rc : lockInk, tr("BOSS"));
                }
                plate(660, 150, 570, 330);
                if (pvp) {
                    text(690, 172, tr("PLAYER VS PLAYER"), stencil(34, ink::chrome, ink::acid));
                    auto b = body(19, ink::white);
                    b.maxWidth = 510;
                    text(692, 230, tr("Pick any song. Star phrases arm attacks;"), b);
                    text(692, 258, tr("press star power to throw one at the leader."), b);
                    text(692, 300, tr("An empty meter knocks you out."), b);
                    text(692, 328, tr("Last one standing wins."), b);
                } else {
                    const int br = battleRival(battleRow);
                    const auto &r = rv[size_t(br)];
                    const SDL_Color rc{Uint8(r.color >> 16), Uint8(r.color >> 8), Uint8(r.color), 255};
                    auto big = stencil(48, {255, 255, 255, 255}, rc);
                    big.glow = alpha(rc, .7f), big.maxWidth = 520;
                    text(690, 168, r.name, big);
                    auto q = body(18, ink::white);
                    q.maxWidth = 520;
                    text(692, 236, std::string("\"") + tr(r.taunt) + "\"", q);
                    const career::Gig gig = rivalSong(rivalReached(bandSave, br) ? bandSave : soloSave, br);
                    text(692, 290, tr("song"), body(16, ink::dim));
                    auto sn = body(22, battleOpen(br) ? ink::white : lockInk);
                    sn.maxWidth = 520;
                    text(692, 312, battleOpen(br) && !gig.folder.empty() ? gig.name + "  /  " + gig.artist : "???", sn);
                    text(692, 370, tr("mode"), body(16, ink::dim));
                    const bool band = r.bandOnly || battleBand == 1;
                    auto md = marker(30, ink::acid, -1);
                    text(692, 392, (r.bandOnly ? std::string() : "<  ") + tr(band ? "BAND (2-4 PLAYERS)" : "SOLO") + (r.bandOnly ? "" : "  >"), md);
                }
                if (!message.empty())
                    text(60, 640, message, marker(22, messageInk(), -1));
                hints({{glyphAccept, tr("FIGHT")}, {"^v", tr("CHOOSE")}, {"<>", tr("SOLO / BAND")}, {glyphBack, tr("BACK")}});
            } else if (screen == Screen::Library) {
                wall(ui, ink::crt);
                // The selected cover's colours washed across the right, under everything else.
                if (!entries.empty() && albumArt) {
                    look::flush();
                    SDL_SetTextureAlphaMod(albumArt, 40);
                    const SDL_FRect wash{700, -40, 640, 640};
                    SDL_RenderCopyF(renderer, albumArt, nullptr, &wash);
                    SDL_SetTextureAlphaMod(albumArt, 255);
                    for (int i = 0; i < 16; ++i) // fade the wash in from the list side
                        rect(700 + i * 12.f, 0, 12, H, {27, 24, 21, Uint8(240 - i * 15)});
                }
                {
                    // Long titles (PARTIDA RÁPIDA) shrink to stay clear of the sort tape.
                    const std::string head = tr(practiceMode ? "PRACTICE" : battleRun && multiplayer ? "BATTLE" : multiplayer ? "MULTIPLAYER" : "QUICKPLAY");
                    auto h = stencil(74, ink::chrome, {116, 122, 138, 255});
                    h.size = fitSize(head, h, 500);
                    text(58, 24 + (74 - h.size) / 2, head, h);
                }
                if (multiplayer && lobbyFirst && seatsReady) {
                    // The line-up waiting for a song: each player's colour, part and difficulty.
                    static const SDL_Color seatInk[4] = {{72, 186, 96, 255}, {226, 72, 60, 255}, {250, 196, 48, 255}, {70, 138, 226, 255}};
                    float lx = 72;
                    for (size_t p = 0; p < seats.size(); ++p) {
                        if (!seats[p].joined)
                            continue;
                        disc(lx + 7, 126, 7, 7, seatInk[p], mix(seatInk[p], {0, 0, 0, 255}, .3f), 16);
                        const std::string who = "P" + std::to_string(p + 1) + " " + tr(seats[p].wantPart) + " " +
                                                difficultyLetters()[std::clamp(seats[p].wantDiff, 0, 3)];
                        text(lx + 20, 116, who, body(16, ink::dim));
                        lx += 20 + measure(who, Face::Body, 16) + 22;
                    }
                } else {
                    text(72, 110, tr("pick a track off the mixtape"), marker(26, {189, 179, 160, 255}, -3));
                    text(470, 118, "\\m/", marker(34, {150, 152, 166, 255}, -14));
                }
                if (!entries.empty()) {
                    // Current order, on a strip of tape like a label on the case.
                    tape(690, 66, 230, 46, -2.5f);
                    auto by = marker(22, ink::marker, -2.5f);
                    by.align = Align::Center;
                    text(690, 50, tr("by {}", tr(sortNames[settings.sortMode])), by);
                }
                star(1246, 186, 16, 12, {255, 198, 44, 255}, {18, 18, 22, 255});
                star(28, 322, 13, -8, {226, 32, 44, 255}, {18, 18, 22, 255});
                tape(1128, 74, 210, 54, 3.5f);
                {
                    auto s = marker(26, ink::marker, 3.5f);
                    s.align = Align::Center;
                    text(1128, 58, tr(entries.size() == 1 ? "{} SONG" : "{} SONGS", entries.size()), s);
                }
                if (entries.empty()) {
                    plate(230, 250, 820, 230);
                    text(640, 285, tr("NO SONGS FOUND"), [] { auto s = stencil(52); s.align = Align::Center; return s; }());
                    auto line1 = body(20, ink::dim);
                    line1.align = Align::Center;
                    text(640, 360, tr("Copy extracted Clone Hero song folders into"), line1);
                    auto path = marker(24, ink::acid, -1);
                    path.align = Align::Center;
                    text(640, 395, root.string(), path);
                    text(640, 440, tr("Each folder needs notes.chart or notes.mid plus audio"), line1);
                    auto line2 = body(20, ink::white);
                    line2.align = Align::Center;
                    text(640, 468, tr("or press + to download charts"), line2);
                } else {
                    const int rows = 6;
                    int first = std::clamp(int(selected) - rows / 2, 0, std::max(0, int(entries.size()) - rows));
                    for (int row = 0; row < rows && first + row < int(entries.size()); ++row) {
                        const int index = first + row;
                        const bool on = size_t(index) == selected;
                        const float cy = 228 + row * 72, cx = 380 + (on ? 22 : 0);
                        const float angle = (hash01(uint32_t(index) * 61) - .5f) * 3;
                        if (on)
                            glow(cx, cy, 760, 130, alpha(ink::acid, .22f));
                        tape(cx, cy, 620, 66, angle, on ? 1.0f : .66f);
                        const int best = scores.bestStars(entries[index].folder.filename().string());
                        if (best >= 0)
                            for (int i = 0; i < 5; ++i)
                                star(cx + 196 + i * 19, cy - 14, 7.5f, angle,
                                     i < best ? SDL_Color{201, 150, 20, 255} : SDL_Color{206, 196, 174, 255},
                                     {0, 0, 0, 0});
                        auto name = marker(30, ink::marker, angle);
                        name.maxWidth = best >= 0 ? 460 : 520;
                        text(cx - 286, cy - 36, plainTitle(entries[index].name), name);
                        auto sub = body(17, {58, 58, 64, 255});
                        sub.angle = angle, sub.maxWidth = 520;
                        text(cx - 284, cy + 4, entries[index].error.empty() ? entries[index].artist : tr("UNSUPPORTED SONG"), sub);
                        if (on) {
                            text(cx - 340, cy - 34, ">", marker(48, ink::acid, angle));
                            const float wobble = 1 + .04f * std::sin(float(ui) * 4);
                            thickLine(cx - 286, cy + 33, cx - 286 + 300 * wobble, cy + 36, 3, alpha(ink::acid, .85f));
                        }
                    }
                    if (first > 0)
                        text(380, 176, "^", marker(28, ink::faint));
                    if (first + rows < int(entries.size()))
                        text(380, 632, "v", marker(28, ink::faint));
                    {
                        auto pos = marker(22, ink::faint, -2);
                        pos.align = Align::Right;
                        text(692, 636, std::to_string(selected + 1) + " / " + std::to_string(entries.size()), pos);
                    }
                    // Cover art tucked behind the disc, like a sleeve in the case.
                    // The album cover is the star: big, tilted a little, its colours
                    // washed across the right of the screen; the burned CD peeks out
                    // from behind it.
                    burnedCd(1138, 262, 124, ui);
                    const float tilt = -4 + hash01(uint32_t(selected) * 977) * 5;
                    if (albumArt)
                        photo(albumArt, 968, 268, 290, tilt);
                    else {
                        // No cover in the folder: a hand-written J-card instead.
                        card(823, 123, 290, 290, ink::paper);
                        rect(843, 143, 250, 10, ink::acid);
                        auto t = marker(34, ink::marker, -3);
                        t.maxWidth = 250;
                        text(845, 190, plainTitle(entries[selected].name), t);
                        auto a = body(18, ink::pencil);
                        a.maxWidth = 250;
                        text(847, 250, entries[selected].artist, a);
                        auto nc = body(13, SDL_Color{111, 103, 91, 255});
                        text(847, 380, tr("no cover art"), nc);
                    }
                    if (!song && loadInFlight()) {
                        plate(812, 520, 350, 108);
                        const int dots = int(std::fmod(ui * 3, 4.0));
                        text(838, 560, tr("reading chart") + std::string(size_t(dots), '.'), body(18, ink::dim));
                    }
                    if (song) {
                        // What the chart offers: each part with its difficulties,
                        // lit when charted, as the setup screen will ask for them.
                        const auto songPartList = songParts(*song);
                        const int shownParts = std::min(3, int(songPartList.size()));
                        const float plateH = 100 + shownParts * 38;
                        plate(812, 628 - plateH, 350, plateH);
                        float py = 628 - plateH + 24;
                        const char *const *letters = difficultyLetters();
                        for (int i = 0; i < shownParts; ++i, py += 38) {
                            const auto &part = songPartList[size_t(i)];
                            text(838, py, tr(part), stencil(22));
                            for (int d = 0; d < 4; ++d) {
                                const bool has = findTrack(*song, part, d) >= 0;
                                const float lx = 1010 + d * 34;
                                look::disc(lx + 12, py + 13, 14, 14, has ? SDL_Color{255, 196, 40, 255} : SDL_Color{50, 45, 40, 255},
                                     has ? SDL_Color{160, 96, 10, 255} : SDL_Color{32, 29, 26, 255}, 20);
                                auto l = body(15, has ? ink::marker : ink::faint);
                                l.align = Align::Center;
                                text(lx + 12, py + 4, letters[d], l);
                            }
                        }
                        if (int(songPartList.size()) > shownParts)
                            text(838, py - 6, tr("+ {} more", songPartList.size() - size_t(shownParts)),
                                 body(15, ink::dim));
                        text(838, py + 2, timeText(song->duration) + "   " +
                                              tr(song->audio.size() == 1 ? "{} STEM" : "{} STEMS", song->audio.size()),
                             body(17, ink::dim));
                        if (!song->warnings.empty()) {
                            auto w = body(14, ink::blood);
                            w.align = Align::Right;
                            text(1140, py + 4, tr("chart warnings"), w);
                        }
                        // The best on the part and difficulty the setup screen will open on.
                        std::string part = songPartList.front();
                        for (const auto &p : songPartList)
                            if (partIndex(p) == settings.part)
                                part = p;
                        const int diff = nearestDifficulty(*song, part, settings.difficulty);
                        if (const auto *best = scores.find(song->folder.filename().string(), part, diff))
                            bestLine(838, py + 32, *best, ink::white, 16);
                        else
                            text(838, py + 32, tr("not played on {} {}", tr(part), tr(difficultyName(diff))),
                                 body(16, ink::faint));
                    }
                }
                if (!message.empty())
                    text(60, 644, message, marker(22, messageInk(), -1));
                // The group a jump landed on, or the new order, stamped over the list.
                if (const float pop = decay(ui - jumpShownAt, .7); pop > 0 && !confirmDelete) {
                    auto big = stencil(jumpLabel.size() > 2 ? 90.0f : 150.0f, ink::chrome, {116, 122, 138, 255});
                    big.align = Align::Center, big.glow = alpha(ink::blood, .8f * pop), big.glowSpread = 1.25f;
                    big.top = alpha(big.top, std::min(1.0f, pop * 2)), big.bottom = alpha(big.bottom, std::min(1.0f, pop * 2));
                    big.outline = alpha(big.outline, std::min(1.0f, pop * 2));
                    text(380, 330 - 30 * (1 - pop), jumpLabel, big);
                }
                if (confirmDelete && selected < entries.size()) {
                    // Deleting is permanent, so it says exactly what goes and
                    // starts on the safe choice.
                    rect(0, 0, W, H, {5, 5, 8, 220});
                    plate(290, 150, 700, 420);
                    auto head = stencil(46, ink::chrome, {116, 122, 138, 255});
                    head.align = Align::Center, head.glow = alpha(ink::blood, .8f), head.glowSpread = 1.2f;
                    text(640, 176, tr("DELETE SONG?"), head);
                    tape(640, 276, 560, 58, -1.2f);
                    auto name = marker(28, ink::marker, -1.2f);
                    name.align = Align::Center, name.maxWidth = 500;
                    text(640, 258, plainTitle(entries[selected].name), name);
                    auto line = body(18, ink::dim);
                    line.align = Align::Center, line.maxWidth = 620;
                    text(640, 322, tr("Removes this folder and everything in it from the SD card."), line);
                    text(640, 348, tr("This can't be undone."), line);
                    auto path = body(15, ink::faint);
                    path.align = Align::Center, path.maxWidth = 620;
                    text(640, 378, entries[selected].folder.filename().string(), path);
                    menu(640, 448, 62, {tr("KEEP IT"), tr("DELETE")}, deleteRow, ui, 360, 30);
                    hints({{glyphAccept, tr("CONFIRM")}, {glyphBack, tr("CANCEL")}});
                } else
                {
                    std::vector<std::pair<std::string, std::string>> h = {{glyphAccept, tr("SELECT SONG")},
                                                                          {glyphBack, tr("BACK")},
                                                                          {glyphAlt, tr("OPTIONS")},
                                                                          {"+", tr("DOWNLOAD")},
                                                                          {settings.wiiGuitar ? fretGlyph(3) : "X", tr("DELETE")},
                                                                          {settings.wiiGuitar ? fretGlyph(4) : "ZR", tr("SORT")}};
                    if (!settings.wiiGuitar)
                        h.insert(h.begin() + 1, {"L", tr("RANDOM")});
                    hints(h);
                }
            } else if (screen == Screen::Settings) {
                wall(ui, ink::crt);
                text(58, 24, tr("OPTIONS"), stencil(78, ink::chrome, {116, 122, 138, 255}));
                text(72, 118, tr(optionsPage < 0 ? "liner notes" : optionPages[size_t(optionsPage)].first),
                     marker(26, ink::acid, -3));
                card(60, 166, 1160, 462);
                rect(84, 180, 1112, 2, ink::marker);
                // A card row: dot, name on the left, value on the right; the
                // selected row is swiped with highlighter.
                // `edge` is where the row ends: narrower beside the Customize preview.
                float rowBand = 50; // the highlight's height, trimmed when rows sit closer
                auto optionRow = [&](float y, bool on, const std::string &label, const std::string &value,
                                     const std::string &note, bool arrows, const std::string &glyph = "",
                                     float edge = 1200) {
                    if (on)
                        highlight(76, y + 15 - rowBand / 2, edge - 72, rowBand);
                    else
                        dashed(84, edge - 4, y + 15 + rowBand / 2 - 2);
                    look::disc(98, y + 14, 5, 5, on ? ink::marker : ink::rule, on ? ink::marker : ink::rule, 16);
                    text(126, y, label, body(25, on ? ink::marker : ink::pencil));
                    auto v = marker(28, on ? ink::marker : ink::pencil, -1);
                    v.align = Align::Right;
                    // Arrows mark the values that left/right changes.
                    const float right = edge - (arrows ? 54 : 20);
                    if (!note.empty()) {
                        // Beside the label when it fits, under it when a long label would run into the value.
                        const SDL_Color noteInk = on ? ink::pencil : SDL_Color{111, 103, 91, 255};
                        const float nx = 126 + measure(label, Face::Body, 25) + 24;
                        if (nx + measure(note, Face::Body, 16) < right - measure(value, Face::Marker, 28) - (arrows ? 44 : 20))
                            text(nx, y + 7, note, body(16, noteInk));
                        else
                            text(126, y + 30, note, body(13, noteInk));
                    }
                    text(right, y - 5, value, v);
                    if (!glyph.empty())
                        hintButton(right - measure(value, Face::Marker, 28) - 40, y - 1, glyph, "");
                    if (arrows) {
                        auto arrow = body(22, on ? ink::marker : ink::rule);
                        arrow.align = Align::Center;
                        text(right - measure(value, Face::Marker, 28) - 24, y, "<", arrow);
                        text(edge - 30, y, ">", arrow);
                    }
                };
                std::string help;
                if (optionsPage < 0) {
                    for (int i = 0; i <= int(optionPages.size()); ++i) {
                        const bool back = i == int(optionPages.size());
                        optionRow(196 + i * 54, i == optionsTop, tr(back ? "BACK" : optionPages[size_t(i)].first), "",
                                  back ? "" : tr(optionPages[size_t(i)].second), false);
                    }
                    help = tr(optionsTop < int(optionPages.size()) ? "Options save when you leave this screen."
                                                                   : "Save and go back.");
                } else {
                    const auto rows = optionRows(optionsPage, settings, confirmReset);
                    // Controls has nine rows: they close up to stay above the help line.
                    const float spacing = rows.size() > 8 ? 41 : rows.size() > 6 ? 50 : rows.size() > 5 ? 56 : 70;
                    rowBand = std::min(50.0f, spacing);
                    const bool customizing = optionsPage == CustomizePage;
                    for (int i = 0; i < int(rows.size()); ++i) {
                        const auto &r = rows[size_t(i)];
                        const bool on = i == settingRow;
                        const bool waiting = r.id == Opt::Fret && remapping == r.fret;
                        // Highways and note colours: how many are earned so far.
                        std::string note = r.note;
                        if (r.id == Opt::Highway)
                            note = tr("{} / {} unlocked", int(openBoards.size()), int(highwayThemes.size()));
                        else if (r.id == Opt::Palette)
                            note = tr("{} / {} unlocked", int(openNotes.size()), int(look::palettes().size()));
                        optionRow(192 + i * spacing, on, r.label, waiting ? tr("PRESS A BUTTON...") : r.value, note,
                                  r.adjust, waiting ? "" : r.glyph, customizing ? 700 : 1200);
                    }
                    if (customizing && !diagnostics)
                        drawHighwayPreview(settings, 960, 184, 370, ui);
                    help = rows[size_t(std::clamp(settingRow, 0, int(rows.size()) - 1))].help;
                    {
                        const auto id = rows[size_t(std::clamp(settingRow, 0, int(rows.size()) - 1))].id;
                        if (id == Opt::Highway || id == Opt::Palette)
                            help = tr(id == Opt::Highway ? "Earn more highways in a career: Shop > Stage > Highway, with cash and stars."
                                                         : "Earn more note colors in a career: Shop > Stage > Notes, with cash and stars.");
                    }
                }
                if (remapping == Controls::Star)
                    help = tr("Press the button for star power. Plus cancels.");
                else if (remapping >= 0)
                    help = tr("Press the button or trigger for this fret. Minus cancels.");
                // Help for the selected row, engraved along the bottom of the plate.
                rect(84, 566, 1112, 2, ink::marker);
                if (!message.empty())
                    text(98, 578, message, marker(24, message == goodNews ? SDL_Color{47, 122, 82, 255} : ink::blood, -1));
                else {
                    auto h = body(19, ink::pencil);
                    h.maxWidth = 1090;
                    text(98, 582, help, h);
                }
                if (diagnostics) {
                    // Live input, so a silent guitar can be told apart from a
                    // wrong mapping without guessing.
                    rect(0, 0, W, H, {5, 5, 8, 226});
                    plate(150, 120, 980, 470);
                    auto head = stencil(44);
                    head.align = Align::Center;
                    text(640, 140, tr("CONTROLLER TEST"), head);
                    const auto probe = controller.probe();
                    const uint64_t normalized = buttons;
                    auto lines = std::vector<std::pair<std::string, std::string>>{
                        {tr("normal controller"), tr(probe.standard ? "connected" : "not connected")},
                        {tr("player one (guitar)"), tr(probe.guitar ? "connected" : "not connected")},
                        {tr("guitar mode"), tr(settings.wiiGuitar ? "on" : "off")},
                    };
#ifdef __SWITCH__
                    char styles[64];
                    std::snprintf(styles, sizeof(styles), "0x%08x / 0x%08x", probe.standardStyle, probe.guitarStyle);
                    lines.push_back({tr("styles (normal/player one)"), styles});
                    char raw[64];
                    std::snprintf(raw, sizeof(raw), "0x%08llx / 0x%08llx", (unsigned long long)probe.standardRaw,
                                  (unsigned long long)probe.guitarRaw);
                    lines.push_back({tr("raw buttons"), raw});
#else
                    lines.push_back({tr("controller"), probe.name});
#endif
                    std::string pressed;
                    for (int b = 0; b <= 33; ++b)
                        if (normalized & bit(b))
                            pressed += (pressed.empty() ? "" : " ") + bindingName(b);
                    lines.push_back({tr("buttons seen by the game"), pressed.empty() ? tr("none") : pressed});
                    const uint8_t testFrets = frets;
                    std::string fretText;
                    const char *fretNames[] = {"green", "red", "yellow", "blue", "orange"};
                    for (int i = 0; i < 5; ++i)
                        if (testFrets & (1 << i))
                            fretText += (fretText.empty() ? "" : " ") + std::string(tr(fretNames[i]));
                    lines.push_back({tr("frets"), fretText.empty() ? tr("none") : fretText});
                    lines.push_back({tr("strum"), tr((normalized & (bit(11) | bit(12))) ? "yes" : "no")});
                    for (size_t i = 0; i < lines.size(); ++i) {
                        const float y = 210 + i * 46;
                        text(200, y, lines[i].first, body(22, ink::dim));
                        auto value = marker(26, ink::acid, -1);
                        value.align = Align::Right;
                        text(1080, y - 4, lines[i].second, value);
                    }
                    auto hint = body(18, ink::faint);
                    hint.align = Align::Center;
                    text(640, 556, tr("Press the guitar's frets and strum. Nothing here means the guitar is not "
                                      "reaching the game."), hint);
                    // B is one of the buttons being tested, so Minus closes the panel.
                    hintButton(556, 620, settings.wiiGuitar ? glyphBack : "-", tr("CLOSE"));
                } else if (optionsPage < 0)
                    hints({{glyphAccept, tr("OPEN")}, {glyphBack, tr("SAVE & BACK")}});
                else
                    hints({{glyphAccept, tr("SELECT")}, {"<>", tr("CHANGE")}, {glyphBack, tr("BACK")}});
            } else if (screen == Screen::Download && ftpRunning()) {
                wall(ui, ink::crt);
                text(58, 24, tr("FTP MODE"), stencil(78, ink::chrome, {116, 122, 138, 255}));
                text(72, 118, tr("copy songs from a computer"), marker(26, {189, 179, 160, 255}, -3));
                plate(60, 170, 1160, 440);
                const auto &st = ftpStatus;
                if (st.address.empty()) {
                    auto warn = marker(34, ink::blood, -2);
                    warn.maxWidth = 1080;
                    text(100, 210, tr("No network: connect the console to the internet first."), warn);
                } else {
                    text(100, 204, tr("Connect an FTP client to:"), body(24, ink::dim));
                    auto big = stencil(64, ink::acid, {96, 190, 40, 255});
                    big.maxWidth = 1080;
                    text(100, 244, "ftp://" + st.address + ":" + std::to_string(st.port), big);
                }
                auto info = body(24, ink::white);
                info.maxWidth = 1080;
                text(100, 344, tr("Log in as anonymous, with any password."), info);
                text(100, 384, tr("Only the songs folder is shared. Put each song in its own folder."), info);
                char mb[32];
                std::snprintf(mb, sizeof mb, "%.1f", double(st.received) / (1024.0 * 1024.0));
                auto counts = marker(28, ink::white, -1);
                text(100, 450, tr(st.clients == 1 ? "{} client connected" : "{} clients connected", st.clients), counts);
                text(520, 450, tr("{} MB received", mb), counts);
                if (!st.last.empty()) {
                    auto last = body(20, ink::dim);
                    last.maxWidth = 1080;
                    text(100, 510, tr("last: {}", st.last), last);
                }
                text(100, 556, tr("New songs join the list when you stop FTP mode."), body(20, ink::faint));
                hints({{"+", tr("STOP FTP")}});
            } else if (screen == Screen::Download) {
                wall(ui, ink::crt);
                text(58, 24, tr("DOWNLOAD"), stencil(78, ink::chrome, {116, 122, 138, 255}));
                text(72, 118, tr("charts from chorus encore"), marker(26, {189, 179, 160, 255}, -3));
                if (!downloadNote.empty()) {
                    auto note = marker(24, ink::acid, -2);
                    note.align = Align::Right, note.maxWidth = 760;
                    text(1220, 112, downloadNote, note);
                }
                // Search field.
                rect(60, 160, 1160, 52, {0, 0, 0, 150});
                rect(60, 211, 1160, 1, {176, 180, 192, 42});
                {
                    const bool empty = query.empty();
                    std::string shown = empty && !typing ? tr("newest charts - press Y to search") : query;
                    if (typing && std::fmod(ui, 1.0) < .55)
                        shown += "_";
                    auto field = body(24, empty && !typing ? ink::faint : ink::white);
                    field.maxWidth = 1100;
                    text(84, 172, shown, field);
                }
                // The results on the left; everything known about the highlighted
                // chart on the right, so it can be judged before it is fetched.
                plate(60, 226, 644, 380);
                const auto &results = downloads.results;
                const int rows = 6;
                const int first =
                    std::clamp(int(downloadRow) - rows / 2, 0, std::max(0, int(results.size()) - rows));
                // Intensity: six pips, as Clone Hero rates a part. -1 is unrated.
                auto pips = [](float x, float y, int intensity, float r, float step) {
                    for (int p = 0; p < 6; ++p) {
                        const bool lit = p < intensity;
                        disc(x + p * step, y, r, r, lit ? SDL_Color{255, 198, 44, 255} : SDL_Color{70, 72, 84, 255},
                             lit ? SDL_Color{150, 90, 10, 255} : SDL_Color{38, 40, 48, 255}, 12);
                    }
                    if (intensity < 0)
                        text(x + 6 * step - 2, y - 11, "?", body(16, ink::faint));
                };
                for (int i = 0; i < rows && first + i < int(results.size()); ++i) {
                    const auto &c = results[size_t(first + i)];
                    const bool on = size_t(first + i) == downloadRow;
                    const bool have = size_t(first + i) < owned.size() && owned[size_t(first + i)];
                    const float y = 246 + i * 58;
                    if (on) {
                        rect(80, y - 6, 604, 54, {0, 0, 0, 120});
                        glow(98, y + 20, 34, 34, alpha(ink::acid, .8f));
                    }
                    disc(98, y + 20, 6, 6, on ? ink::acid : SDL_Color{56, 51, 45, 255},
                         on ? mix(ink::acid, SDL_Color{0, 0, 0, 255}, .45f) : SDL_Color{32, 29, 26, 255});
                    auto name = body(22, have ? ink::dim : on ? ink::white : SDL_Color{200, 204, 214, 255});
                    name.maxWidth = 420;
                    text(122, y, c.name, name);
                    auto by = body(15, ink::dim);
                    by.maxWidth = 420;
                    text(122, y + 26, c.artist, by);
                    pips(566, y + 14, c.guitarDifficulty, 4.5f, 13);
                    // Where the chart stands: in the library, downloading, or waiting its turn.
                    const auto queuedAt = std::find(downloads.queued.begin(), downloads.queued.end(), c.md5);
                    std::string tagText;
                    SDL_Color tagInk = ink::acid;
                    if (have)
                        tagText = tr("in library");
                    else if (c.md5 == downloads.current)
                        tagText = tr("downloading {}%", int(downloads.progress * 100)), tagInk = {255, 196, 40, 255};
                    else if (queuedAt != downloads.queued.end())
                        tagText = tr("queued #{}", queuedAt - downloads.queued.begin() + 1), tagInk = {120, 200, 255, 255};
                    if (!tagText.empty()) {
                        auto tag = marker(18, tagInk, -2);
                        tag.align = Align::Right;
                        text(684, y + 22, tagText, tag);
                    }
                }
                plate(720, 226, 500, 380);
                if (downloadRow < results.size()) {
                    const auto &c = results[downloadRow];
                    // Cover, or a blank disc while it loads or when there is none.
                    if (downloadArt)
                        photo(downloadArt, 800, 312, 118, -4);
                    else
                        burnedCd(800, 312, 60, ui);
                    const float tx = 878, tw = 322;
                    auto title = marker(26, {232, 234, 240, 255}, -1.5f);
                    title.maxWidth = tw;
                    text(tx, 244, c.name, title);
                    auto artist = body(18, ink::white);
                    artist.maxWidth = tw;
                    text(tx, 284, c.artist, artist);
                    auto small = body(15, ink::dim);
                    small.maxWidth = tw;
                    std::string album = c.album;
                    if (!c.year.empty())
                        album += album.empty() ? c.year : " (" + c.year + ")";
                    text(tx, 310, album, small);
                    std::string about = c.genre;
                    if (c.seconds > 0)
                        about += (about.empty() ? "" : "  /  ") + timeText(c.seconds);
                    text(tx, 330, about, small);
                    if (!c.charter.empty())
                        text(tx, 350, tr("charted by {}", c.charter), small);

                    // Parts: name, intensity, then notes per difficulty (a dash
                    // where the part has no chart for it).
                    const float colX[4] = {1026, 1074, 1122, 1170};
                    const char *const *letters = difficultyLetters();
                    rect(740, 382, 460, 1, {0, 0, 0, 150});
                    rect(740, 383, 460, 1, {176, 180, 192, 42});
                    text(744, 392, tr("part"), body(13, ink::faint));
                    text(896, 392, tr("intensity"), body(13, ink::faint));
                    for (int d = 0; d < 4; ++d) {
                        disc(colX[d], 400, 10, 10, {255, 196, 40, 255}, {160, 96, 10, 255}, 16);
                        auto l = body(12, ink::marker);
                        l.align = Align::Center;
                        text(colX[d], 393, letters[d], l);
                    }
                    const float rowH = c.parts.size() > 4 ? 28 : 32;
                    float py = 420;
                    for (const auto &part : c.parts) {
                        auto label = stencil(19);
                        label.maxWidth = 146;
                        text(744, py, tr(part.instrument), label);
                        pips(902, py + 11, part.intensity, 5, 13);
                        for (int d = 0; d < 4; ++d) {
                            auto n = body(14, part.charted(d) ? ink::white : ink::faint);
                            n.align = Align::Center;
                            text(colX[d], py + 3, part.charted(d) ? std::to_string(part.notes[size_t(d)]) : "-", n);
                        }
                        py += rowH;
                    }
                    if (c.parts.empty())
                        text(744, py, tr("no part details"), body(15, ink::faint));

                    // What the chart asks of the player, and what else it carries.
                    std::vector<std::string> features;
                    for (const auto &part : c.parts)
                        if (part.instrument == "Guitar" && part.peakNps[3] > 0)
                            features.push_back(tr("peak {} notes/s", int(std::lround(part.peakNps[3]))));
                    if (c.solos)
                        features.push_back(tr("solos"));
                    if (c.openNotes)
                        features.push_back(tr("open notes"));
                    if (c.tapNotes)
                        features.push_back(tr("tap notes"));
                    std::string featureLine;
                    for (const auto &f : features)
                        featureLine += (featureLine.empty() ? "" : "   ") + f;
                    auto featureStyle = body(15, ink::acid);
                    featureStyle.maxWidth = 460;
                    text(744, 546, featureLine, featureStyle);
                    if (!c.otherParts.empty()) {
                        std::string others;
                        for (const auto &o : c.otherParts)
                            others += (others.empty() ? "" : ", ") + tr(o);
                        auto otherStyle = body(14, ink::faint);
                        otherStyle.maxWidth = 460;
                        text(744, 568, tr("also has {} (not playable)", others), otherStyle);
                    }
                    // Listening before downloading.
                    std::string heard;
                    SDL_Color heardInk = ink::dim;
                    if (!listenError.empty() && listenMd5.empty())
                        heard = tr("cannot preview: {}", listenError), heardInk = ink::blood;
                    else if (listenMd5 == c.md5 && previewActive)
                        heard = tr("previewing"), heardInk = ink::acid;
                    else if (listenMd5 == c.md5 && downloads.previewMd5 == c.md5) {
                        if (downloads.preview == Downloader::View::Preview::Failed)
                            heard = tr("cannot preview: {}", tr(downloads.previewError)), heardInk = ink::blood;
                        else
                            heard = tr("fetching preview {}%", int(downloads.previewProgress * 100));
                    }
                    if (!heard.empty()) {
                        auto hs = body(15, heardInk);
                        hs.maxWidth = 460;
                        text(744, 586, heard, hs);
                    }
                }
                if (results.empty() && downloads.state == Downloader::State::Idle && downloads.error.empty()) {
                    auto none = body(22, ink::dim);
                    none.align = Align::Center;
                    text(382, 390, downloads.page ? tr("No guitar charts matched.") : "", none);
                }
                // Status line: progress, errors, or what the list holds.
                if (downloads.state == Downloader::State::Downloading) {
                    ledMeter(66, 628, 420, 14, 28, downloads.progress, true, ui);
                    char mb[32];
                    std::snprintf(mb, sizeof mb, "%.1f MB", downloads.megabytes);
                    std::string line = tr(downloads.status) + "   " + mb;
                    if (!downloads.queued.empty())
                        line += "   " + tr("{} more queued", downloads.queued.size());
                    auto status = body(18, ink::dim);
                    status.maxWidth = 690;
                    text(510, 622, line, status);
                } else if (!downloads.error.empty())
                    text(62, 620, tr(downloads.error), marker(22, ink::blood, -1));
                else if (downloads.state == Downloader::State::Searching)
                    text(62, 622, tr("searching..."), body(18, ink::dim));
                else if (downloads.downloads != downloadsSeen && !downloads.lastFolder.empty())
                    text(62, 620, tr("added {}", downloads.lastFolder), marker(22, ink::acid, -1));
                else if (downloads.page)
                    text(62, 622, tr(downloads.found == 1 ? "{} guitar chart" : "{} guitar charts", downloads.found),
                         body(18, ink::faint));
                if (typing) {
                    hints({{"ENT", tr("SEARCH")}, {"ESC", tr("CANCEL")}}); // desktop typing only
                } else {
                    std::vector<std::pair<std::string, std::string>> items = {
                        {glyphAccept, tr(downloads.current.empty() && downloads.queued.empty() ? "DOWNLOAD" : "QUEUE")},
                        {glyphAlt, tr("SEARCH")},
                        {settings.wiiGuitar ? fretGlyph(4) : std::string("ZR"),
                         tr(listenMd5.empty() ? "PREVIEW" : "STOP")},
                        {"+", tr("FTP")},
                        {glyphBack, tr("BACK")}};
                    if (!downloads.current.empty() || !downloads.queued.empty())
                        items.push_back({settings.wiiGuitar ? fretGlyph(3) : "X", tr("CANCEL ALL")});
                    hints(items);
                }
            } else if (screen == Screen::Calibrate) {
                const double time = calibrationTime();
                const bool done = calibration.done();
                wall(ui, ink::crt);
                if (calibratingVideo && !done)
                    highway(calibrationSong, *calibrationSession, settings, time - settings.videoMs / 1000, frets, ui);
                text(46, 24, tr("CALIBRATE"), stencil(56, ink::chrome, {116, 122, 138, 255}));
                text(52, 92, tr(calibratingVideo ? "visual offset" : "audio offset"), marker(24, {189, 179, 160, 255}, -3));
                // Taps panel, where the score plate sits in a song.
                plate(38, 158, 252, 330);
                text(64, 184, tr("TAPS"), stencil(22, ink::steel, {80, 84, 96, 255}));
                text(64, 212,
                     std::to_string(calibration.errors.size()) + " / " + std::to_string(calibration.needed),
                     stencil(52));
                // Each tap's error on a +-150 ms rule, so a drifting or uneven
                // hand is visible, not just a number.
                const float ruleX = 64, ruleW = 200, ruleY = 330, rangeMs = 150;
                rect(ruleX, ruleY, ruleW, 2, {70, 72, 84, 255});
                rect(ruleX + ruleW / 2 - 1, ruleY - 14, 2, 30, {110, 114, 128, 255});
                text(ruleX, ruleY + 22, tr("early"), body(14, ink::faint));
                auto lateLabel = body(14, ink::faint);
                lateLabel.align = Align::Right;
                text(ruleX + ruleW, ruleY + 22, tr("late"), lateLabel);
                for (size_t i = 0; i < calibration.errors.size(); ++i) {
                    const float ms = float(std::clamp(calibration.errors[i] * 1000, -double(rangeMs), double(rangeMs)));
                    const float x = ruleX + ruleW / 2 + ms / rangeMs * ruleW / 2;
                    const bool latest = i + 1 == calibration.errors.size();
                    if (latest)
                        glow(x, ruleY + 1, 30, 30, alpha(ink::acid, .7f));
                    rect(x - 1.5f, ruleY - 10, 3, 22, latest ? ink::acid : alpha(ink::acid, .45f));
                }
                if (!calibration.errors.empty()) {
                    char median[16];
                    std::snprintf(median, sizeof median, "%+d", int(std::round(calibration.median() * 1000)));
                    text(64, 400, tr("median {} ms", median), body(20, ink::dim));
                }
                if (!done) {
                    if (!calibratingVideo) {
                        // Nothing on screen moves with the beat: the ears alone set the taps.
                        auto big = stencil(64);
                        big.align = Align::Center;
                        text(700, 280, tr(time < calibration.warmup ? "LISTEN" : "TAP"), big);
                        auto hint = body(22, ink::dim);
                        hint.align = Align::Center;
                        text(700, 370, tr("Tap any fret or strum on every click."), hint);
                        text(700, 402, tr("Close your eyes if it helps."), hint);
                    } else {
                        auto hint = body(20, ink::dim);
                        hint.align = Align::Center;
                        text(1100, 250, tr("Clicks are muted."), hint);
                        text(1100, 280, tr("Tap as each note"), hint);
                        text(1100, 306, tr("crosses the line."), hint);
                    }
                    button(58, 676, "-", tr("CANCEL"));
                } else {
                    rect(0, 0, W, H, {5, 5, 8, 150});
                    plate(390, 190, 620, 330);
                    auto head = stencil(40);
                    head.align = Align::Center;
                    text(700, 214, tr(calibratingVideo ? "VISUAL OFFSET" : "AUDIO / INPUT OFFSET"), head);
                    const double was = calibratingVideo ? settings.videoMs : settings.audioMs;
                    auto value = stencil(72, ink::acid, mix(ink::acid, SDL_Color{20, 40, 10, 255}, .5f));
                    value.align = Align::Center;
                    text(700, 280, std::to_string(int(calibrationResult())) + " ms", value);
                    auto sub = body(20, ink::dim);
                    sub.align = Align::Center;
                    text(700, 380, tr("was {} ms", int(was)), sub);
                    // A wide spread means the median is a guess; say so rather than
                    // quietly saving it.
                    if (calibration.spread() > .025) {
                        auto warn = marker(22, ink::blood, -1);
                        warn.align = Align::Center;
                        text(700, 420, tr("taps were uneven - retry for a steadier read"), warn);
                    }
                    hints({{glyphAccept, tr("KEEP")}, {glyphAlt, tr("RETRY")}, {glyphBack, tr("CANCEL")}}, 430, 470);
                }
            } else if (screen == Screen::Lobby) {
                wall(ui, ink::crt);
                const bool fixedSong = song && !lobbyFirst;
                {
                    // What the band is about to play: a gig, a duel, a battle.
                    std::string mode = tr("MULTIPLAYER");
                    if (multiMode == MultiMode::Band && careerTier < career.tiers.size())
                        mode = tr(career::venues()[size_t(career.tiers[careerTier].venue)].name);
                    else if (multiMode == MultiMode::BandDuel && duelRival >= 0)
                        mode = std::string(tr("VS")) + " " + duel::rivals()[size_t(duelRival)].name;
                    else if (multiMode == MultiMode::Battle)
                        mode = tr(duelPvp ? "DUEL" : "PLAYER VS PLAYER");
                    else if (versusKO)
                        mode = tr("KNOCKOUT");
                    auto h = stencil(64);
                    h.maxWidth = 760;
                    text(64, 30, mode, h);
                    const float after = 64 + std::min(760.0f, measure(mode, Face::Stencil, 64)) + 22;
                    text(after, 58,
                         tr(duelPvp                            ? "one on one, with attacks"
                            : versusKO                         ? "fail out and you're done"
                            : multiMode == MultiMode::Battle   ? "last one standing"
                            : multiMode == MultiMode::BandDuel ? "beat the rival together"
                            : multiMode == MultiMode::Band     ? "one band, one meter"
                                                               : "get the band together"),
                         marker(24, ink::acid, -4));
                    std::string line;
                    if (fixedSong)
                        line = plainTitle(song->name) + (song->artist.empty() ? std::string() : "  \xC2\xB7  " + song->artist);
                    else
                        line = tr("everyone picks a part and a look, then the song");
                    auto l = body(17, ink::dim);
                    l.maxWidth = 1150;
                    text(66, 108, line, l);
                }
                // One colour per player, the fret colours in order, on the cards and the results.
                static const SDL_Color seatInk[4] = {{72, 186, 96, 255}, {226, 72, 60, 255}, {250, 196, 48, 255}, {70, 138, 226, 255}};
                const float cw = 272, gap = 16, top = 148, ch = 474;
                auto dashBox = [&](float x, float y, float w, float h, SDL_Color c) {
                    for (float t = 0; t < w; t += 14)
                        rect(x + t, y, std::min(8.0f, w - t), 2, c), rect(x + t, y + h - 2, std::min(8.0f, w - t), 2, c);
                    for (float t = 0; t < h; t += 14)
                        rect(x, y + t, 2, std::min(8.0f, h - t), c), rect(x + w - 2, y + t, 2, std::min(8.0f, h - t), c);
                };
                if (duelPvp) {
                    // Two cards facing off.
                    auto vs = stencil(56, ink::acid);
                    vs.align = Align::Center;
                    text(640, top + ch / 2 - 40, tr("VS"), vs);
                }
                for (size_t p = 0; p < (duelPvp ? size_t(2) : seats.size()); ++p) {
                    const float x = duelPvp ? 640 - cw - 60 + float(p) * (cw + 120) : 72 + float(p) * (cw + gap), y = top;
                    const auto &seat = seats[p];
                    const bool pad = controller.connected(p);
                    if (!seat.joined) {
                        // An empty seat: a dashed outline waiting for its player.
                        rect(x, y, cw, ch, {0, 0, 0, 60});
                        dashBox(x, y, cw, ch, pad ? SDL_Color{150, 140, 122, 255} : SDL_Color{88, 82, 72, 255});
                        auto who = stencil(24, pad ? ink::white : ink::faint);
                        who.align = Align::Center;
                        text(x + cw / 2, y + 170, tr("PLAYER {}", p + 1), who);
                        if (pad) {
                            const float pulse = .5f + .5f * float(std::sin(ui * 4));
                            disc(x + cw / 2, y + 240, 24, 24, ink::paper, mix(ink::paper, ink::rule, .5f), 32);
                            auto a = stencil(22, ink::marker);
                            a.align = Align::Center, a.outlineWidth = 0;
                            text(x + cw / 2, y + 226, "A", a);
                            auto j = marker(24, alpha(ink::acid, .65f + .35f * pulse), -2);
                            j.align = Align::Center;
                            text(x + cw / 2, y + 290, tr("press A to join"), j);
                        } else {
                            auto j = body(15, ink::faint);
                            j.align = Align::Center;
                            text(x + cw / 2, y + 216, tr("no controller"), j);
                        }
                        continue;
                    }
                    card(x, y, cw, ch, ink::paper);
                    rect(x, y, cw, 10, seatInk[p]);
                    auto who = stencil(22, ink::marker);
                    who.outlineWidth = 0;
                    text(x + 20, y + 26, tr("PLAYER {}", p + 1), who);
                    {
                        auto hand = body(13, ink::pencil);
                        hand.align = Align::Right;
                        text(x + cw - 18, y + 32, tr(seat.lefty > 0 ? "lefty" : "righty"), hand);
                    }
                    const std::string part = lobbyParts.empty() ? std::string("Guitar")
                                                                 : lobbyParts[size_t(std::clamp(seat.partRow, 0, int(lobbyParts.size()) - 1))];
                    // A row being changed gets the highlighter and a pair of arrows.
                    auto arrows = [&](float ry, float rh, int field) {
                        if (seat.field != field)
                            return;
                        auto a = stencil(18, ink::marker);
                        a.outlineWidth = 0;
                        text(x + 16, ry + rh / 2 - 12, "<", a);
                        a.align = Align::Right;
                        text(x + cw - 16, ry + rh / 2 - 12, ">", a);
                    };
                    // Part, large in marker.
                    if (seat.field == 0)
                        highlight(x + 8, y + 62, cw - 16, 46, alpha(ink::acid, .85f));
                    {
                        auto v = marker(36, ink::marker, -2);
                        v.align = Align::Center, v.maxWidth = cw - 70;
                        text(x + cw / 2, y + 60, tr(part), v);
                        arrows(y + 62, 46, 0);
                    }
                    // Difficulty, with the four steps as pips.
                    if (seat.field == 1)
                        highlight(x + 8, y + 114, cw - 16, 34, alpha(ink::acid, .85f));
                    {
                        auto v = stencil(17, ink::marker);
                        v.align = Align::Center, v.outlineWidth = 0;
                        text(x + cw / 2, y + 118, tr(difficultyName(seat.diffRow)), v);
                        for (int k = 0; k < 4; ++k)
                            rect(x + cw / 2 - 30 + float(k) * 16, y + 142, 12, 3, k <= seat.diffRow ? ink::marker : ink::rule);
                        arrows(y + 114, 34, 1);
                    }
                    // The player's own highway and notes, playing.
                    {
                        Settings theme = settings;
                        theme.highway = seat.highway, theme.lefty = seat.lefty > 0;
                        look::setPalette(size_t(seat.palette));
                        drawHighwayPreview(theme, x + cw / 2, y + 160, 180, ui);
                        look::setPalette(size_t(settings.palette));
                    }
                    // Highway, notes and hand rows.
                    const float rowY = y + 356;
                    static const char *const labels[3] = {"highway", "notes", "hand"};
                    for (int f = 2; f < seatFields; ++f) {
                        const float ry = rowY + float(f - 2) * 28;
                        const bool on = seat.field == f;
                        if (on)
                            highlight(x + 8, ry - 4, cw - 16, 28, alpha(ink::acid, .85f));
                        text(x + 20, ry, tr(labels[f - 2]), body(13, ink::pencil));
                        const std::string value = f == 2   ? tr(highwayThemes[size_t(seat.highway)].name)
                                                  : f == 3 ? tr(look::palettes()[size_t(seat.palette)].name)
                                                           : tr(seat.lefty > 0 ? "Lefty" : "Default");
                        auto v = marker(19, ink::marker, -1);
                        v.align = Align::Right, v.maxWidth = f == 3 ? 104 : 150;
                        text(x + cw - (on ? 30 : 18), ry - 3, value, v);
                        if (on) {
                            auto a = body(15, ink::marker);
                            a.align = Align::Right;
                            text(x + cw - 14, ry, ">", a);
                        }
                        if (f == 3) // the palette's five fret colours
                            for (int l = 0; l < 5; ++l) {
                                const auto c = look::palettes()[size_t(seat.palette)].lanes[size_t(l)];
                                disc(x + 84 + float(l) * 13, ry + 8, 5, 5, c, mix(c, {0, 0, 0, 255}, .35f), 14);
                            }
                    }
                    dashed(x + 18, x + cw - 18, y + ch - 30);
                    auto foot = body(12, SDL_Color{120, 111, 98, 255});
                    foot.align = Align::Center;
                    text(x + cw / 2, y + ch - 22, tr("up/down choose  \xC2\xB7  left/right change"), foot);
                }
                {
                    size_t ready = 0;
                    for (auto &s : seats)
                        ready += s.joined;
                    auto note = marker(26, ready >= 2 ? ink::acid : ink::dim, -2);
                    note.align = Align::Center;
                    text(640, 636,
                         tr(ready < 2 ? "at least two players needed" : fixedSong ? "press PLUS to start" : "press PLUS to pick the song"),
                         note);
                }
                if (!message.empty())
                    text(60, 690, message, marker(22, messageInk(), -1));
                hints({{glyphAccept, tr("JOIN")}, {"+", tr(fixedSong ? "START" : "SONG")}, {glyphBack, tr("LEAVE")}}, 58, 680);
            } else if (multi && song) {
                // During the count-in the board is frozen where the song will
                // resume, so everyone can see what is about to arrive.
                const double time = screen == Screen::Playing ? songTime() : frozen;
                const size_t n = multi->size();
                // The wall is the room everyone is in, so it is drawn once behind
                // every pane rather than once per pane, where the seams would show.
                // A band (or a battle) plays on a stage instead: the venue, the
                // band, and the rival when there is one. A song's own video,
                // when the player turned videos on, takes the stage's place.
                if (multiMode != MultiMode::Versus && settings.stage && !video.active()) {
                    stage::Cues cues;
                    cues.time = time;
                    cues.beat = song->tickAt(time) / song->resolution;
                    int best = 1;
                    for (size_t i = 0; i < n; ++i) {
                        const auto &p = (*multi)[i];
                        cues.hits += p.hits, cues.misses += p.misses, cues.power = cues.power || p.powerActive;
                        best = std::max(best, p.multiplier());
                    }
                    cues.multiplier = best, cues.meter = multi->bandMeter(), cues.meterRed = Session::meterRed;
                    cues.failed = multi->bandFailed;
                    cues.venue = careerRun && careerTier < career.tiers.size() ? career.tiers[careerTier].venue
                               : duelRival >= 0 && multiMode == MultiMode::BandDuel ? career::hostVenue(duelRival)
                                                                                    : 6;
                    dress(cues, nullptr);
                    if (duelState) {
                        cues.rival = duelRival, cues.rivalColor = duel::rivals()[size_t(duelRival)].color;
                        cues.bandDuel = true;
                        double hurt = -1e9;
                        for (size_t i = 0; i < n; ++i)
                            hurt = std::max(hurt, seatThrownAt[i]);
                        cues.rivalHurtAt = hurt, cues.rivalStrikeAt = lastRivalStrike;
                        cues.outcome = duelOutcome;
                        if (duelOutcome && screen == Screen::Results)
                            cues.time = ui, cues.beat = ui * 2.2, cues.rivalHurtAt = cues.rivalStrikeAt = -1e9;
                    }
                    stage::draw(cues);
                } else {
                    // The video is the same: one picture behind every board.
                    // Without one, a concert hall: lights, beams and a crowd.
                    if (video.active())
                        wall(ui, ink::crt);
                    else
                        concertHall(ui, song->tickAt(time) / song->resolution);
                    backdrop(time - settings.videoMs / 1000);
                }
                // Against a rival the boards step aside while the boss walks on
                // (the count-in) and when it is over, so the stage is the show.
                const bool stageOnly = duelState && settings.stage &&
                                       ((screen == Screen::Countdown && time < 1) || screen == Screen::Results);
                // Each board wears its own player's highway and note colours.
                Settings looks = settings;
                for (size_t i = 0; i < (stageOnly ? 0 : n); ++i) {
                    const auto &p = (*multi)[i];
                    const auto &seat = seats[i < lobbySeats.size() ? lobbySeats[i] : i];
                    look::setViewport(i, n);
                    look::setPalette(size_t(seat.palette)); // prepared when the song started
                    looks.highway = seat.highway;
                    // An attack bends this player's board: mirrored, or the notes rushing in.
                    const auto &fx = seatFx[i];
                    const bool struck = fx.kind != duel::Attack::None && time < fx.until;
                    looks.lefty = (seat.lefty > 0) != (struck && fx.kind == duel::Attack::Lefty);
                    looks.travel = settings.travel * (struck && fx.kind == duel::Attack::Speed ? .55 : 1);
                    highway(*song, p, looks, time - settings.videoMs / 1000, seatFretsNow[i], ui, splitBoard);
                    if (struck && fx.kind == duel::Attack::Blackout) {
                        const Uint8 a = Uint8(250 - 20 * std::abs(std::sin(ui * 23 + double(i))));
                        quad({402, 100}, {878, 100}, {960, 380}, {320, 380}, {4, 4, 6, a}, {4, 4, 6, a}, {4, 4, 6, a},
                             {4, 4, 6, a});
                        quad({320, 380}, {960, 380}, {1000, 490}, {280, 490}, {4, 4, 6, a}, {4, 4, 6, a}, {4, 4, 6, 0},
                             {4, 4, 6, 0});
                    }
                    if (struck && fx.kind == duel::Attack::String) {
                        const int lane = looks.lefty ? 4 - fx.lane : fx.lane;
                        const float x = 640 + float(lane - 2) * 166;
                        thickLine(x - 44, 590, x + 44, 676, 12, ink::blood);
                        thickLine(x + 44, 590, x - 44, 676, 12, ink::blood);
                        auto c = stencil(40, {255, 255, 255, 255}, {255, 120, 120, 255});
                        c.align = Align::Center;
                        text(x, 528, tr("{}x", fx.presses), c);
                    }
                    if (attackMode()) {
                        // Who hit this board with what, and what this player holds.
                        if (struck) {
                            const SDL_Color rc = seatFrom[i] >= 0 || !duelState ? SDL_Color{255, 120, 60, 255}
                                                 : SDL_Color{Uint8(duel::rivals()[size_t(duelRival)].color >> 16),
                                                             Uint8(duel::rivals()[size_t(duelRival)].color >> 8),
                                                             Uint8(duel::rivals()[size_t(duelRival)].color), 255};
                            auto r = stencil(44, {255, 255, 255, 255}, rc);
                            r.align = Align::Center, r.glow = alpha(rc, .8f);
                            const std::string from = seatFrom[i] >= 0
                                ? tr("P{}", (size_t(seatFrom[i]) < lobbySeats.size() ? lobbySeats[size_t(seatFrom[i])] : size_t(seatFrom[i])) + 1)
                                : duelState ? std::string(duel::rivals()[size_t(duelRival)].name) : std::string();
                            text(640, 300, from + ": " + tr(duel::attackName(fx.kind)) + "!", r);
                        }
                        if (seatArmed[i] > 0) {
                            const float pulse = .6f + .4f * std::abs(std::sin(ui * 6));
                            auto a = stencil(34, {255, 255, 255, 255}, {120, 220, 255, 255});
                            a.glow = alpha(ink::power, .7f * pulse);
                            if (multiMode == MultiMode::Battle) {
                                // What is in hand, the next throw first.
                                text(46, 352, tr("STAR POWER THROWS"), body(20, ink::dim));
                                for (int k = 0; k < seatArmed[i] && k < 2; ++k) {
                                    auto h = stencil(k ? 26 : 34, {255, 255, 255, 255});
                                    if (k == 0)
                                        h.glow = alpha(ink::power, .7f * pulse);
                                    else
                                        h.top = h.bottom = ink::dim;
                                    text(46, 382 + float(k) * 44, tr(duel::attackName(seatHand[i][size_t(k)])), h);
                                }
                            } else
                                text(46, 352, tr("ATTACK READY x{}", seatArmed[i]), a);
                        }
                        if (time - seatThrownAt[i] < 2 && seatThrown[i] != duel::Attack::None) {
                            auto t = stencil(40, {200, 255, 120, 255}, {60, 160, 40, 255});
                            t.align = Align::Center, t.glow = alpha(ink::acid, .6f);
                            text(640, 240, tr("YOU THREW {}!", tr(duel::attackName(seatThrown[i]))), t);
                        }
                    }
                    if (multi->isOut(i)) {
                        // Out: the board goes dark until a bandmate's star power brings them back.
                        rect(0, 0, W, H, {0, 0, 0, 170});
                        auto o = stencil(110, {255, 90, 80, 255}, {120, 10, 10, 255});
                        o.align = Align::Center, o.glow = alpha(ink::blood, .8f);
                        text(640, 250, tr("OUT"), o);
                        auto w = marker(34, ink::white, -2);
                        w.align = Align::Center;
                        text(640, 400, tr(multiMode == MultiMode::Battle ? (duelPvp ? "knocked out of the duel" : "knocked out of the battle")
                                          : versusKO ? "knocked out: watch the rest"
                                          : multiMode == MultiMode::BandDuel ? "a bandmate's attack brings you back"
                                                                             : "a bandmate's star power brings you back"),
                             w);
                    }
                    // A compact HUD: at a quarter of the screen the full one does
                    // not fit, and what matters mid-song is score, streak and how
                    // close the meter is to the floor.
                    {
                        // The whole column sits below the shared song bar, which
                        // is drawn once at screen level further down: in
                        // quadrants a pane's first 90 units land under it.
                        auto tag = stencil(26, ink::chrome, ink::steel);
                        text(46, 190, "P" + std::to_string((i < lobbySeats.size() ? lobbySeats[i] : i) + 1), tag);
                        text(46, 224, std::to_string(int(p.score)), stencil(44));
                        text(46, 274, tr("{} streak", p.combo),
                             marker(24, p.combo ? ink::acid : ink::dim, -3));
                        const int judged = p.hits + p.misses;
                        text(46, 306, tr("{}% hit", judged ? p.hits * 100 / judged : 100),
                             body(20, ink::faint));
                        sticker(1150, 200, 44, 9, p.powerActive ? ink::power : ink::blood,
                                "x" + std::to_string(p.multiplier()));
                        ledMeter(980, 258, 200, 16, 12, float(p.power), p.powerActive, ui);
                        rockMeter(1218, 300, 26, 300, float(p.meter), ui, p.inRed());
                    }
                    // How the last note landed. Sized up from single player's
                    // because a pane is drawn at half scale or less.
                    if (settings.hitRatings && p.lastTierAt > -1e8) {
                        const float pop = decay(time - p.lastTierAt, .45);
                        if (pop > 0) {
                            static const char *const names[4] = {"", "GOOD", "GREAT", "PERFECT"};
                            const SDL_Color tint = p.lastTier == 3   ? SDL_Color{255, 214, 84, 255}
                                                   : p.lastTier == 2 ? ink::acid
                                                                     : SDL_Color{170, 176, 190, 255};
                            auto j = stencil(44 + 18 * pop, tint, mix(tint, SDL_Color{30, 30, 36, 255}, .5f));
                            j.align = Align::Center;
                            j.glow = alpha(tint, .55f * pop), j.glowSpread = 1.2f;
                            text(640, 428 - 26 * pop, names[p.lastTier], j);
                            // Which side of the beat it fell on, so a loose hit
                            // is correctable rather than mysterious.
                            if (p.lastTier < 3) {
                                const float span = 190;
                                const float off = std::clamp(float(p.lastError / p.window), -1.0f, 1.0f);
                                rect(640 - span / 2, 500, span, 3, alpha(SDL_Color{120, 126, 142, 255}, pop * .8f));
                                rect(640 + off * span / 2 - 3, 492, 6, 19, alpha(tint, pop));
                                auto l = body(21, alpha(SDL_Color{170, 176, 190, 255}, pop * .9f));
                                l.align = Align::Center;
                                text(640, 516, tr(p.lastError < 0 ? "EARLY" : "LATE"), l);
                            }
                        }
                    }
                    // Streak and star-power shouts, this player's own.
                    if (seatCalloutAt[i] > 0 && ui - seatCalloutAt[i] < 1.4) {
                        const float t = float((ui - seatCalloutAt[i]) / 1.4);
                        const float pop = 1 + .45f * std::pow(1 - std::min(t * 4, 1.0f), 3.0f);
                        auto c = stencil(62 * pop, ink::acid, {255, 210, 40, 255});
                        c.align = Align::Center, c.glow = alpha(ink::acid, .7f * (1 - t)), c.glowSpread = 1.3f;
                        c.top = alpha(c.top, std::min(1.0f, (1 - t) * 3));
                        c.bottom = alpha(c.bottom, std::min(1.0f, (1 - t) * 3));
                        text(640, 182 - 30 * t, seatCallout[i], c);
                    }
                    look::clearViewport();
                }
                look::setPalette(size_t(settings.palette)); // back to player one's for the menus
                // Dividers, drawn full screen so they are one clean line rather
                // than two half-lines meeting at a seam.
                if (!stageOnly) {
                    const SDL_Color seam{20, 20, 24, 235};
                    if (n == 2)
                        rect(W / 2 - 2, 0, 4, H, seam);
                    else if (n > 2) {
                        rect(W / 2 - 2, 0, 4, H, seam);
                        rect(0, H / 2 - 2, W, 4, seam);
                    }
                }
                // The song is the one thing everyone shares, so it is named once
                // for the room rather than repeated on all four boards. It sits
                // on the screen, not in a pane: with two players that lands in
                // the empty band above the panes, and with four it rides over
                // the top of the boards, which is why the per-player columns
                // start below it.
                if (screen == Screen::Playing || screen == Screen::Countdown) {
                    rect(0, 0, W, 78, {8, 8, 11, 170});
                    tape(250, 40, 440, 54, -1.5f);
                    {
                        auto s = marker(26, ink::marker, -1.5f);
                        s.align = Align::Center, s.maxWidth = 380;
                        text(250, 24, plainTitle(song->name), s);
                    }
                    text(500, 30, song->artist, body(17, ink::dim));
                    {
                        auto t = body(21, ink::dim);
                        t.align = Align::Right;
                        text(1252, 18, timeText(audio.position()) + " / " + timeText(audio.duration()), t);
                    }
                    const float progress =
                        float(std::clamp(audio.position() / std::max(1.0, audio.duration()), 0.0, 1.0));
                    rect(976, 54, 276, 3, {60, 62, 74, 255});
                    rect(976, 54, 276 * progress, 3, ink::chrome);
                    glow(976 + 276 * progress, 55, 26, 26, alpha(ink::blood, .9f));
                }

                if (duelPvp && n == 2 && (screen == Screen::Playing || screen == Screen::Countdown)) {
                    // The duel gauge between the two boards: each side its player's colour, the
                    // needle leaning to whoever has the fuller rock meter.
                    const size_t sa = lobbySeats.size() > 0 ? lobbySeats[0] : 0, sb = lobbySeats.size() > 1 ? lobbySeats[1] : 1;
                    static const SDL_Color seatInk[4] = {{72, 186, 96, 255}, {226, 72, 60, 255}, {250, 196, 48, 255}, {70, 138, 226, 255}};
                    const SDL_Color ca = seatInk[sa % 4], cb = seatInk[sb % 4];
                    const float gx = 640, gy = 160, r = 60;
                    // A shield of cream paper with a dark rim.
                    quad({gx - 104, 84}, {gx + 104, 84}, {gx + 80, 196}, {gx - 80, 196}, {10, 9, 8, 230});
                    quad({gx - 98, 89}, {gx + 98, 89}, {gx + 76, 191}, {gx - 76, 191}, ink::paper);
                    // The dial: twelve ticks a side.
                    for (int k = 0; k < 24; ++k) {
                        const float a0 = 3.14159265f * (1 + float(k) / 24), a1 = 3.14159265f * (1 + float(k + 1) / 24);
                        const SDL_Color c = k < 12 ? ca : cb;
                        quad({gx + std::cos(a0) * r, gy + std::sin(a0) * r}, {gx + std::cos(a1) * r, gy + std::sin(a1) * r},
                             {gx + std::cos(a1) * (r - 16), gy + std::sin(a1) * (r - 16)},
                             {gx + std::cos(a0) * (r - 16), gy + std::sin(a0) * (r - 16)}, k % 2 ? mix(c, {255, 255, 255, 255}, .2f) : c);
                    }
                    const auto &pa = (*multi)[0], &pb = (*multi)[1];
                    static float shown = 0; // eased, so the needle swings rather than jumps
                    const float balance = std::clamp(float(pa.meter - pb.meter), -1.0f, 1.0f);
                    shown += (balance - shown) * .12f;
                    const float ang = 3.14159265f * (1.5f - shown * .45f);
                    thickLine(gx, gy, gx + std::cos(ang) * (r - 4), gy + std::sin(ang) * (r - 4), 4, ink::marker);
                    disc(gx, gy, 8, 8, ink::marker, ink::pencil, 16);
                    auto vs = stencil(20, ink::marker);
                    vs.align = Align::Center, vs.outlineWidth = 0;
                    text(gx, gy + 10, tr("VS"), vs);
                    auto pl = stencil(16, ink::paper);
                    pl.align = Align::Center;
                    text(gx - 170, 162, "P" + std::to_string(sa + 1), pl);
                    text(gx + 170, 162, "P" + std::to_string(sb + 1), pl);
                    // Each side's attacks in hand, as slots beside the gauge.
                    for (size_t side = 0; side < 2; ++side)
                        for (int k = 0; k < 2; ++k) {
                            const bool full = k < seatArmed[side];
                            const float sx = side == 0 ? gx - 150 - float(k) * 40 : gx + 150 + float(k) * 40, sy = 140;
                            rect(sx - 16, sy - 16, 32, 32, {10, 9, 8, 220});
                            rect(sx - 13, sy - 13, 26, 26, full ? (side == 0 ? ca : cb) : SDL_Color{60, 55, 48, 255});
                            if (full) {
                                static const char *const glyph[] = {"", "L", "O", "B", "S"};
                                auto g = stencil(18, ink::paperLight);
                                g.align = Align::Center, g.outlineWidth = 0;
                                text(sx, sy - 12, glyph[int(seatHand[side][size_t(k)])], g);
                            }
                        }
                }
                if ((multi->band || duelState) && (screen == Screen::Playing || screen == Screen::Countdown)) {
                    // The band's one meter along the bottom; in a duel, pulling against the rival's.
                    const float bw = 560, x0 = 640 - bw / 2, y0 = H - 40;
                    rect(x0 - 12, y0 - 30, bw + 24, 62, {10, 10, 14, 215});
                    const float bm = float(multi->bandMeter());
                    const std::string bandLabel = careerRun && !career.band.empty() ? career.band : std::string(tr("THE BAND"));
                    auto nm = body(16, ink::white);
                    nm.maxWidth = duelState ? 260 : 540;
                    if (duelState) {
                        const auto &rv = duel::rivals()[size_t(duelRival)];
                        const SDL_Color rc{Uint8(rv.color >> 16), Uint8(rv.color >> 8), Uint8(rv.color), 255};
                        const float rw = float(duelState->rivalMeter);
                        rect(x0, y0 - 6, (bw / 2 - 8) * bm, 14, ink::acid);
                        rect(640 + 8 + (bw / 2 - 8) * (1 - rw), y0 - 6, (bw / 2 - 8) * rw, 14, rc);
                        text(x0, y0 - 28, bandLabel, nm);
                        nm.align = Align::Right;
                        text(x0 + bw, y0 - 28, rv.name, nm);
                        auto vs = stencil(24, {255, 196, 60, 255}, {206, 26, 20, 255});
                        vs.align = Align::Center;
                        text(640, y0 - 12, "VS", vs);
                    } else {
                        const bool red = bm < Session::meterRed;
                        rect(x0, y0 - 6, bw, 14, {50, 45, 40, 255});
                        rect(x0, y0 - 6, bw * float(MultiSession::bandFloor), 14, {120, 20, 20, 255});
                        rect(x0, y0 - 6, bw * bm, 14, red ? ink::blood : bm > Session::meterGreen ? ink::acid : SDL_Color{255, 196, 40, 255});
                        text(x0, y0 - 28, bandLabel + "  /  " + tr("BAND METER"), nm);
                    }
                    if (multi->savedAt > -1e8 && time - multi->savedAt < 2) {
                        const float t = float((time - multi->savedAt) / 2);
                        auto sv = stencil(72, {255, 255, 255, 255}, ink::power);
                        sv.align = Align::Center, sv.glow = alpha(ink::power, .8f * (1 - t));
                        text(640, 320 - 30 * t, tr("SAVED!"), sv);
                    }
                }
                if (screen == Screen::Countdown && stageOnly) {
                    // The boss walks on: name, title and a word for the band.
                    const auto &rv = duel::rivals()[size_t(duelRival)];
                    const SDL_Color rc{Uint8(rv.color >> 16), Uint8(rv.color >> 8), Uint8(rv.color), 255};
                    const float a = std::min(1.0f, float(ui - countdownAt) * 3);
                    rect(0, 470, W, 170, {0, 0, 0, Uint8(170 * a)});
                    auto big = stencil(70, {255, 255, 255, Uint8(255 * a)}, alpha(rc, a));
                    big.align = Align::Center, big.glow = alpha(rc, .8f * a);
                    text(640, 478, rv.name, big);
                    auto ti = marker(26, alpha({189, 179, 160, 255}, a), -1);
                    ti.align = Align::Center;
                    text(640, 556, tr(rv.title), ti);
                    auto q = body(20, alpha(ink::white, a));
                    q.align = Align::Center;
                    text(640, 598, std::string("\"") + tr(rv.taunt) + "\"", q);
                }
                if (screen == Screen::Countdown) {
                    rect(0, 0, W, H, {5, 5, 8, Uint8(stageOnly ? 40 : 120)});
                    const double left = std::max(0.0, 3 - (ui - countdownAt));
                    const float beat = float(std::ceil(left) - left); // 0 at each new number
                    const float pop = 1 + .35f * decay(beat, .35);
                    auto s = stencil(150 * pop, ink::chrome, {150, 40, 40, 255});
                    s.align = Align::Center, s.glow = alpha(ink::blood, .85f), s.glowSpread = 1.25f;
                    text(640, 232 - 150 * (pop - 1) * .5f, std::to_string(std::max(1, int(std::ceil(left)))), s);
                    auto ready = marker(30, {189, 179, 160, 255}, -3);
                    ready.align = Align::Center;
                    if (!stageOnly)
                        text(640, 430, tr("get ready"), ready);
                }
                if (screen == Screen::Paused) {
                    rect(0, 0, W, H, {5, 5, 8, 238});
                    auto heading = stencil(84, ink::chrome, {116, 122, 138, 255});
                    heading.align = Align::Center;
                    heading.glow = alpha(ink::blood, .8f), heading.glowSpread = 1.2f;
                    text(640, 40, tr("PAUSED"), heading);
                    menu(640, 300, 62, {tr("RESUME"), tr("RESTART"), tr("QUIT TO SONG LIST")}, pauseRow, ui, 560, 34);
                    hints({{glyphAccept, tr("SELECT")}, {glyphBack, tr("RESUME")}});
                } else if (screen == Screen::Results) {
                    const bool together = multiMode == MultiMode::Band || multiMode == MultiMode::BandDuel;
                    if (stageOnly) {
                        // The stage stays in view: a strip at the top, the cards along the bottom.
                        for (int i = 0; i < 14; ++i)
                            rect(0, float(i) * 10, W, 10, {12, 10, 9, Uint8(220 - i * 15)});
                        for (int i = 0; i < 12; ++i)
                            rect(0, 420 + float(i) * 10, W, 10, {12, 10, 9, Uint8(i * 18)});
                        rect(0, 540, W, H - 540, {12, 10, 9, 210});
                    } else {
                        concertHall(ui, ui * 2.1);
                        rect(0, 0, W, H, {14, 12, 10, 175});
                    }
                    // The heading: who won, or how the band did.
                    std::string title = tr("FINAL STANDINGS"), tagline = tr(versusKO ? "fail out and you're done" : "who rocked hardest");
                    if (multiMode == MultiMode::Battle && battleWinner >= 0) {
                        const size_t w = size_t(battleWinner);
                        title = tr("PLAYER {} WINS!", (w < lobbySeats.size() ? lobbySeats[w] : w) + 1);
                        tagline = tr(duelPvp ? "won the duel" : "last one standing");
                    } else if (multiMode == MultiMode::BandDuel) {
                        const auto &rv = duel::rivals()[size_t(duelRival)];
                        title = tr(duelOutcome > 0 ? "VICTORY!" : "DEFEAT");
                        tagline = duelOutcome > 0 ? tr("The band beat {}", rv.name) : tr("{} wins this one. Throw more attacks!", rv.name);
                    } else if (multiMode == MultiMode::Band) {
                        title = tr(multi->bandFailed ? "BOOED OFF" : "GIG DONE");
                        tagline = tr(multi->bandFailed ? "everyone has to play" : "band stars: the average of everyone's");
                    }
                    {
                        auto h = stencil(60);
                        h.maxWidth = 720;
                        text(64, 28, title, h);
                        const float after = 64 + std::min(720.0f, measure(title, Face::Stencil, 60)) + 22;
                        auto t = marker(22, ink::acid, -4);
                        t.maxWidth = 1216 - after;
                        text(after, 52, tagline, t);
                        auto l = body(16, ink::dim);
                        l.maxWidth = 760;
                        text(66, 100, plainTitle(song->name) + (song->artist.empty() ? std::string() : "  \xC2\xB7  " + song->artist), l);
                    }
                    if (multiMode == MultiMode::Band && !multi->bandFailed) {
                        // The band's stars, big, top right.
                        for (int k = 0; k < 5; ++k)
                            star(1028 + float(k) * 42, 112, 17, 0, k < bandStarsNow ? SDL_Color{255, 196, 40, 255} : SDL_Color{70, 63, 55, 255},
                                 {18, 18, 22, 255});
                    }
                    static const SDL_Color seatInk[4] = {{72, 186, 96, 255}, {226, 72, 60, 255}, {250, 196, 48, 255}, {70, 138, 226, 255}};
                    static const char *const places[4] = {"1st", "2nd", "3rd", "4th"};
                    static const SDL_Color placeInk[4] = {{214, 150, 20, 255}, {120, 124, 134, 255}, {170, 104, 52, 255}, {120, 111, 98, 255}};
                    auto board = multi->standings();
                    if (versusKO) {
                        // Knockout: those still standing first, then by score.
                        std::stable_sort(board.begin(), board.end(), [&](const auto &a, const auto &b) {
                            return std::make_tuple(!multi->isOut(a.player), a.score) > std::make_tuple(!multi->isOut(b.player), b.score);
                        });
                        for (size_t r = 0; r < board.size(); ++r)
                            board[r].rank = int(r) + 1;
                    }
                    if (multiMode == MultiMode::Battle) {
                        // A battle is won by staying in: the winner, those still standing, then the knocked out.
                        std::stable_sort(board.begin(), board.end(), [&](const auto &a, const auto &b) {
                            auto key = [&](const MultiSession::Standing &s) {
                                return std::make_tuple(int(s.player) == battleWinner, !multi->isOut(s.player), (*multi)[s.player].meter, s.score);
                            };
                            return key(a) > key(b);
                        });
                        for (size_t r = 0; r < board.size(); ++r)
                            board[r].rank = int(r) + 1;
                    }
                    const size_t count = board.size();
                    const float gap = 18, cw = std::min(300.0f, (1136 - gap * float(count - 1)) / float(count));
                    const float left = 640 - (cw * float(count) + gap * float(count - 1)) / 2;
                    int mvp = 0; // the band's top score
                    for (size_t r = 0; r < count; ++r)
                        if (board[r].score > board[size_t(mvp)].score)
                            mvp = int(r);
                    for (size_t r = 0; r < count; ++r) {
                        const auto &row = board[r];
                        const auto &p = (*multi)[row.player];
                        const size_t seat = row.player < lobbySeats.size() ? lobbySeats[row.player] : row.player;
                        const bool first = !together && row.rank == 1;
                        const bool compact = stageOnly;
                        // A podium: the winner's card stands taller.
                        const float x = left + float(r) * (cw + gap);
                        const float y = compact ? 452 : together ? 150 : first ? 142 : 186;
                        const float h = compact ? 228 : together ? 470 : 650 - y - 22;
                        const bool out = multi->isOut(row.player);
                        // Cards slide up one after another.
                        const float in = std::clamp(float(now() - screenChangedAt) * 3 - float(r) * .35f, 0.0f, 1.0f);
                        const float yy = y + (1 - in * in * (3 - 2 * in)) * 60;
                        const Uint8 a = Uint8(255 * in);
                        if (!a)
                            continue;
                        card(x, yy, cw, h, out ? SDL_Color{214, 206, 188, 255} : first ? ink::paperLight : ink::paper);
                        rect(x, yy, cw, 10, seatInk[seat % 4]);
                        float cy = yy + 22;
                        if (!together) {
                            auto pl = marker(compact ? 30 : first ? 52 : 40, placeInk[std::min(row.rank, 4) - 1], -4);
                            text(x + 18, cy - 6, tr(places[std::min(row.rank, 4) - 1]), pl);
                            cy += compact ? 34 : first ? 58 : 46;
                        } else if (int(r) == mvp && count > 1 && !compact)
                            tag(x + cw - 44, yy + 34, tr("MVP"), ink::blood, 6);
                        if (first && !compact)
                            sticker(x + cw - 40, yy + 46, 30, 12, {255, 196, 40, 255}, tr("WIN"));
                        if (out)
                            tag(x + cw - 40, yy + 40, tr("KO"), ink::blood, -8);
                        auto who = stencil(compact ? 18 : 22, ink::marker);
                        who.outlineWidth = 0;
                        text(x + 18, cy, tr("PLAYER {}", seat + 1), who);
                        cy += compact ? 24 : 30;
                        text(x + 18, cy, std::string(tr(p.track->instrument)) + "  \xC2\xB7  " + tr(difficultyName(p.track->difficulty)),
                             body(13, ink::pencil));
                        cy += compact ? 22 : 30;
                        {
                            // The score, as big as the card allows.
                            const std::string sc = grouped(int(row.score));
                            auto v = stencil(compact ? 30 : first ? 46 : 38, ink::marker);
                            v.outlineWidth = 0;
                            v.size = fitSize(sc, v, cw - 36);
                            text(x + 18, cy, sc, v);
                            cy += v.size + (compact ? 10 : 16);
                        }
                        const int stars = together ? seatStars[row.player] : starsFor(row.accuracy, out);
                        for (int k = 0; k < 5; ++k)
                            star(x + 30 + float(k) * (compact ? 26 : 32), cy + 10, compact ? 10 : 13, 0,
                                 k < stars ? SDL_Color{255, 196, 40, 255} : SDL_Color{196, 186, 166, 255}, {58, 53, 46, 255});
                        cy += compact ? 30 : 42;
                        if (compact) {
                            text(x + 18, cy, tr("{}% hit", int(row.accuracy * 100)) + "   " + tr("{} streak", row.maxCombo), body(13, ink::pencil));
                            continue;
                        }
                        // Accuracy as a bar, then the streak and notes.
                        dashed(x + 18, x + cw - 18, cy);
                        cy += 16;
                        text(x + 18, cy, tr("notes hit"), body(13, ink::pencil));
                        auto pc = stencil(18, ink::marker);
                        pc.outlineWidth = 0, pc.align = Align::Right;
                        text(x + cw - 18, cy - 4, std::to_string(int(row.accuracy * 100)) + "%", pc);
                        cy += 24;
                        rect(x + 18, cy, cw - 36, 8, {214, 204, 184, 255});
                        rect(x + 18, cy, (cw - 36) * float(std::clamp(row.accuracy, 0.0, 1.0)), 8, seatInk[seat % 4]);
                        cy += 24;
                        const std::pair<const char *, std::string> stats[] = {
                            {"best streak", std::to_string(row.maxCombo)},
                            {"notes", std::to_string(p.hits) + " / " + std::to_string(p.state.size())},
                            {"misses", std::to_string(row.misses)}};
                        for (const auto &[label, value] : stats) {
                            if (cy > yy + h - 34)
                                break;
                            text(x + 18, cy, tr(label), body(13, ink::pencil));
                            auto v = body(15, ink::marker);
                            v.align = Align::Right;
                            text(x + cw - 18, cy - 1, value, v);
                            cy += 24;
                        }
                        if (row.fullCombo && p.hits > 0)
                            sticker(x + cw - 42, yy + h - 40, 28, -10, {255, 196, 40, 255}, "FC");
                        // Bragging rights, each to whoever led that column alone or tied, unless everyone did.
                        if (count > 1) {
                            auto leads = [&](auto value, bool low) {
                                int best = 0, tied = 0;
                                for (size_t k = 0; k < count; ++k) {
                                    const auto v = value(board[k]);
                                    if (k == 0 || (low ? v < best : v > best))
                                        best = v;
                                }
                                for (size_t k = 0; k < count; ++k)
                                    tied += value(board[k]) == best;
                                return value(row) == best && tied < int(count);
                            };
                            std::vector<std::string> brag;
                            if (leads([](const MultiSession::Standing &s) { return int(s.accuracy * 1000); }, false))
                                brag.push_back(tr("SHARPEST"));
                            if (leads([](const MultiSession::Standing &s) { return s.maxCombo; }, false))
                                brag.push_back(tr("STREAK KING"));
                            if (leads([](const MultiSession::Standing &s) { return s.misses; }, true))
                                brag.push_back(tr("CLEANEST"));
                            // Laid out left to right along the bottom, wrapping upward, clear of the FC sticker.
                            float bx = x + 18, by = yy + h - 30;
                            const float right = x + cw - (row.fullCombo && p.hits > 0 ? 84 : 14);
                            for (size_t b = 0; b < brag.size(); ++b) {
                                const float tw = measure(brag[b], Face::Stencil, 13, 1) + 20;
                                if (bx + tw > right && bx > x + 18)
                                    bx = x + 18, by -= 28;
                                tag(bx + tw / 2, by, brag[b],
                                    b == 0 ? SDL_Color{58, 53, 46, 255} : b == 1 ? ink::blood : SDL_Color{48, 110, 80, 255},
                                    b % 2 ? 4.f : -4.f);
                                bx += tw + 8;
                            }
                        }
                    }
                    hints({{glyphAccept, tr("PLAY AGAIN")},
                           {glyphBack, tr(careerRun ? "CAREER" : battleRun && !lobbyFirst ? "BATTLES" : "SONG LIST")}},
                          58, 680);
                }
                if (!message.empty())
                    text(60, H - 28, message, marker(22, messageInk(), -1));
            } else if (session && song) {
                double time = screen == Screen::Playing ? songTime() : frozen;
                // The stage, unless the song's own video is playing in its place.
                if (settings.stage && !video.active()) {
                    stage::Cues cues;
                    cues.time = time;
                    cues.beat = song->tickAt(time) / song->resolution;
                    cues.combo = session->combo, cues.multiplier = session->multiplier();
                    cues.hits = session->hits, cues.misses = session->misses;
                    cues.power = session->powerActive, cues.failed = session->failed;
                    cues.meter = session->meter, cues.meterRed = Session::meterRed;
                    cues.held = frets;
                    cues.venue = careerRun && careerTier < career.tiers.size() ? career.tiers[careerTier].venue : -1;
                    dress(cues, nullptr);
                    if (duelState) {
                        cues.rival = duelRival, cues.rivalColor = duel::rivals()[size_t(duelRival)].color;
                        cues.rivalHurtAt = duelState->thrownAt, cues.rivalStrikeAt = duelState->receivedAt;
                        cues.outcome = duelOutcome;
                        if (duelOutcome && screen == Screen::Results) // keep the celebration moving
                            cues.time = ui, cues.beat = ui * 2.2, cues.rivalHurtAt = cues.rivalStrikeAt = -1e9;
                    }
                    stage::draw(cues);
                } else {
                    wall(ui, session->powerActive ? ink::power : ink::crt);
                    backdrop(time - settings.videoMs / 1000);
                }
                // A rival's attack bends the highway: mirrored, or the notes rushing in.
                Settings looks = settings;
                if (duelState && duelState->suffering(duel::Attack::Lefty, time))
                    looks.lefty = !looks.lefty;
                if (duelState && duelState->suffering(duel::Attack::Speed, time))
                    looks.travel *= .55;
                highway(*song, *session, looks, time - settings.videoMs / 1000, frets, ui);
                if (duelState) {
                    const auto &rv = duel::rivals()[size_t(duelRival)];
                    const SDL_Color rc = {Uint8(rv.color >> 16), Uint8(rv.color >> 8), Uint8(rv.color), 255};
                    const auto &fx = duelState->onPlayer;
                    // Blackout: the far end of the board goes dark, with a flicker.
                    if (duelState->suffering(duel::Attack::Blackout, time)) {
                        const Uint8 a = Uint8(250 - 20 * std::abs(std::sin(ui * 23)));
                        rect(462, 140, 356, 200, {4, 4, 6, a});
                        quad({438, 340}, {842, 340}, {880, 470}, {400, 470}, {4, 4, 6, a}, {4, 4, 6, a}, {4, 4, 6, 0},
                             {4, 4, 6, 0});
                    }
                    // Broken string: the dead fret, and how many presses mend it.
                    if (duelState->suffering(duel::Attack::String, time)) {
                        const int lane = looks.lefty ? 4 - fx.lane : fx.lane;
                        const float x = 640 + (lane - 2) * 116.5f;
                        thickLine(x - 34, 566, x + 34, 634, 9, ink::blood);
                        thickLine(x + 34, 566, x - 34, 634, 9, ink::blood);
                        auto n = stencil(30, {255, 255, 255, 255}, {255, 120, 120, 255});
                        n.align = Align::Center;
                        text(x, 512, tr("{}x", fx.presses), n);
                    }
                    // The tug of war at the top: band against rival.
                    const float pw = float(session->meter), rw = float(duelState->rivalMeter);
                    rect(480, 14, 320, 40, {10, 10, 14, 200});
                    rect(484, 20, 152 * pw, 12, ink::acid);
                    rect(644 + 152 * (1 - rw), 20, 152 * rw, 12, rc);
                    auto nm = body(15, ink::white);
                    nm.maxWidth = 150;
                    text(484, 34, career.band.empty() ? std::string(tr("YOU")) : career.band, nm);
                    nm.align = Align::Right;
                    text(796, 34, rv.name, nm);
                    auto vs = stencil(22, {255, 196, 60, 255}, {206, 26, 20, 255});
                    vs.align = Align::Center;
                    text(640, 16, "VS", vs);
                    // Attacks: armed in hand, thrown, and received.
                    if (duelState->armed > 0) {
                        const float pulse = .6f + .4f * std::abs(std::sin(ui * 6));
                        auto a = stencil(26, {255, 255, 255, 255}, {120, 220, 255, 255});
                        a.glow = alpha(ink::power, .7f * pulse);
                        text(940, 440, tr("ATTACK READY x{}", duelState->armed), a);
                    }
                    if (time - duelState->thrownAt < 2.2) {
                        auto t = stencil(34, {200, 255, 120, 255}, {60, 160, 40, 255});
                        t.align = Align::Center, t.glow = alpha(ink::acid, .6f);
                        text(640, 96, tr("YOU THREW {}!", tr(duel::attackName(duelState->thrown))), t);
                    }
                    if (time < fx.until && fx.kind != duel::Attack::None) {
                        auto r = stencil(30, {255, 255, 255, 255}, rc);
                        r.align = Align::Center, r.glow = alpha(rc, .8f);
                        text(640, 96, tr("{}: {}!", rv.name, tr(duel::attackName(fx.kind))), r);
                        const float left = float((fx.until - time) / (fx.until - fx.from));
                        rect(540, 134, 200 * left, 5, rc);
                    }
                    // The rival walks on: name, title and a word for the band.
                    if (time < 5.5) {
                        const float in = std::min(1.0f, float(time) * 3), out = std::min(1.0f, float(5.5 - time) * 2);
                        const float a = in * out;
                        rect(0, 250, W, 170, {0, 0, 0, Uint8(170 * a)});
                        auto big = stencil(64, {255, 255, 255, Uint8(255 * a)}, alpha(rc, a));
                        big.align = Align::Center, big.glow = alpha(rc, .8f * a);
                        text(640, 262, rv.name, big);
                        auto ti = marker(26, alpha({189, 179, 160, 255}, a), -1);
                        ti.align = Align::Center;
                        text(640, 336, tr(rv.title), ti);
                        auto q = body(20, alpha(ink::white, a));
                        q.align = Align::Center;
                        text(640, 378, std::string("\"") + tr(rv.taunt) + "\"", q);
                    }
                }
                // Call the timing. A hit that the game cannot tell you was tight is a
                // hit that feels the same as one scraped in at the edge of the window,
                // which is why landing notes read as mushy.
                if (settings.hitRatings && session->lastTierAt > -1e8) {
                    const float pop = decay(time - session->lastTierAt, .45);
                    if (pop > 0) {
                        static const char *const names[4] = {"", "GOOD", "GREAT", "PERFECT"};
                        const SDL_Color tint = session->lastTier == 3 ? SDL_Color{255, 214, 84, 255}
                                               : session->lastTier == 2 ? ink::acid
                                                                        : SDL_Color{170, 176, 190, 255};
                        auto s = stencil(30 + 14 * pop, tint, mix(tint, SDL_Color{30, 30, 36, 255}, .5f));
                        s.align = Align::Center;
                        s.glow = alpha(tint, .55f * pop), s.glowSpread = 1.2f;
                        text(640, 432 - 24 * pop, tr(names[session->lastTier]), s);
                        // Anything short of perfect also says which side of the beat you
                        // were on, so the miss is correctable rather than mysterious.
                        if (session->lastTier < 3) {
                            const float span = 150;
                            const float off =
                                std::clamp(float(session->lastError / session->window), -1.0f, 1.0f);
                            rect(640 - span / 2, 494, span, 2, alpha(SDL_Color{120, 126, 142, 255}, pop * .8f));
                            rect(640 + off * span / 2 - 2, 488, 4, 14, alpha(tint, pop));
                            auto l = body(15, alpha(SDL_Color{170, 176, 190, 255}, pop * .9f));
                            l.align = Align::Center;
                            text(640, 506, tr(session->lastError < 0 ? "EARLY" : "LATE"), l);
                        }
                    }
                }
                // Song label on a strip of tape, as if written on the CD case.
                tape(250, 52, 450, 60, -1.5f);
                {
                    auto s = marker(28, ink::marker, -1.5f);
                    s.align = Align::Center, s.maxWidth = 390;
                    text(250, 34, plainTitle(song->name), s);
                }
                text(46, 96, song->artist + "  /  " + tr(session->track->instrument) + " " +
                                 tr(difficultyName(session->track->difficulty)),
                     body(17, ink::dim));
                // Not in a duel: the tug of war and the rival's call-outs use that space.
                if (settings.lyrics && !song->lyrics.empty() && !duelState) {
                    // The phrase being sung, lit up to the syllable, on a dark band
                    // over the far end of the board; between phrases, the next one
                    // shows dimmed a moment before it starts.
                    const double lt = time - settings.videoMs / 1000;
                    const LyricPhrase *phrase = nullptr;
                    bool upcoming = false;
                    for (const auto &ph : song->lyrics) {
                        if (ph.startTime - .05 <= lt && lt < ph.endTime) {
                            phrase = &ph;
                            break;
                        }
                        if (ph.startTime > lt) {
                            if (ph.startTime - lt < 1.5)
                                phrase = &ph, upcoming = true;
                            break;
                        }
                    }
                    if (phrase) {
                        const std::string line = phrase->line();
                        const size_t sung = upcoming ? 0 : phrase->sungBytes(lt);
                        float size = 30;
                        const float widest = 720;
                        if (const float w = measure(line, Face::Body, size); w > widest)
                            size = std::max(16.0f, size * widest / w);
                        const float w = measure(line, Face::Body, size), x = 640 - w / 2;
                        rect(x - 18, 100, w + 36, size + 16, {0, 0, 0, 150});
                        const std::string done = line.substr(0, sung), rest = line.substr(sung);
                        auto litStyle = body(size, ink::acid);
                        litStyle.glow = alpha(ink::acid, .5f);
                        if (!done.empty())
                            text(x, 106, done, litStyle);
                        if (!rest.empty())
                            text(x + measure(done, Face::Body, size), 106, rest,
                                 body(size, upcoming ? ink::faint : SDL_Color{232, 234, 240, 255}));
                    }
                }
                {
                    auto t = body(19, ink::dim);
                    t.align = Align::Right;
                    text(1236, 30, timeText(audio.position()) + " / " + timeText(audio.duration()), t);
                }
                const float progress = float(std::clamp(audio.position() / std::max(1.0, audio.duration()), 0.0, 1.0));
                rect(960, 66, 276, 3, {60, 62, 74, 255});
                rect(960, 66, 276 * progress, 3, ink::chrome);
                glow(960 + 276 * progress, 67, 26, 26, alpha(ink::blood, .9f));
                // The read-outs are bolted to an amp faceplate rather than floating on
                // the wall. Unanchored text sitting in the dark is what makes a HUD
                // read as debug output with a nice font; a panel gives the numbers a
                // surface, a shadow and a shared light.
                plate(38, 158, 252, 330);
                // Engraved rules, cut into the panel: a dark score with a lit lower
                // lip, the way a stamped line catches light from above.
                auto engrave = [](float y) {
                    rect(62, y, 204, 1, {0, 0, 0, 150});
                    rect(62, y + 1, 204, 1, {176, 180, 192, 42});
                };
                text(62, 186, tr("SCORE"), stencil(20, ink::dim, ink::faint));
                {
                    // Shrink long scores to the plate rather than running off it, and
                    // keep them centred on the same line.
                    const std::string value = std::to_string(int(session->score));
                    const float size = fitSize(value, stencil(62), 204);
                    const float pop = 1 + .12f * decay(ui - scorePopAt, .22);
                    auto s = stencil(size * pop);
                    if (session->powerActive)
                        s.glow = alpha(ink::power, .5f), s.glowSpread = 1.2f;
                    text(58, 208 + (62 - size) * .5f - size * (pop - 1) * .5f, value, s);
                }
                engrave(282);
                text(64, 292, tr("streak"), marker(26, ink::dim, -3));
                text(58, 314, std::to_string(session->combo), stencil(60, session->combo ? ink::acid : ink::faint,
                                                                       session->combo ? SDL_Color{110, 190, 30, 255} : ink::faint));
                engrave(392);
                const int judged = session->hits + session->misses;
                text(62, 412, tr("{}% HIT", judged ? session->hits * 100 / judged : 100), body(24, ink::white));
                // Clear of the panel's bottom screws.
                text(62, 442, tr("{} missed", session->misses), body(17, ink::faint));
                {
                    const float pop = 1 + .3f * decay(ui - multiplierPopAt, .35);
                    const float spin = 9 + 14 * decay(ui - multiplierPopAt, .35);
                    if (session->multiplier() >= 4)
                        glow(1104, 226, 220 * pop, 220 * pop, alpha(session->powerActive ? ink::power : ink::blood, .45f));
                    sticker(1104, 226, 56 * pop, spin, session->powerActive ? ink::power : ink::blood,
                            "x" + std::to_string(session->multiplier()));
                }
                text(940, 372, "STAR POWER", stencil(20, ink::dim, ink::faint));
                if (const float fill = decay(time - session->lastWhammyGain, .25); fill > 0)
                    glow(1056, 414, 300, 80, alpha(ink::power, .5f * fill)); // the bar is filling from a whammy
                ledMeter(940, 404, 232, 20, 12, float(session->power), session->powerActive, ui);
                if (session->powerActive)
                    text(940, 442, tr("BURNING"), marker(24, ink::power, -2));
                else if (session->power >= .5 && std::fmod(ui, 1.0) < .6)
                    text(940, 442, tr(settings.wiiGuitar ? "hit MINUS !" : "hit X !"), marker(24, ink::acid, -3));
                if (practiceMode) {
                    // Practice cannot fail, so the loop takes the rock meter's place.
                    plate(940, 480, 290, 118);
                    text(962, 498, tr("PRACTICE"), stencil(20, ink::dim, ink::faint));
                    std::string range = practiceList.empty() ? std::string() : sectionName(practiceList[practiceFirst].name);
                    if (practiceLast != practiceFirst && practiceLast < practiceList.size())
                        range += " - " + sectionName(practiceList[practiceLast].name);
                    auto r = body(17, ink::white);
                    r.maxWidth = 250;
                    text(962, 524, range, r);
                    text(962, 552,
                         lastLoopPct < 0 ? tr("loop {}", practiceLoops + 1)
                                         : tr("loop {}   last {}%", practiceLoops + 1, lastLoopPct),
                         marker(22, ink::acid, -2));
                } else {
                    // Rock meter: the tug of war that decides whether the set survives.
                    const bool danger = session->inRed() && !session->noFail;
                    auto label = stencil(18, danger ? ink::blood : ink::dim, danger ? ink::blood : ink::faint);
                    label.align = Align::Center;
                    text(1232, 128, "ROCK", label);
                    rockMeter(1218, 154, 30, 410, float(session->meter), ui, danger);
                    if (session->noFail) {
                        auto safe = marker(20, ink::acid, -4);
                        safe.align = Align::Center;
                        text(1232, 580, tr("no fail"), safe);
                    } else if (danger && std::fmod(ui, .7) < .45) {
                        auto warn = marker(22, ink::blood, -5);
                        warn.align = Align::Center;
                        text(1232, 580, tr("danger!"), warn);
                    }
                    if (danger) // the room goes red as the crowd turns
                        rect(0, 0, W, H, {200, 20, 20, Uint8(10 + 14 * (.5f + .5f * std::sin(float(ui) * 14)))});
                }
                if (session->powerActive) {
                    // Rim light: the stage rig kicks in while star power burns.
                    const float pulse = .6f + .4f * std::sin(float(ui) * 6);
                    glow(0, 360, 620, 1000, alpha(ink::power, .3f * pulse));
                    glow(W, 360, 620, 1000, alpha(ink::power, .3f * pulse));
                }
                if (const float flash = decay(ui - powerFlashAt, .3); flash > 0)
                    rect(0, 0, W, H, {210, 240, 255, Uint8(150 * flash)});
                if (time < runStart) {
                    // Each count lands with a thump, down to the song or the practice loop.
                    const double left = runStart - time;
                    const float beat = float(std::ceil(left) - left); // 0 at the flip, 1 just before
                    const float pop = 1 + .35f * decay(1 - beat, .35);
                    auto s = stencil(150 * pop, ink::chrome, {150, 40, 40, 255});
                    s.align = Align::Center, s.glow = alpha(ink::blood, .85f), s.glowSpread = 1.25f;
                    text(640, 232 - 150 * (pop - 1) * .5f, std::to_string(int(std::ceil(left))), s);
                    auto ready = marker(30, {189, 179, 160, 255}, -3);
                    ready.align = Align::Center;
                    text(640, 430, tr("get ready"), ready);
                }
                if (const int k = session->activeSolo(time); k >= 0) {
                    // The running solo: notes landed so far, as the originals count it.
                    const auto kk = size_t(k);
                    const int judged = session->soloJudged[kk], hit = session->soloHit[kk];
                    auto sc = marker(26, {120, 200, 255, 255}, -2);
                    sc.align = Align::Center, sc.glow = alpha({40, 120, 255, 255}, .6f), sc.glowSpread = 1.2f;
                    text(640, 104,
                         tr("SOLO  {} / {}  {}%", hit, session->soloTotal[kk], judged ? hit * 100 / judged : 100), sc);
                }
                if (calloutAt > 0 && ui - calloutAt < 1.4 && !calloutSub.empty()) {
                    const float t = float((ui - calloutAt) / 1.4);
                    auto sub = marker(30, {255, 220, 90, 255}, -3);
                    sub.align = Align::Center;
                    sub.top = sub.bottom = alpha(sub.top, std::min(1.0f, (1 - t) * 3));
                    text(640, 262 - 30 * t, calloutSub, sub);
                }
                if (calloutAt > 0 && ui - calloutAt < 1.4) {
                    const float t = float((ui - calloutAt) / 1.4);
                    const float pop = 1 + .45f * std::pow(1 - std::min(t * 4, 1.0f), 3.0f);
                    auto s = stencil(52 * pop, ink::acid, {255, 210, 40, 255});
                    s.align = Align::Center, s.glow = alpha(ink::acid, .7f * (1 - t)), s.glowSpread = 1.3f;
                    s.top = alpha(s.top, std::min(1.0f, (1 - t) * 3)), s.bottom = alpha(s.bottom, std::min(1.0f, (1 - t) * 3));
                    text(640, 196 - 30 * t, callout, s);
                }
                // Sits in the corner the vignette darkens most, so it needs to start
                // brighter than ink::faint to stay readable through the grade.
                text(46, 686,
                     tr(settings.wiiGuitar || !settings.gamepad
                            ? "Plus pause    strum with no frets for open notes    {} star power"
                            : "Plus pause    any fret hits open notes    {} star power",
                        // The patched MissionControl sends the guitar's own Minus as X.
                        settings.wiiGuitar && settings.guitar.star == 3 ? std::string(tr("Minus"))
                                                                        : bindingName(settings.controls().star)),
                     body(16, ink::dim));
                if (screen == Screen::Countdown) {
                    // The frozen board stays visible so the player can see what is coming.
                    rect(0, 0, W, H, {5, 5, 8, 120});
                    const double left = std::max(0.0, 3 - (ui - countdownAt));
                    const float beat = float(std::ceil(left) - left); // 0 at each new number
                    const float pop = 1 + .35f * decay(beat, .35);
                    auto s = stencil(150 * pop, ink::chrome, {150, 40, 40, 255});
                    s.align = Align::Center, s.glow = alpha(ink::blood, .85f), s.glowSpread = 1.25f;
                    text(640, 232 - 150 * (pop - 1) * .5f, std::to_string(std::max(1, int(std::ceil(left)))), s);
                    auto ready = marker(30, {189, 179, 160, 255}, -3);
                    ready.align = Align::Center;
                    text(640, 430, tr("get ready"), ready);
                }
                if (screen == Screen::Paused || screen == Screen::Results) {
                    rect(0, 0, W, H, {5, 5, 8, 238});
                    auto heading = stencil(96, ink::chrome, {116, 122, 138, 255});
                    heading.align = Align::Center, heading.glow = {0, 0, 0, 200}, heading.glowSpread = 1.2f;
                    const bool failed = session->failed;
                    if (failed)
                        heading.glow = alpha(ink::blood, .95f);
                    {
                        const std::string head = tr(screen == Screen::Paused ? "PAUSED" : failed ? "SONG FAILED" : "SONG COMPLETE");
                        heading.size = fitSize(head, heading, 1160);
                        text(640, 76 + (96 - heading.size) / 2, head, heading);
                    }
                    if (screen == Screen::Results) {
                        const float accuracy = session->state.empty() ? 1 : float(session->hits) / session->state.size();
                        const int stars = starsFor(accuracy, failed);
                        const std::string rank(1, rankFor(accuracy, failed));
                        // Big stamped rank, like a grade scrawled on the CD sleeve.
                        glow(354, 306, 300, 300, alpha(failed ? ink::blood : ink::acid, .3f));
                        auto rankStyle = stencil(190, failed ? SDL_Color{240, 90, 90, 255} : ink::chrome,
                                                 failed ? SDL_Color{120, 20, 20, 255} : SDL_Color{116, 122, 138, 255});
                        rankStyle.align = Align::Center;
                        rankStyle.glow = alpha(failed ? ink::blood : ink::crt, .8f), rankStyle.glowSpread = 1.25f;
                        text(354, 206, rank, rankStyle);
                        auto played = marker(24, {189, 179, 160, 255}, -2);
                        played.align = Align::Center;
                        text(354, 400, tr(session->track->instrument) + "  /  " + tr(difficultyName(session->track->difficulty)),
                             played);
                        if (!failed && session->misses == 0 && session->hits > 0)
                            sticker(470, 336, 40, -12, {255, 196, 40, 255}, "FC");
                        if (!failed && newBest) {
                            glow(1120, 240, 240, 120, alpha(ink::acid, .3f + .15f * std::sin(float(ui) * 6)));
                            tape(1120, 240, 210, 56, 8);
                            auto nb = marker(28, ink::blood, 8);
                            nb.align = Align::Center;
                            text(1120, 222, tr("NEW BEST!"), nb);
                        }
                        if (!failed && previousBest >= 0) {
                            auto was = body(17, ink::dim);
                            was.align = Align::Center;
                            text(1120, 300, tr(newBest ? "was {}" : "best {}", grouped(newBest ? previousBest : std::max(previousBest, 0))),
                                 was);
                        }
                        const std::string value = grouped(int(session->score));
                        const float size = fitSize(value, stencil(84), 440);
                        auto score = stencil(size);
                        score.align = Align::Center;
                        text(840, 200 + (84 - size) * .5f, value, score);
                        auto scoreLabel = stencil(20, ink::dim, ink::faint);
                        scoreLabel.align = Align::Center;
                        text(840, 176, tr("FINAL SCORE"), scoreLabel);
                        for (int i = 0; i < 5; ++i)
                            star(700 + i * 70, 322, 28, (hash01(uint32_t(i) * 7) - .5f) * 16,
                                 i < stars ? SDL_Color{255, 198, 44, 255} : SDL_Color{48, 48, 56, 255}, {14, 14, 18, 255});
                        auto verdict = marker(40, failed ? ink::blood : ink::acid, -4);
                        verdict.align = Align::Center;
                        text(840, 362,
                             tr(failed ? "the crowd is booing"
                                       : accuracy >= .97f ? "flawless!" : accuracy >= .9f ? "shredded it" :
                                         accuracy >= .8f ? "solid set" : accuracy >= .65f ? "not bad" : "keep practicing"),
                             verdict);
                        // Stats scrawled on strips of tape.
                        const std::array<std::pair<std::string, std::string>, 4> stats = {
                            std::pair{std::string(tr("notes hit")), std::to_string(session->hits) + " / " + std::to_string(session->state.size())},
                            {tr("best streak"), std::to_string(session->maxCombo)},
                            // How clean the run was, not just how much of it landed.
                            {tr("perfect / great / good"), std::to_string(session->tierCounts[3]) + " / " +
                                                           std::to_string(session->tierCounts[2]) + " / " +
                                                           std::to_string(session->tierCounts[1])},
                            {tr("accuracy"), std::to_string(int(accuracy * 100)) + "%"}};
                        for (int i = 0; i < 4; ++i) {
                            const float ty = 444 + i * 56, angle = (hash01(uint32_t(i) * 31) - .5f) * 3;
                            tape(840, ty, 520, 50, angle);
                            auto key = marker(24, ink::marker, angle);
                            text(606, ty - 24, stats[i].first, key);
                            auto value = marker(26, {40, 40, 46, 255}, angle);
                            value.align = Align::Right, value.maxWidth = 330;
                            text(1074, ty - 26, stats[i].second, value);
                        }
                    } else {
                        tape(640, 250, 520, 60, -1.2f);
                        auto line = marker(30, ink::marker, -1.2f);
                        line.align = Align::Center, line.maxWidth = 440;
                        text(640, 232, plainTitle(song->name), line);
                        auto held = body(20, ink::dim);
                        held.align = Align::Center;
                        text(640, 312, tr("the amp is still humming"), held);
                    }
                    if (screen == Screen::Paused) {
                        menu(640, 392, 62,
                             {tr("RESUME"), tr(practiceMode ? "RESTART LOOP" : "RESTART"),
                              tr(practiceMode ? "CHANGE SECTIONS" : "CHANGE DIFFICULTY"), tr("QUIT TO SONG LIST")},
                             pauseRow, ui, 460, 32, {audio.error().empty(), true, true, true});
                        hints({{glyphAccept, tr("SELECT")}, {glyphBack, tr("RESUME")}});
                    } else {
                        std::vector<std::string> items = {tr("CONTINUE"), tr("RETRY"), tr("CHANGE DIFFICULTY")};
                        if (offsetTip)
                            items.push_back(offsetTipApplied ? tr("TIMING FIXED")
                                                             : tr("FIX TIMING ({} MS)", (offsetTip > 0 ? "+" : "") +
                                                                                            std::to_string(offsetTip)));
                        menu(354, offsetTip ? 488 : 500, offsetTip ? 44 : 56, items, resultRow, ui, 400, offsetTip ? 27 : 30,
                             offsetTip ? std::vector<bool>{true, true, true, !offsetTipApplied} : std::vector<bool>{});
                        if (offsetTip) {
                            auto why = body(17, ink::dim);
                            why.align = Align::Center;
                            text(840, 646,
                                 offsetTipApplied ? tr("audio offset now {} ms", int(settings.audioMs))
                                                  : tr(offsetTip > 0 ? "you hit {} ms late on average"
                                                                     : "you hit {} ms early on average",
                                                       std::abs(offsetTip)),
                                 why);
                        }
                        if (session->soloBonus > 0) {
                            auto sb = body(16, ink::dim);
                            sb.align = Align::Center;
                            text(840, 404, tr("solo bonus +{}", grouped(int(session->soloBonus))), sb);
                        }
                        if (showSections && !resultSections.empty()) {
                            // Section by section: where the song was won and lost.
                            plate(590, 150, 650, 486);
                            text(614, 168, tr("SECTIONS"), stencil(22, ink::dim, ink::faint));
                            const auto &rs = resultSections;
                            size_t weakest = rs.size();
                            double worst = 2;
                            for (size_t i = 0; i < rs.size(); ++i)
                                if (rs[i].total >= 3 && double(rs[i].hit) / rs[i].total < worst)
                                    worst = double(rs[i].hit) / rs[i].total, weakest = i;
                            const int cols = rs.size() > 11 ? 2 : 1;
                            const size_t perCol = std::min<size_t>(11, (rs.size() + size_t(cols) - 1) / size_t(cols));
                            const size_t shown = std::min(rs.size(), perCol * size_t(cols));
                            const float rowH = 36, colW = cols == 2 ? 300 : 600;
                            for (size_t i = 0; i < shown; ++i) {
                                const float x = 612 + float(i / perCol) * 310, y = 206 + float(i % perCol) * rowH;
                                const int pct = rs[i].hit * 100 / rs[i].total;
                                const SDL_Color c = pct >= 90 ? ink::acid : pct >= 70 ? SDL_Color{255, 196, 40, 255} : ink::blood;
                                auto name = body(16, i == weakest ? ink::blood : ink::white);
                                name.maxWidth = colW * .46f;
                                text(x, y, rs[i].name, name);
                                const float bx = x + colW * .48f, bw = colW * .32f;
                                rect(bx, y + 7, bw, 8, {50, 45, 40, 255});
                                rect(bx, y + 7, bw * float(pct) / 100, 8, c);
                                auto p = body(16, c);
                                p.align = Align::Right;
                                text(x + colW - 16, y, std::to_string(pct) + "%", p);
                            }
                            if (shown < rs.size())
                                text(612, 206 + float(perCol) * rowH, tr("+ {} more", rs.size() - shown), body(15, ink::dim));
                            if (weakest < rs.size())
                                text(614, 598, tr("weakest: {}", rs[weakest].name), marker(22, ink::blood, -1));
                        }
                        if (ui - screenChangedAt >= resultsLockout) { // hints appear once presses count
                            if (resultSections.empty())
                                hints({{glyphAccept, tr("SELECT")}, {glyphBack, tr("CONTINUE")}});
                            else
                                hints({{glyphAccept, tr("SELECT")},
                                       {glyphBack, tr("CONTINUE")},
                                       {glyphAlt, tr(showSections ? "SUMMARY" : "SECTIONS")}});
                        }
                    }
                    if (!message.empty()) {
                        auto m = marker(22, messageInk(), -1);
                        m.align = Align::Center;
                        text(640, 644, message, m);
                    }
                }
            }

            // Quick fade whenever the screen changes.
            if (const float fade = decay(ui - screenChangedAt, .22); fade > 0)
                rect(0, 0, W, H, {0, 0, 0, Uint8(210 * fade)});
            // Grade the finished frame before anything reads it back, so a
            // screenshot shows what the player actually sees.
            grade(ui);
            {
                // Frame timing, summed over each second so it can be read off a TV:
                // the average says how heavy frames are, the worst says whether
                // anything hitched. During a song it adds how far the song clock
                // sits from the audio and how hard it is leaning to close the gap.
                static double lastFrame = now(), windowStart = now(), sum = 0, worst = 0, shownAvg = 0, shownWorst = 0;
                static int frames = 0;
                const double t = now(), frameMs = (t - lastFrame) * 1000;
                lastFrame = t, sum += frameMs, worst = std::max(worst, frameMs), ++frames;
                if (t - windowStart >= 1) {
                    shownAvg = sum / frames, shownWorst = worst;
                    sum = worst = 0, frames = 0, windowStart = t;
                }
                if (timing || settings.timingOverlay) {
                    char line[128];
                    int n = std::snprintf(line, sizeof line, "frame avg %.1f  worst %.1f ms", shownAvg, shownWorst);
                    if (session && screen == Screen::Playing)
                        std::snprintf(line + n, sizeof line - size_t(n), "   drift %+.1f ms  rate %.4f", clock.drift * 1000,
                                      clock.rate);
                    const auto style = body(15, shownWorst > 20 ? ink::blood : ink::acid);
                    rect(474, 8, measure(line, Face::Body, 15) + 20, 26, {0, 0, 0, 190});
                    text(484, 12, line, style);
                }
            }
#ifndef __SWITCH__
            // Desktop screenshots of the career screens for development:
            // SWITCH_HERO_OPEN=career|shop|setup [--screenshot FILE.bmp]
            if (const char *open = std::getenv("SWITCH_HERO_OPEN"); open && !smoke) {
                static int frames = 0;
                const std::string o = open;
                if (frames == 0 && (screen == Screen::Main || screen == Screen::Language) &&
                    (o == "band" || o == "bandsetup" || o == "battle" || o == "multi")) {
                    // Band career, battles and band play, for screenshots:
                    // SWITCH_HERO_OPEN=band|bandsetup|battle|multi, SWITCH_HERO_BEATEN=n (rivals beaten),
                    // SWITCH_HERO_MULTI=band|duel|battle, SWITCH_HERO_PLAYERS=2..4, SWITCH_HERO_SONG=part of a title,
                    // SWITCH_HERO_RESULT=win|lose, SWITCH_HERO_FX=lefty|speed|blackout|string (on player one).
                    bandCareer = true;
                    career = career::Career{};
                    career.bandMode = bandCareer;
                    if (o != "bandsetup") {
                        career.tiers = buildTiers(2);
                        career.active = !career.tiers.empty(), career.band = career::bandName(careerSeed + 3);
                        career.difficulty = 2, career.cash = 4200;
                        if (const char *b = std::getenv("SWITCH_HERO_BEATEN")) {
                            for (int r = 0; r < std::atoi(b); ++r)
                                career.beaten.insert(r);
                            for (const auto &t : career.tiers)
                                for (const auto &g : t.songs)
                                    career.recordBand(g, 4);
                        }
                    }
                    careerSetup = o == "bandsetup" ? 2 : -1, careerBand = career::bandName(careerSeed + 3);
                    if (const char *t = std::getenv("SWITCH_HERO_TIER"))
                        careerTier = std::min(size_t(std::atoi(t)), career.tiers.empty() ? 0 : career.tiers.size() - 1);
                    if (const char *r = std::getenv("SWITCH_HERO_ROW"))
                        careerSong = battleRow = size_t(std::atoi(r));
                    if (std::getenv("SWITCH_HERO_BANDMODE"))
                        battleBand = 1;
                    screen = Screen::Career;
                    if (o == "battle") {
                        // Pretend a solo career has met the first rivals too.
                        bandCareer = false;
                        bandSave = career, soloSave = career, soloSave.bandMode = false;
                        screen = Screen::Battle;
                    }
                    if (o == "multi") {
                        const std::string m = std::getenv("SWITCH_HERO_MULTI") ? std::getenv("SWITCH_HERO_MULTI") : "band";
                        duelPvp = m == "duelpvp", versusKO = m == "ko";
                        multiMode = m == "duel" ? MultiMode::BandDuel : m == "battle" || duelPvp ? MultiMode::Battle
                                  : m == "versus" ? MultiMode::Versus : MultiMode::Band;
                        careerRun = multiMode == MultiMode::Band || multiMode == MultiMode::BandDuel,
                        battleRun = multiMode == MultiMode::Battle && !duelPvp;
                        careerTier = multiMode == MultiMode::BandDuel ? career.tiers.size() - 1 : std::min<size_t>(careerTier, 3);
                        duelRival = multiMode == MultiMode::BandDuel ? career.tiers.back().rival : -1;
                        std::string want = std::getenv("SWITCH_HERO_SONG") ? std::getenv("SWITCH_HERO_SONG") : "";
                        fs::path folder = multiMode == MultiMode::BandDuel ? root / career.tiers.back().duel.folder
                                                                           : root / career.tiers[careerTier].songs[0].folder;
                        for (const auto &e : entries)
                            if (!want.empty() && e.name.find(want) != std::string::npos)
                                folder = e.folder;
                        song = std::make_unique<Song>(loadSong(folder));
                        multiplayer = true;
                        openLobby();
                        const int players = std::getenv("SWITCH_HERO_PLAYERS") ? std::atoi(std::getenv("SWITCH_HERO_PLAYERS")) : 2;
                        for (int p = 0; p < std::clamp(players, 2, 4); ++p) {
                            seats[size_t(p)].joined = true;
                            if (lobbyParts.size() > 1 && p == 1)
                                seats[1].partRow = 1; // the bass, when the song has one
                            seats[size_t(p)].diffRow = nearestDifficulty(*song, lobbyParts[size_t(seats[size_t(p)].partRow)], 2);
                        }
                        startMulti();
                        if (!std::getenv("SWITCH_HERO_COUNTDOWN")) {
                            audio.pause(false);
                            restartClock();
                            screen = Screen::Playing;
                        }
                    }
                }
                if (o == "multi" && multi && frames > 0) {
                    // Nobody is holding a pad: keep the meters up, and stage what was asked for.
                    for (size_t i = 0; i < multi->size(); ++i)
                        if (!multi->isOut(i))
                            (*multi)[i].meter = std::max((*multi)[i].meter, .55 + .1 * double(i));
                    if (std::getenv("SWITCH_HERO_OUT") && multi->size() > 1)
                        multi->out.resize(multi->size(), 0), multi->out[1] = 1;
                    if (const char *fx = std::getenv("SWITCH_HERO_FX")) {
                        const std::string f = fx;
                        auto &e = seatFx[0];
                        e.kind = f == "lefty" ? duel::Attack::Lefty : f == "speed" ? duel::Attack::Speed
                               : f == "blackout" ? duel::Attack::Blackout : duel::Attack::String;
                        e.from = 0, e.until = 1e9, e.lane = 1, e.presses = 4, seatFrom[0] = duelState ? -1 : 1;
                        seatArmed[1] = 2, seatArmed[0] = 1;
                        seatHand[1] = {duel::Attack::Speed, duel::Attack::String}, seatHand[0][0] = duel::Attack::Blackout;
                    }
                    if (duelState)
                        duelState->rivalMeter = std::min(duelState->rivalMeter, .42);
                    if (const char *r = std::getenv("SWITCH_HERO_RESULT"); r && frames == 200 && screen == Screen::Playing) {
                        const bool win = std::string(r) == "win";
                        if (duelState)
                            duelState->rivalMeter = win ? 0 : 1;
                        if (multiMode == MultiMode::Battle)
                            multi->out.resize(multi->size(), 0), multi->out[1] = 1;
                        for (size_t i = 0; i < multi->size(); ++i)
                            (*multi)[i].hits = int((*multi)[i].state.size()) * (9 - int(i)) / 10, (*multi)[i].score = 180000 - 30000 * double(i),
                            (*multi)[i].maxCombo = 240 - 70 * int(i);
                        audio.pause(true);
                        screen = Screen::Results;
                        screenChangedAt = now();
                        finishMulti(!win && multiMode == MultiMode::Band);
                    }
                }
                if (frames == 0 && o == "duel") {
                    // A solo Expert career duel: SWITCH_HERO_OPEN=duel SWITCH_HERO_RIVAL=n.
                    bandCareer = false;
                    career = career::Career{};
                    career.tiers = buildTiers(3);
                    career.active = true, career.difficulty = 3, career.band = career::bandName(careerSeed);
                    const int want = std::getenv("SWITCH_HERO_RIVAL") ? std::atoi(std::getenv("SWITCH_HERO_RIVAL")) : 4;
                    for (size_t t = 0; t < career.tiers.size(); ++t)
                        if (career.tiers[t].rival == want)
                            careerTier = t;
                    const auto &tier = career.tiers[careerTier];
                    song = std::make_unique<Song>(loadSong(root / tier.duel.folder));
                    trackIndex = size_t(std::max(0, findTrack(*song, "Guitar", nearestDifficulty(*song, "Guitar", 3))));
                    careerRun = true, duelRun = true, duelRival = tier.rival, careerSong = tier.songs.size();
                    start();
                    restartClock();
                    screen = Screen::Playing;
                }
                if (o == "duel" && session && frames > 0)
                    session->meter = .7;
                // Mixtape restyle, more screens for screenshots: library, options
                // (SWITCH_HERO_PAGE=n), select, sections, lobby, pause, results.
                if (frames == 0 && (screen == Screen::Main || screen == Screen::Language) && !entries.empty()) {
                    const bool needSong = o == "select" || o == "sections" || o == "lobby" || o == "pause" || o == "results" || o == "play";
                    if (needSong) {
                        size_t pick = 0;
                        if (const char *want = std::getenv("SWITCH_HERO_SONG"))
                            for (size_t i = 0; i < entries.size(); ++i)
                                if (entries[i].name.find(want) != std::string::npos)
                                    pick = i;
                        selected = pick;
                        song = std::make_unique<Song>(loadSong(entries[pick].folder));
                        trackIndex = size_t(std::max(0, findTrack(*song, "Guitar", nearestDifficulty(*song, "Guitar", 2))));
                    }
                    if (o == "calibrate")
                        startCalibration(std::getenv("SWITCH_HERO_VIDEO") != nullptr);
                    else if (o == "download")
                        openDownloads();
                    else if (o == "welcome")
                        screen = Screen::Welcome, welcomeRow = std::getenv("SWITCH_HERO_ROW") ? std::atoi(std::getenv("SWITCH_HERO_ROW")) % 3 : 0;
                    else if (o == "library")
                        practiceMode = false, multiplayer = false, screen = Screen::Library;
                    else if (o == "options")
                        optionsReturn = Screen::Main,
                        optionsPage = std::getenv("SWITCH_HERO_PAGE") ? std::atoi(std::getenv("SWITCH_HERO_PAGE")) : -1,
                        screen = Screen::Settings;
                    else if (o == "select")
                        openSelect(false);
                    else if (o == "sections") {
                        practiceMode = true;
                        openSections();
                        sectionRow = 2;
                    } else if (o == "lobby") {
                        // SWITCH_HERO_FIRST: players before the song; SWITCH_HERO_PLAYERS=n seats taken.
                        multiplayer = true, lobbyFirst = std::getenv("SWITCH_HERO_FIRST") != nullptr;
                        duelPvp = std::getenv("SWITCH_HERO_DUELPVP") != nullptr, versusKO = std::getenv("SWITCH_HERO_KO") != nullptr;
                        if (duelPvp)
                            multiMode = MultiMode::Battle;
                        openLobby();
                        const int taken = std::getenv("SWITCH_HERO_PLAYERS") ? std::atoi(std::getenv("SWITCH_HERO_PLAYERS")) : 1;
                        for (int p = 1; p < std::clamp(taken, 1, 4); ++p) {
                            seats[size_t(p)].joined = true, seats[size_t(p)].field = p % seatFields;
                            seats[size_t(p)].highway = (p * 3) % int(highwayThemes.size()), seats[size_t(p)].palette = p * 2;
                            seats[size_t(p)].wantPart = p == 1 ? "Bass" : "Guitar", seats[size_t(p)].lefty = p == 2;
                        }
                        seatParts();
                        if (std::getenv("SWITCH_HERO_FLOW")) {
                            // The players-first path end to end: lobby done, song picked, play.
                            seatsReady = true;
                            fitSeats();
                            startMulti();
                        }
                    } else if (o == "pause" || o == "results" || o == "play") {
                        if (const char *lk = std::getenv("SWITCH_HERO_LOOK"))
                            career.active = true, career.avatar = avatar::parse(lk);
                        start();
                        restartClock();
                        screen = Screen::Playing;
                    }
                }
                if (frames == 50 && (o == "pause" || o == "results") && session) {
                    frozen = audio.position() - song->offset;
                    audio.pause(true);
                    screen = o == "pause" ? Screen::Paused : Screen::Results;
                }
                if (frames == 0 && o == "slots" && (screen == Screen::Main || screen == Screen::Language)) {
                    bandCareer = false;
                    loadSlots();
                    pickSlot = true, slotRow = std::getenv("SWITCH_HERO_ROW") ? std::atoi(std::getenv("SWITCH_HERO_ROW")) : 0;
                    eraseArmed = std::getenv("SWITCH_HERO_ERASE") != nullptr;
                    screen = Screen::Career;
                }
                if (frames == 0 && o == "menu")
                    screen = Screen::Main, mainRow = std::getenv("SWITCH_HERO_ROW") ? std::atoi(std::getenv("SWITCH_HERO_ROW")) : 1,
                    topRow = playRow = std::clamp(mainRow, 0, 4), playMenu = std::getenv("SWITCH_HERO_PLAY") != nullptr;
                    if (const char *mm = std::getenv("SWITCH_HERO_MULTIMENU"))
                        playMenu = multiMenu = true, multiRow = std::clamp(std::atoi(mm), 0, 2);
                else if (frames == 0 && (screen == Screen::Main || screen == Screen::Language) && o != "library" && o != "slots" && o != "play" && o != "welcome" && o != "calibrate" && o != "download" &&
                         o != "options" && o != "select" && o != "sections" && o != "lobby" && o != "pause" && o != "results") {
                    if (o == "setup" || o == "character") {
                        careerSetup = std::getenv("SWITCH_HERO_ROW") ? std::atoi(std::getenv("SWITCH_HERO_ROW")) : 2, careerBand = career::bandName(careerSeed);
                        charSetup = o == "character", charRow = careerSetup;
                        if (const char *st = std::getenv("SWITCH_HERO_STARTER"))
                            charStarter = std::clamp(std::atoi(st), 0, 2);
                    } else {
                        if (!career.active) {
                            std::vector<std::pair<fs::path, std::pair<std::string, std::string>>> pool;
                            for (const auto &e : entries)
                                if (e.error.empty())
                                    pool.push_back({e.folder, {e.name, e.artist}});
                            career.tiers = career::buildSetlists(pool, career.difficulty);
                            career.active = !career.tiers.empty(), career.band = career::bandName(careerSeed);
                            career.cash = 1850;
                        }
                        careerSetup = -1;
                    }
                    if (const char *lk = std::getenv("SWITCH_HERO_LOOK"))
                        charDraft = career.avatar = avatar::parse(lk);
                    bookOpen = std::getenv("SWITCH_HERO_BOOK") != nullptr;
                    if (const char *fs = std::getenv("SWITCH_HERO_FAKESTARS")) {
                        // A career part-way through, for README screenshots.
                        career.ownRecord = true;
                        int left = std::atoi(fs);
                        for (const auto &t : career.tiers)
                            for (const auto &g : t.songs)
                                if (left-- > 0)
                                    career.bandStars[g.folder] = 3 + left % 3;
                        career.bestStreak = 212, career.fullCombos = 3, career.secondsPlayed = 15600;
                        const auto &list = career::achievementList();
                        for (size_t i = 0; i < 5 && i < list.size(); ++i)
                            career.achievements.insert(list[i].id);
                    }
                    if (const char *st = std::getenv("SWITCH_HERO_STORY"))
                        career.storySeen = std::atoi(st);
                    if (const char *bt = std::getenv("SWITCH_HERO_BEATEN"))
                        for (int r = 0; r < std::atoi(bt); ++r)
                            career.beaten.insert(r);
                    if (const char *t = std::getenv("SWITCH_HERO_TIER"))
                        careerTier = size_t(std::atoi(t));
                    if (const char *r = std::getenv("SWITCH_HERO_ROW"))
                        careerSong = shopRow = size_t(std::atoi(r));
                    if (const char *sec = std::getenv("SWITCH_HERO_SECTION"))
                        shopSection = std::atoi(sec);
                    if (const char *cat = std::getenv("SWITCH_HERO_CAT"))
                        shopCat = std::atoi(cat);
                    screen = o == "shop" ? Screen::Shop : Screen::Career;
                }
                const int at = std::getenv("SWITCH_HERO_FRAMES") ? std::atoi(std::getenv("SWITCH_HERO_FRAMES")) : 120;
                if (++frames == at && !shot.empty()) {
                    screenshot(shot);
                    running = false;
                }
            }
#endif
            if (smoke && ++smokeFrames == 360) {
                if (screen != Screen::Playing || session->hits < 2 || !audio.error().empty())
                    throw std::runtime_error("Virtual controller gameplay smoke failed");
                screenshot(shot);
                std::cout << "Smoke: " << session->hits
                          << " notes hit through SDL virtual controller; screenshot " << shot << '\n';
                running = false;
            }
            look::flush(); // the timing overlay is drawn after grade()
            SDL_RenderPresent(renderer);
            for (auto *t : retired)
                SDL_DestroyTexture(t);
            retired.clear();
            previousButtons = buttons;
            for (int i = 0; i < SDL_NUM_SCANCODES; ++i)
                previousKeys[i] = keys[i];
            if (smoke) SDL_Delay(16);
        }
        // Shut down in the reverse order things were created: the console fatals
        // if the process returns with the audio or graphics devices still open.
        stopRefresh = true; // a background card check stops at the next folder
        if (refresh.valid())
            refresh.wait();
        audio.stop();
        if (!smoke)
            try {
                settings.save(config);
            } catch (const std::exception &e) {
                SDL_Log("Switch Hero: %s", e.what());
            }
        if (virtualPad)
            SDL_JoystickClose(virtualPad);
        controller.close();
        SDL_DestroyTexture(albumArt);
        if (previewTarget)
            SDL_DestroyTexture(previewTarget);
        if (downloadArt)
            SDL_DestroyTexture(downloadArt);
        for (auto *t : retired)
            SDL_DestroyTexture(t);
        video.close(); // its texture belongs to the renderer
        look::shutdown();
        SDL_DestroyRenderer(renderer);
        look::renderer = nullptr;
        SDL_DestroyWindow(window);
        SDL_Quit();
#ifdef __SWITCH__
        romfsExit();
#endif
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "Switch Hero: " << e.what() << '\n';
        SDL_Quit();
#ifdef __SWITCH__
        romfsExit();
#endif
        return 1;
    }
}
