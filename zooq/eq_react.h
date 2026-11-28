// What each band's animal does, in whole numbers only: no floating point, no division, no library. The same source is
// compiled for the unit (eq.cpp) and, by tests_page.cpp, on a computer. Every plain function here is `static inline`: an
// unused plain static function fails the unit's -Werror build. Nothing newer than C++11.
//
// The audio thread hands over one word a band: the most the band changed the sound by over the last 16 blocks (eq_filter.h's
// metering), in the EQ's own units, where full scale is 2^26. The frame function turns that word into a strength (0 to
// 3), and the strength into a loop of four poses, one pose a tick of EQ_TICK_MS by the frame function's own clock.
// eq_animals_fill is the one place that decides what each band's spot shows; eq.cpp's paint() and the Mac checks call it.
#pragma once

#include "eq_page.h"

// Where each strength starts, as a change of the sound below full scale (D-12: first values of ours, tuned from the unit):
//   EQ_T1  -48 dB   267,165     small
//   EQ_T2  -30 dB   2,122,169   medium
//   EQ_T3  -12 dB   16,856,984  big
// and the tick of the loop (D-10): rest, build, peak, settle at about 120 ms a frame.
enum { EQ_T1 = 267165, EQ_T2 = 2122169, EQ_T3 = 16856984, EQ_TICK_MS = 120, EQ_FRAME_MS = 17, EQ_DECAY_MOST = 8, EQ_LEVEL_MOST = 1 << 28 };

// What the frame function knows of a band: the level word the audio thread handed over, and the band's settings.
struct EqReactIn { u32 word, kind, gain, off; };
// What a band's animal is doing: its level and strength, and its phase in the loop (0 rest, 1 build, 2 peak, 3 settle).
struct EqReact { u32 level, strength, phase; };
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
    for (u32 b = 0; b < 4u; ++b) r.band[b].level = r.band[b].strength = r.band[b].phase = 0;
    r.tick_at = r.started = r.frame_at = 0;
}

// One frame: each band's level and strength from its word, and when the clock has come to the tick, every band's phase one
// step on. The tick is compared by the signed difference, so a clock that wraps does no harm, and goes on at most once a
// frame: a stalled frame does not spin. The first call after a clear starts the clock.
static inline void eq_react_step(EqReactAll& r, const EqReactIn* in, u32 ms) {
    if (!r.started) {
        r.started = 1;
        r.tick_at = ms + (u32)EQ_TICK_MS;
    }
    for (u32 b = 0; b < 4u; ++b) {
        r.band[b].level = in[b].word;
        r.band[b].strength = eq_strength(in[b].word);
    }
    if ((int)(ms - r.tick_at) < 0) return;
    for (u32 b = 0; b < 4u; ++b) r.band[b].phase = eq_next_phase(r.band[b].phase, r.band[b].strength);
    r.tick_at += (u32)EQ_TICK_MS;
    if ((int)(ms - r.tick_at) >= 0) r.tick_at = ms + (u32)EQ_TICK_MS;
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

static const unsigned short EQ_COMP_Q8[25] = { 0 };
static inline u32 eq_level_for(u32 word, u32 kind, u32 gain) { (void)word; (void)kind; (void)gain; return 0; }
static inline u32 eq_pose_now(const EqReact& r, u32 kind, u32 readout) { (void)kind; (void)readout; return eq_pose_of(r); }
static inline int eq_db_of(u32 level) { (void)level; return 0; }

static inline u32 eq_animal_of(u32 band, u32 index) { return (u32)EQ_ROSTER[band & 3u][index > 5u ? 0u : index]; }

// What each band's spot shows: its animal, its pose, and whether it is hidden. `page` holds each corner's kind, off bit and
// readout, `index` each band's place in its list of kinds, `r` the reactions and `ms` the frame's clock. Filled field by field:
// no struct copy.
static inline void eq_animals_fill(EqAnimalsIn& out, const EqPageIn& page, const u32* index, const EqReactAll& r, u32 ms) {
    (void)ms;
    out.effect_off = page.effect_off;
    for (u32 b = 0; b < 4u; ++b) {
        out.band[b].animal = eq_animal_of(b, index[b]);
        out.band[b].pose = eq_pose_of(r.band[b]);
        out.band[b].hidden = 0;
    }
}
