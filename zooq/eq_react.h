// What each band's animal does, in whole numbers only: no floating point, no division, no library. The same source is
// compiled for the unit (eq.cpp) and, by tests_page.cpp, on a computer. Every plain function here is `static inline`: an
// unused plain static function fails the unit's -Werror build. Nothing newer than C++11.
//
// The audio thread hands over one word a band: the most the band changed the sound by over the last 16 blocks (eq_filter.h's
// metering), in the EQ's own units, where full scale is 2^26. The frame function turns that word into a level (a cut counted
// like a boost, a level that falls a quarter each 17 ms), the level into a strength (0 to 3), and the strength into a loop of
// four poses, one pose a tick of EQ_TICK_MS by the frame function's own clock.
// eq_animals_fill is the one place that decides what each band's spot shows; eq.cpp's paint() and the Mac checks call it.
#pragma once

#include "eq_page.h"

// Where each strength starts, as a change of the sound below full scale (D-12: first values of ours, tuned from the unit):
//   EQ_T1  -48 dB   267,165     small
//   EQ_T2  -30 dB   2,122,169   medium
//   EQ_T3  -12 dB   16,856,984  big
// the tick of the loop (D-10): rest, build, peak, settle at about 120 ms a frame; the display frame the fall-off counts in
// (EQ_FRAME_MS, about 17 ms) and the most falls of one frame after a stall (EQ_DECAY_MOST); the biggest word (EQ_LEVEL_MOST)
// the compensation is worked on, so that a level stays below 2^30; and the pop of a new animal (D-16): a frame of the pop lasts
// EQ_POP_MS (RESEARCH A8, a first value tuned on the unit), three frames in all: squash, overshoot, rest.
enum { EQ_T1 = 267165, EQ_T2 = 2122169, EQ_T3 = 16856984, EQ_TICK_MS = 120, EQ_FRAME_MS = 17, EQ_DECAY_MOST = 8, EQ_LEVEL_MOST = 1 << 28,
       EQ_POP_MS = 70 };

// What the frame function knows of a band: the level word the audio thread handed over, and the band's settings.
struct EqReactIn { u32 word, kind, gain, off; };
// What a band's animal is doing: its level and strength, and its phase in the loop (0 rest, 1 build, 2 peak, 3 settle); the index
// of the kind last seen (seen: 1 once one has been), and the pop of a new animal: popping, from the ms pop_at.
struct EqReact { u32 level, strength, phase, index, seen, pop_at, popping; };
// tick_at: the ms the loops' next tick is due; started: 1 once a step has begun the clocks; frame_at: the ms the fall-off has
// counted up to (it moves on by EQ_FRAME_MS for each fall).
struct EqReactAll { EqReact band[4]; u32 tick_at, started, frame_at; };

static inline u32 eq_strength(u32 level) { return level >= (u32)EQ_T3 ? 3u : level >= (u32)EQ_T2 ? 2u : level >= (u32)EQ_T1 ? 1u : 0u; }

// One tick on: rest goes to build only while the band has a strength; build, peak and settle go on, settle back to rest.
static inline u32 eq_next_phase(u32 phase, u32 strength) {
    if (phase == 0u) return strength ? 1u : 0u;
    return phase >= 3u ? 0u : phase + 1u;
}

// The strength a pose is drawn at: none at rest; in a loop the strength the band has, but at least 1, so an animal finishes
// the loop it is in (D-11).
static inline u32 eq_pose_strength(u32 phase, u32 strength) { return phase == 0u ? 0u : strength ? strength : 1u; }

static inline u32 eq_pose_of(const EqReact& r) {
    if (r.phase == 0u) return (u32)EQ_POSE_REST;
    return (u32)EQ_POSE_LOOP + (r.phase - 1u) * 3u + (eq_pose_strength(r.phase, r.strength) - 1u);
}

static inline void eq_react_clear(EqReactAll& r) {
    for (u32 b = 0; b < 4u; ++b)
        r.band[b].level = r.band[b].strength = r.band[b].phase = r.band[b].index = r.band[b].seen = r.band[b].pop_at = r.band[b].popping = 0;
    r.tick_at = r.started = r.frame_at = 0;
}

// The kind a band is at, as the place in its list of kinds (the index of EQ_ROSTER), seen once a frame. The first sighting after a
// clear only records it. Later, when the index is not the one recorded it is recorded now and, only when `by_gesture`, the new
// animal pops in (D-16): the squash, the overshoot, the rest, and the loop begins again from rest. A load, a reset, a hold or the
// page coming up changes the animal at once and never pops: eq.cpp's frame only ever calls this with 0.
static inline void eq_react_kind(EqReactAll& r, u32 band, u32 index, u32 ms, u32 by_gesture) {
    EqReact& a = r.band[band & 3u];
    if (!a.seen) {
        a.seen = 1;
        a.index = index;
        return;
    }
    if (a.index == index) return;
    a.index = index;
    if (by_gesture) {
        a.popping = 1;
        a.pop_at = ms;
        a.phase = 0;
    }
}

// The press+turn rule (D-16, RESEARCH OQ5), in one place: a step of a band's kind from the place `was` to the place `index`, by
// `turns` press+turn steps this frame, pops when there was a turn and it moved: `was` to `index` with HP 6 to HP 12 pops too (the
// kind changed, the animal did not), a turn held at the end of the list (index = was) and no turn at all never do. eq.cpp's
// take_gestures is the one caller.
static inline void eq_react_turn(EqReactAll& r, u32 band, u32 was, u32 index, int turns, u32 ms) {
    eq_react_kind(r, band, index, ms, (turns != 0 && index != was) ? 1u : 0u);
}

// The factor of a cut (D-06): 10^(|g|/20) in 8 bits, entry h for h half dB of cut, 256 x 10^(h / 40) rounded, for h 0 to 24 (0 to
// 12 dB of cut: 256 to 1019). The change a cut makes is at most the content it removes, a boost's is (G - 1) times it, and the
// ratio of the two readings of one sound is exactly 10^(|g|/20): multiplying a cut's level by it makes a cut count like a boost.
static const unsigned short EQ_COMP_Q8[25] = { 256, 271, 287, 304, 322, 341, 362, 383, 406, 430, 455, 482, 511, 541, 573, 607, 643,
                                               681, 722, 764, 810, 858, 908, 962, 1019 };

// A band's level from the word the audio thread handed over: the word held to EQ_LEVEL_MOST, a bell's or a shelf's cut multiplied
// by its factor (the HP, LP, notch and band-pass have no gain and are never compensated). (word >> 8) x a factor of at most
// 1019 is below 2^30: whole numbers only, no 64-bit product, no division.
static inline u32 eq_level_for(u32 word, u32 kind, u32 gain) {
    if (word > (u32)EQ_LEVEL_MOST) word = (u32)EQ_LEVEL_MOST;
    u32 comp = 256u;
    if (eq_has_gain(kind) && gain < (u32)EQ_GAIN_ZERO) comp = (u32)EQ_COMP_Q8[(u32)EQ_GAIN_ZERO - gain];
    return (word >> 8) * comp;
}

// One frame: each band's level and strength, and when the clock has come to the tick, every band's phase one step on. The level
// falls by a quarter for each whole EQ_FRAME_MS since the last frame (counted by subtraction, at most EQ_DECAY_MOST: a stalled
// frame does not spin) and then takes the larger of itself and the new reading (D-11, about -36 dB in a quarter second); the
// strength comes from the level, so it falls only as the level falls. The tick is compared by the signed difference, so a clock
// that wraps does no harm, and goes on at most once a frame. The first call after a clear starts the clocks. A frame at the same
// ms as the last decays nothing and steps no tick.
static inline void eq_react_step(EqReactAll& r, const EqReactIn* in, u32 ms) {
    if (!r.started) {
        r.started = 1;
        r.tick_at = ms + (u32)EQ_TICK_MS;
        r.frame_at = ms;
    }
    u32 falls = 0;
    while (falls < (u32)EQ_DECAY_MOST && (int)(ms - r.frame_at) >= (int)EQ_FRAME_MS) {
        r.frame_at += (u32)EQ_FRAME_MS;
        ++falls;
    }
    if ((int)(ms - r.frame_at) >= (int)EQ_FRAME_MS) r.frame_at = ms;     // a longer stall: the rest of it is not counted
    for (u32 b = 0; b < 4u; ++b) {
        u32 level = r.band[b].level;
        for (u32 i = 0; i < falls; ++i) level -= level >> 2;
        u32 now = eq_level_for(in[b].word, in[b].kind, in[b].gain);
        r.band[b].level = now > level ? now : level;
        r.band[b].strength = eq_strength(r.band[b].level);
    }
    for (u32 b = 0; b < 4u; ++b)                          // a pop is three frames of EQ_POP_MS; then the loop begins from rest
        if (r.band[b].popping && (int)(ms - r.band[b].pop_at) >= 3 * (int)EQ_POP_MS) r.band[b].popping = 0;
    if ((int)(ms - r.tick_at) < 0) return;
    for (u32 b = 0; b < 4u; ++b)
        if (!r.band[b].popping) r.band[b].phase = eq_next_phase(r.band[b].phase, r.band[b].strength);   // a popping band stays at rest
    r.tick_at += (u32)EQ_TICK_MS;
    if ((int)(ms - r.tick_at) >= 0) r.tick_at = ms + (u32)EQ_TICK_MS;
}

// The pose a band's animal is in, by precedence (RESEARCH Pattern 3; the effect off and a band off hide the animal in
// eq_animals_fill): the BIG pose (D-15) while its corner shows a gain readout and its kind has a gain (RESEARCH OQ4: the animal
// stands still while it shows, the loop and the pop going on underneath); then the pop (D-16): the squash for EQ_POP_MS, the
// overshoot for the next, the rest for the third; otherwise the loop's pose. A readout of a kind without a gain, or a Q or type
// readout, leaves the animal at its size.
static inline u32 eq_pose_now(const EqReact& r, u32 kind, u32 readout, u32 ms) {
    if (readout == (u32)EQ_READ_GAIN && eq_has_gain(kind)) return (u32)EQ_POSE_BIG;
    if (r.popping) {
        int d = (int)(ms - r.pop_at);
        if (d >= 0 && d < (int)EQ_POP_MS) return (u32)EQ_POSE_POP;
        if (d >= 0 && d < 2 * (int)EQ_POP_MS) return (u32)EQ_POSE_POP + 1u;
        if (d >= 0 && d < 3 * (int)EQ_POP_MS) return (u32)EQ_POSE_REST;
    }
    return eq_pose_of(r);
}

// A level in dB below full scale (2^26), in steps of 3 dB, by counting doublings: -6 for each time the level is doubled until it
// is at least full scale, and 3 back when the result reaches 2^26 x 1.414 (94906266). 0 at or above full scale, -99 for 0. For the
// tuning line only.
static inline int eq_db_of(u32 level) {
    if (level == 0u) return -99;
    if (level >= (1u << 26)) return 0;
    int db = 0;
    u32 v = level;
    for (u32 i = 0; i < 30u && v < (1u << 26); ++i) { v <<= 1; db -= 6; }
    if (v >= 94906266u) db += 3;
    return db;
}

// The roster (D-01, D-02): each band's animal for the kind at each place of the band's list of kinds, in eq.cpp's OFFERS order.
//   blue   low shelf, HP 6, HP 12, HP 24, HP 36, notch         whale, elephant x 4 (one animal whatever the slope), rhino
//   ochre  bell, notch, band-pass, low shelf                   tiger, zebra, lion, bear
//   grey   bell, notch, band-pass, high shelf                  rabbit, hedgehog, cat, squirrel
//   red    high shelf, LP 6, LP 12, LP 24, LP 36, notch        bird, bat x 4, butterfly
// Ochre's and grey's places 4 and 5 are never offered: they name the band's main animal, as kind_at falls back to the first kind.
// An animal that is not drawn yet (eq_animals.h has no ink for it) paints nothing.
static const unsigned char EQ_ROSTER[4][6] = {
    { EQ_WHALE, EQ_ELEPHANT, EQ_ELEPHANT, EQ_ELEPHANT, EQ_ELEPHANT, EQ_RHINO },
    { EQ_TIGER, EQ_ZEBRA, EQ_LION, EQ_BEAR, EQ_TIGER, EQ_TIGER },
    { EQ_RABBIT, EQ_HEDGEHOG, EQ_CAT, EQ_SQUIRREL, EQ_RABBIT, EQ_RABBIT },
    { EQ_BIRD, EQ_BAT, EQ_BAT, EQ_BAT, EQ_BAT, EQ_BUTTERFLY } };

static inline u32 eq_animal_of(u32 band, u32 index) { return (u32)EQ_ROSTER[band & 3u][index > 5u ? 0u : index]; }

// What each band's spot shows: its animal, its pose, and whether it is hidden. `page` holds each corner's kind, off bit and
// readout, `index` each band's place in its list of kinds, `r` the reactions and `ms` the frame's clock. A band switched off by a
// hold has no animal, whatever its corner shows (D-13); the effect switched off hides all four (D-14: eq_paint_animals); while a
// corner shows a gain readout its band's animal, if its kind has a gain, stands in its BIG pose (D-15); a new animal pops in
// by `ms` (D-16). Filled field by field: no struct copy.
static inline void eq_animals_fill(EqAnimalsIn& out, const EqPageIn& page, const u32* index, const EqReactAll& r, u32 ms) {
    out.effect_off = page.effect_off;
    for (u32 b = 0; b < 4u; ++b) {
        out.band[b].animal = eq_animal_of(b, index[b]);
        out.band[b].pose = eq_pose_now(r.band[b], page.band[b].kind, page.band[b].readout, ms);
        out.band[b].hidden = page.band[b].off ? 1u : 0u;
    }
}
