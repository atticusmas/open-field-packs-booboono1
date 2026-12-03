// zooq (ZooQ, formerly eq): the four-band EQ for open-field on OS 1.7.3. Through level 8 of the base (docs/level-8.md), level 7's
// kept values (docs/level-7.md) and level 10's op1f_param_heard. The filters are eq_filter.h's, tested by tests.cpp; the
// page is in layout N, painted by eq_page.h with glyphs of our own (eq_glyphs.h, made by gen_glyphs.py), tested by
// tests_page.cpp. Nothing on the page is drawn with the base's own text font.
//
// What the owner meets:
//   `zooq` in the unit's lists of effects. It stands on the unit's `nitro`: a sound saved with it keeps nitro's name and
//   knobs, switched off, and plays dry without the pack.
//   Four bands, one on each knob: blue, ochre, grey, red. On the EQ's page (T3), a corner for each band that shows its
//   frequency as heard (so an LFO moves it), and these gestures. The value a gesture changes shows in its corner for a
//   second and a half after the last change (gain, Q, or the kind's label lit), the other numerals dimmed; a turn of the
//   frequency, or a shift + click, ends it at once:
//     turn            the band's frequency (the effect's four values, in 96ths of an octave). The EQ takes the turn and sets
//                     the value itself (op1f_param_set), accelerated (eq_turn.h): a slow turn moves one 96th of an octave a
//                     detent, a fast one up to a third of an octave. The LFOs still move the values
//     shift + turn    its gain, -12 to +12 dB in half dB, on a bell and the shelves; on the other kinds (the cuts, the
//                     notch, the band-pass) the remembered gain shows greyed and stays as it is
//     press + turn    its Q preset, the first to the last, held at both ends
//     click           its next kind, the last back to the first, through what the band offers (eq_filter.h's kinds):
//       blue   low shelf, high-pass 6/12/24/36 dB/oct, notch
//       ochre  bell, notch, band-pass, low shelf
//       grey   bell, notch, band-pass, high shelf
//       red    high shelf, low-pass 6/12/24/36 dB/oct, notch
//     hold            (half a second, not turned) the band off, or on again; the click that ends the hold does nothing
//     shift + click   the band back to its first settings: kind, frequency, gain, Q, and on
//   Kind, gain, Q and on/off of each band are kept with the sound (or the master) as the member `eq_bands`.
//
// On the audio thread `process` allocates nothing, writes no line, waits for nothing; its states live in the working
// memory the base gives each place. Nothing here divides by a variable or multiplies in 64 bits.

#include "build_r6e_card.h"
#include "eq_filter.h"
#include "eq_page.h"
#include "eq_react.h"
#include "eq_turn.h"

enum { ASK = 0, BLOCK_LEVEL_8 = 44, FRAME_LEVEL_4 = 40, INPUT_LEVEL_2 = 36, SAID_MOST = 16, GESTURES_SAID_MOST = 64,
       COST_SAID_MOST = 256, METER_SAID_MOST = 256, WHOLE_SAID_MOST = 256, LEVELS_SAID_MOST = 128 };
enum { PLACES = 17, MASTER = 16, BANDS = 4, KINDS_MOST = 6, GAIN_ZERO = EQ_GAIN_ZERO, GAIN_MOST = EQ_GAINS - 1 };

extern "C" const Op1fCard op1f_card_zooq OP1F_NAMED("op1f_card_zooq");

static_assert(sizeof(Eq) <= 4096, "the recipe asks 4096 bytes a place");

// The kinds each band offers, in the order a click steps through them, and the range of its frequency (the recipe's values:
// quarter steps, 96ths of an octave above 20 Hz; EQ_FINE values a step of eq_tables.h's 24ths).
static const unsigned char OFFERS[BANDS][KINDS_MOST] = {
    { EQ_LSHELF, EQ_HP6, EQ_HP12, EQ_HP24, EQ_HP36, EQ_NOTCH },
    { EQ_BELL, EQ_NOTCH, EQ_BPASS, EQ_LSHELF, 0, 0 },
    { EQ_BELL, EQ_NOTCH, EQ_BPASS, EQ_HSHELF, 0, 0 },
    { EQ_HSHELF, EQ_LP6, EQ_LP12, EQ_LP24, EQ_LP36, EQ_NOTCH } };
static const u32 OFFERED[BANDS] = { 6, 4, 4, 6 };
static const u32 VALUE_LEAST[BANDS] = { 14 * EQ_FINE, 48 * EQ_FINE, 48 * EQ_FINE, 159 * EQ_FINE };
static const u32 VALUE_MOST[BANDS] = { 111 * EQ_FINE, 222 * EQ_FINE, 222 * EQ_FINE, 231 * EQ_FINE };
static const int VALUE_FIRST[BANDS] = { 56 * EQ_FINE, 111 * EQ_FINE, 159 * EQ_FINE, 207 * EQ_FINE };   // the recipe's `start`s

// ---------------------------------------------------------------- what a band is set to, as one word

// Bits 0 to 2 the kind, as its place in the band's list; 3 and 4 the Q preset; 5 to 10 the gain, 0 to 48 (24 is
// 0 dB); 11 the band switched off. The frame function writes them, the audio thread reads them: single words.
enum { W_Q = 3, W_GAIN = 5, W_OFF = 1 << 11, Q_FIRST = 1 };
#define EQ_WORD_FIRST ((u32)(Q_FIRST << W_Q) | (u32)(GAIN_ZERO << W_GAIN))
#define EQ_ROW_FIRST { EQ_WORD_FIRST, EQ_WORD_FIRST, EQ_WORD_FIRST, EQ_WORD_FIRST }

static inline u32 w_type(u32 w) { return w & 7u; }
static inline u32 w_q(u32 w) { return (w >> W_Q) & 3u; }
static inline u32 w_gain(u32 w) { u32 g = (w >> W_GAIN) & 63u; return g > (u32)GAIN_MOST ? (u32)GAIN_MOST : g; }
static inline u32 w_off(u32 w) { return (w & (u32)W_OFF) != 0; }
static inline u32 word_of(u32 type, u32 q, u32 gain, u32 off) {
    return (type & 7u) | ((q & 3u) << W_Q) | ((gain & 63u) << W_GAIN) | (off ? (u32)W_OFF : 0u);
}

// Places 0 to 7 the synth's slots, 8 to 15 the drum's, 16 the master. A place inside another pack (fx train's
// wagons) plays the first settings: what it may keep is step 7's.
static volatile u32 words[PLACES][BANDS] = { EQ_ROW_FIRST, EQ_ROW_FIRST, EQ_ROW_FIRST, EQ_ROW_FIRST, EQ_ROW_FIRST,
                                             EQ_ROW_FIRST, EQ_ROW_FIRST, EQ_ROW_FIRST, EQ_ROW_FIRST, EQ_ROW_FIRST,
                                             EQ_ROW_FIRST, EQ_ROW_FIRST, EQ_ROW_FIRST, EQ_ROW_FIRST, EQ_ROW_FIRST,
                                             EQ_ROW_FIRST, EQ_ROW_FIRST };
static const u32 FIRST[BANDS] = EQ_ROW_FIRST;

// What each band changes of the sound, for the page's animals: one word a band a place, the most of |out - in| over the last
// 16 blocks in the EQ's own units (full scale 2^26), written by zooq_process alone and read by the frame function. Nothing is
// written for a place inside another pack (32 and up): it has no page.
static volatile u32 levels[PLACES][BANDS];

static inline u32 held(int v, u32 least, u32 most) { return v < (int)least ? least : v > (int)most ? most : (u32)v; }

static inline u32 kind_at(u32 band, u32 w) {             // the kind the word names, switched off or not
    u32 t = w_type(w);
    return (u32)OFFERS[band][t < OFFERED[band] ? t : 0u];
}

// ---------------------------------------------------------------- the sound, on the audio thread

// What the calls cost, in two parts: the setting up (glides, filters worked out) and the filtering, with the sections
// that ran, and a fourth figure, the cycles the metering took (inside the filtering figure too: eq_block meters between the
// bands). Summed over 1024 calls on the audio thread, then handed over in single words for the frame function's log.
// A fifth figure, the whole call (zooq_process from its first line after the early return to the end of eq_block), is kept
// apart: for each section count 0 to 10 the most such call of the 1024, so the log shows the eq's own worst case at each
// count and not only the most of all of them.
static u32 cost_calls, cost_sums[4], cost_most[4];       // the audio thread's alone
static u32 cost_by[11];                                  // the audio thread's alone: the most whole call at each section count
static volatile u32 cost_handed, cost_average[4], cost_highest[4], cost_by_highest[11];

static void cost_count(u32 set_up, u32 filtering, u32 sections, u32 metering, u32 whole) {
    u32 v[4] = { set_up, filtering, sections, metering };
    for (u32 i = 0; i < 4u; ++i) {
        cost_sums[i] += v[i];
        if (v[i] > cost_most[i]) cost_most[i] = v[i];
    }
    u32 at = sections > 10u ? 10u : sections;
    if (whole > cost_by[at]) cost_by[at] = whole;
    if (++cost_calls < 1024u) return;
    for (u32 i = 0; i < 4u; ++i) {
        cost_average[i] = cost_sums[i] >> 10;
        cost_highest[i] = cost_most[i];
        cost_sums[i] = cost_most[i] = 0;
    }
    for (u32 i = 0; i < 11u; ++i) {
        cost_by_highest[i] = cost_by[i];
        cost_by[i] = 0;
    }
    cost_calls = 0;
    ++cost_handed;
}

extern "C" void zooq_process(const Op1fEffectBlock* now) OP1F_NAMED("zooq_process");
extern "C" void zooq_process(const Op1fEffectBlock* now) {
    if (now->bytes < (u32)BLOCK_LEVEL_8 || now->state == 0) return;
    u32 t_in = eq_cycles();                              // the whole call is timed from here, building set included
    const volatile u32* w = now->place < (u32)PLACES ? words[now->place] : FIRST;
    const int* v = now->values;
    EqSet set[BANDS];
    for (u32 i = 0; i < (u32)BANDS; ++i) {
        u32 x = w[i];
        u32 value = held(v[i], VALUE_LEAST[i], VALUE_MOST[i]);   // quarter steps
        set[i].step = value >> 2;
        set[i].fine = value & 3u;
        set[i].kind = w_off(x) ? (u32)EQ_OFF : kind_at(i, x);
        set[i].q = w_q(x);
        set[i].gain = w_gain(x);
    }
    Eq& e = *(Eq*)now->state;
    u32 t0 = eq_cycles(), t1 = t0;
    eq_block(e, now->left, now->right, now->frames, set, now->fresh, &t1);
    u32 t2 = eq_cycles();
    cost_count(t1 - t0, t2 - t1, e.ran, e.meter_cycles, t2 - t_in);
    eq_meter_hand(e, now->place < (u32)PLACES ? levels[now->place] : 0);
}

// ---------------------------------------------------------------- keys and knobs, on the key thread

// Totals only the input function writes, single words; the frame function takes what changed since it last looked.
static volatile int gain_turned[BANDS], q_turned[BANDS], freq_turned[BANDS];   // in 1024ths a detent
static volatile u32 freq_turns[BANDS];                   // the frequency's turns counted, so the frame ends the corner's readout
static volatile u32 kind_clicked[BANDS], resets[BANDS];
static volatile u32 presses[BANDS];                      // the knob's presses counted, a new press a new number
static volatile u32 pressed, turned_in_press, shifted_press;   // knobs held down, turned or with shift, by bit
// Written by the frame function alone: the press whose hold switched the band, so its click is not a kind.
static volatile u32 held_press[BANDS];

enum { KEY_CLICK = 54, KEY_PRESS = 61 };

extern "C" int zooq_input(const Op1fInput* e) OP1F_NAMED("zooq_input");
extern "C" int zooq_input(const Op1fInput* e) {
    if (e->bytes < (u32)INPUT_LEVEL_2) return 0;
    u32 what = e->what, key = e->key;
    if (what != (u32)OP1F_TURN && key - (u32)KEY_PRESS < (u32)BANDS) {   // a knob pressed down or let go
        u32 bit = 1u << (key - (u32)KEY_PRESS);
        if (what == (u32)OP1F_UP) {                      // the up of a down seen, whatever is on the screen now
            pressed &= ~bit;
            return 0;
        }
        if (!e->mine) return 0;
        u32 band = key - (u32)KEY_PRESS;
        ++presses[band];
        turned_in_press &= ~bit;
        if (what == (u32)OP1F_DOWN_SHIFT || e->shift) shifted_press |= bit;
        else shifted_press &= ~bit;
        pressed |= bit;
        return OP1F_SEEN;                                // the press goes on, so the unit still makes its click
    }
    if (!e->mine) return 0;
    if (what == (u32)OP1F_TURN) {
        if (key >= (u32)BANDS) return 0;
        u32 bit = 1u << key;
        if (pressed & bit) {                             // press and turn: the Q
            q_turned[key] += e->turn;
            turned_in_press |= bit;
            return 1;
        }
        if (e->shift) {                                  // shift and turn: the gain
            gain_turned[key] += e->turn;
            return 1;
        }
        freq_turned[key] += e->turn;                     // a turn: the frequency, set by the frame function, accelerated
        ++freq_turns[key];
        return 1;
    }
    if (key - (u32)KEY_CLICK < (u32)BANDS) {             // a click: the next kind; with shift, the band's first settings
        u32 band = key - (u32)KEY_CLICK, bit = 1u << band;
        u32 down = what == (u32)OP1F_DOWN || what == (u32)OP1F_DOWN_SHIFT;
        if (down && !(turned_in_press & bit) && held_press[band] != presses[band]) {
            if (what == (u32)OP1F_DOWN_SHIFT || e->shift || (shifted_press & bit)) ++resets[band];
            else ++kind_clicked[band];
        }
        return down || what == (u32)OP1F_UP;
    }
    return 0;
}

// ---------------------------------------------------------------- the kept values, on the display thread

static const char LOG_FILE[] = "op1f/zooq.cpp";           // the log shows "zooq"
static const char KEPT[] = "eq_bands";                   // the member, the card's ask of kind 6
enum { KEPT_VERSION = 1, KEPT_ROOM = 192 };

// The places told of by `changed`, by bit: a sound loaded onto a slot, its engine changed, the start.
static volatile u32 told;

static u32 place_of(unsigned where, unsigned which) {
    if (where == (unsigned)OP1F_KEEP_SYNTH && which < 8u) return which;
    if (where == (unsigned)OP1F_KEEP_DRUM && which < 8u) return 8u + which;
    if (where == (unsigned)OP1F_KEEP_MASTER) return MASTER;
    return PLACES;
}

extern "C" void zooq_changed(unsigned where, unsigned which, unsigned how) OP1F_NAMED("zooq_changed");
extern "C" void zooq_changed(unsigned where, unsigned which, unsigned how) {
    u32 p = place_of(where, which);
    if (p >= (u32)PLACES || how == (unsigned)OP1F_KEPT_SAVED) return;
    told |= 1u << p;
}

static struct {
    u32 started, riding, to_read, to_write, lines, gesture_lines;
    u32 mine[PLACES][BANDS];                             // what the frame function set the words to
    int gain_seen[BANDS], q_turn_seen[BANDS], freq_seen[BANDS];
    u32 kind_seen[BANDS], resets_seen[BANDS];
    EqTurn turn[BANDS];                                  // each frequency knob's speed (eq_turn.h)
    u32 press_seen[BANDS], press_ms[BANDS];              // the press being timed, and when the frame first saw it
    char text[KEPT_ROOM];
} keeps;

static void where_of(u32 p, unsigned* where, unsigned* which) {
    *where = p < 8u ? (unsigned)OP1F_KEEP_SYNTH : p < 16u ? (unsigned)OP1F_KEEP_DRUM : (unsigned)OP1F_KEEP_MASTER;
    *which = p < 16u ? p & 7u : 0u;
}

static const char PLACE_NAMES[3][8] = { "synth", "drum", "master" };
static const char* place_name(u32 p) { return PLACE_NAMES[p < 8u ? 0 : p < 16u ? 1 : 2]; }
static u32 place_number(u32 p) { return p < 16u ? (p & 7u) + 1u : 0u; }

static void say(const char* what, u32 p, int answer) {
    if (++keeps.lines > (u32)SAID_MOST) return;
    op1f_log(3, LOG_FILE, 1, "zooq: %s %u: %s (answer %d)", place_name(p), place_number(p), what, answer);
}

static void set_words(u32 p, const u32* w) {
    for (u32 i = 0; i < (u32)BANDS; ++i) {
        keeps.mine[p][i] = w[i];
        words[p][i] = w[i];
    }
}

static const char* skip(const char* p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
    return p;
}

static const char* number(const char* p, int* out) {
    p = skip(p);
    int negative = *p == '-';
    if (negative) ++p;
    if (*p < '0' || *p > '9') return 0;
    int v = 0;
    while (*p >= '0' && *p <= '9') {
        if (v > 100000) return 0;
        v = v * 10 + (*p - '0');
        ++p;
    }
    if (*p == '.' || *p == 'e' || *p == 'E') return 0;
    *out = negative ? -v : v;
    return skip(p);
}

static int named(const char* name, u32 n, const char* is) {
    u32 i = 0;
    while (i < n && is[i] && name[i] == is[i]) ++i;
    return i == n && is[i] == 0;
}

// The member's text: {"bands":[[kind,gain,q,on] x 4],"version":1}, kind the place in the band's list, gain in half
// dB from -24 to 24. 1 when it is that, of version 1; 0 otherwise, nothing taken. A number out of its range is held
// into it.
static int read_kept(const char* t, u32* w) {
    u32 got[BANDS];
    int bands = 0, version = -1;
    const char* p = skip(t);
    if (*p != '{') return 0;
    p = skip(p + 1);
    for (;;) {
        if (*p != '"') return 0;
        const char* name = ++p;
        while (*p && *p != '"') ++p;
        if (*p != '"') return 0;
        u32 n = (u32)(p - name);
        p = skip(p + 1);
        if (*p != ':') return 0;
        p = skip(p + 1);
        if (named(name, n, "version")) {
            p = number(p, &version);
            if (!p) return 0;
        } else if (named(name, n, "bands")) {
            if (*p != '[') return 0;
            p = skip(p + 1);
            for (u32 b = 0; b < (u32)BANDS; ++b) {
                int v[4];
                if (*p != '[') return 0;
                ++p;
                for (u32 k = 0; k < 4u; ++k) {
                    p = number(p, &v[k]);
                    if (!p || *p != (k < 3u ? ',' : ']')) return 0;
                    ++p;
                }
                got[b] = word_of(held(v[0], 0, OFFERED[b] - 1u), held(v[2], 0, 3), held(v[1] + GAIN_ZERO, 0, GAIN_MOST), v[3] == 0);
                p = skip(p);
                if (*p != (b < (u32)BANDS - 1u ? ',' : ']')) return 0;
                p = skip(p + 1);
            }
            bands = 1;
        } else {
            return 0;
        }
        if (*p == ',') { p = skip(p + 1); continue; }
        if (*p != '}' || *skip(p + 1) != 0) return 0;
        break;
    }
    if (!bands || version != KEPT_VERSION) return 0;
    for (u32 b = 0; b < (u32)BANDS; ++b) w[b] = got[b];
    return 1;
}

static void text_kept(const u32* w) {
    char* t = keeps.text;
    u32 at = put_text(t, 0, "{\"bands\":[");
    for (u32 b = 0; b < (u32)BANDS; ++b) {
        t[at++] = '[';
        at = put_int(t, at, (int)w_type(w[b]));
        t[at++] = ',';
        at = put_int(t, at, (int)w_gain(w[b]) - GAIN_ZERO);
        t[at++] = ',';
        at = put_int(t, at, (int)w_q(w[b]));
        t[at++] = ',';
        at = put_int(t, at, w_off(w[b]) ? 0 : 1);
        t[at++] = ']';
        if (b < (u32)BANDS - 1u) t[at++] = ',';
    }
    at = put_text(t, at, "],\"version\":");
    at = put_int(t, at, KEPT_VERSION);
    t[at++] = '}';
    t[at] = 0;
}

// A place's settings from its sound (or the master): 0 when done, OP1F_NOT_NOW to ask again at the next frame.
static int read_place(u32 p) {
    unsigned where, which;
    where_of(p, &where, &which);
    int got = op1f_value_get(&op1f_card_zooq, where, which, KEPT, keeps.text, sizeof keeps.text);
    if (got == OP1F_NOT_NOW) return got;
    u32 w[BANDS] = { FIRST[0], FIRST[1], FIRST[2], FIRST[3] };
    if (got >= 0) {
        if (!read_kept(keeps.text, w)) say("its eq_bands could not be read: the first settings", p, got);
        else say("its bands read", p, got);
    } else if (got != OP1F_NO_FILE) {
        say("its eq_bands could not be had: the first settings", p, got);
    }
    set_words(p, w);
    keeps.to_write &= ~(1u << p);                        // the sound's own settings win over a change not yet kept
    return 0;
}

static int write_place(u32 p) {
    unsigned where, which;
    where_of(p, &where, &which);
    text_kept(keeps.mine[p]);
    int answer = op1f_value_set(&op1f_card_zooq, where, which, KEPT, keeps.text);
    if (answer == OP1F_NOT_NOW) return answer;
    if (answer != 0) say("its bands not kept", p, answer);
    return 0;
}

// ---------------------------------------------------------------- the gestures, taken by the frame function

static int steps_of(int total, int* seen) {              // whole steps of a knob since last time, the rest kept
    int d = total - *seen;
    int steps = d >> 10;                                 // 1024 a step: a power of two
    *seen += steps << 10;
    return steps;
}

enum { HOLD_MS = 500 };

static void say_gesture(u32 p, u32 b, const char* what) {
    if (++keeps.gesture_lines > (u32)GESTURES_SAID_MOST) return;
    op1f_log(3, LOG_FILE, 6, "zooq: %s %u, band %u: %s", place_name(p), place_number(p), b + 1u, what);
}

// A knob held half a second without a turn, nor shift: the band off, or on again, once for the press. The frame
// times it, from the first frame that saw the press.
static void take_holds(u32 p, u32 ms) {
    u32 down = pressed, turned = turned_in_press, shifted = shifted_press;
    for (u32 b = 0; b < (u32)BANDS; ++b) {
        u32 bit = 1u << b, press = presses[b];
        if (!(down & bit) || (turned & bit) || (shifted & bit)) continue;
        if (press != keeps.press_seen[b]) {
            keeps.press_seen[b] = press;
            keeps.press_ms[b] = ms;
            continue;
        }
        if (held_press[b] == press || ms - keeps.press_ms[b] < (u32)HOLD_MS) continue;
        held_press[b] = press;                           // its click, when the knob comes up, is not a kind
        if (p >= (u32)PLACES) continue;
        u32 w = keeps.mine[p][b];
        keeps.mine[p][b] = word_of(w_type(w), w_q(w), w_gain(w), !w_off(w));
        words[p][b] = keeps.mine[p][b];
        keeps.to_write |= 1u << p;
        say_gesture(p, b, w_off(w) ? "held: on again" : "held: off");
    }
}

// The readouts of the four corners: which value each shows and until when. Written and read by the frame function only.
// freq_seen: the turns of each frequency the frame has seen; a turn ends that corner's readout at once (an LFO is no turn).
static struct { EqReadout band[BANDS]; u32 where; u32 freq_seen[BANDS]; } readouts;

// What each band's animal is doing: the frame function's alone. The animals follow the place whose page is up.
static EqReactAll animals;

// What the animals' levels were over the last 256 frames with the page up, for tuning the thresholds from the unit's log (D-12):
// the most level of each band, the frames it moved (strength above 0) and the frames at strength 3. The frame function's alone.
static struct { u32 frames, lines, most[BANDS], moving[BANDS], strong[BANDS]; } tuning;

static void tuning_clear() {
    tuning.frames = 0;
    for (u32 b = 0; b < (u32)BANDS; ++b) tuning.most[b] = tuning.moving[b] = tuning.strong[b] = 0;
}

// Every 256 frames with the page up, a line when a band moved, for the place whose page is up: for each band, blue to red, the
// most level in dB below full scale (3 dB steps), the frames it moved and the frames at strength 3. 128 lines at most.
static void say_levels(u32 place) {
    u32 moved = 0;
    for (u32 b = 0; b < (u32)BANDS; ++b) moved |= tuning.moving[b];
    if (moved && ++tuning.lines <= (u32)LEVELS_SAID_MOST)
        op1f_log(3, LOG_FILE, 8, "zooq: 256 frames of place %u: most %d/%d/%d/%d dB, moving %u/%u/%u/%u, strength 3 %u/%u/%u/%u", place,
                 eq_db_of(tuning.most[0]), eq_db_of(tuning.most[1]), eq_db_of(tuning.most[2]), eq_db_of(tuning.most[3]),
                 tuning.moving[0], tuning.moving[1], tuning.moving[2], tuning.moving[3],
                 tuning.strong[0], tuning.strong[1], tuning.strong[2], tuning.strong[3]);
    tuning_clear();
}

// What the input function noted since the last frame, onto the place whose page is up (nowhere when none is).
static void take_gestures(u32 p, u32 ms) {
    for (u32 b = 0; b < (u32)BANDS; ++b) {
        int gain = steps_of(gain_turned[b], &keeps.gain_seen[b]);
        int qs = steps_of(q_turned[b], &keeps.q_turn_seen[b]);
        u32 clicks = kind_clicked[b] - keeps.kind_seen[b];
        keeps.kind_seen[b] += clicks;
        u32 reset = resets[b] - keeps.resets_seen[b];
        keeps.resets_seen[b] += reset;
        if (p < (u32)PLACES && reset) {                  // the band's first settings, its frequency too
            keeps.mine[p][b] = FIRST[b];
            words[p][b] = FIRST[b];
            keeps.to_write |= 1u << p;
            eq_readout_clear(readouts.band[b]);          // the band is back at its first settings: no readout
            int answer = op1f_param_set(&op1f_card_zooq, ASK, p, b, VALUE_FIRST[b]);
            say_gesture(p, b, answer == 0 ? "shift+click: its first settings" : "shift+click: its first settings, but not its frequency");
            continue;
        }
        if (p >= (u32)PLACES || (gain == 0 && qs == 0 && clicks == 0)) continue;
        u32 w = keeps.mine[p][b];
        u32 t = w_type(w) < OFFERED[b] ? w_type(w) : 0u;
        for (u32 c = clicks & 7u; c > 0u; --c) t = t + 1u < OFFERED[b] ? t + 1u : 0u;   // the next kind, the last back to the first
        eq_react_turn(animals, b, w_type(w), t, (int)clicks, ms);   // a click that moves the kind pops the new animal in (D-16)
        u32 kind_now = (u32)OFFERS[b][t];                // the kind after this frame's clicks
        u32 g = eq_gain_after(kind_now, w_gain(w), gain);   // D-13: a kind without gain keeps the gain it has
        u32 q = held((int)w_q(w) + qs, 0, 3);            // press and turn: the Q, held at both ends
        u32 next = word_of(t, q, g, w_off(w));
        if (next != w) {                                 // nothing changed (shift+turn on a notch): nothing to keep
            keeps.mine[p][b] = next;
            words[p][b] = next;
            keeps.to_write |= 1u << p;
        }
        // Two gestures in one frame: the gain over the Q over the type (a gain on a kind without gain shows greyed).
        u32 what = eq_readout_pick(gain, (int)clicks, qs != 0 ? 1u : 0u);
        if (what != (u32)EQ_READ_NONE) eq_readout_set(readouts.band[b], what, ms);
        if (++keeps.gesture_lines <= (u32)GESTURES_SAID_MOST)
            op1f_log(3, LOG_FILE, 2, "zooq: %s %u, band %u: clicks %u, press+turn %d, shift+turn %d: kind %u, gain %d, q %u",
                     place_name(p), place_number(p), b + 1u, clicks, qs, gain, t, (int)g - GAIN_ZERO, q);
    }
}

// The frequency's turns since the last frame, accelerated (eq_turn.h), onto the place whose page is up: the value set with
// op1f_param_set, so the sound plays it at the next block and the unit's save keeps it. A turn with no place up is let go,
// but every frame lets each knob's speed leak away. The value moved from is the one this frame function set last, while the
// base hands back one within 1 of it, so a value the knob's row rounds down cannot hold a slow turn where it is.
// Once a turn has come to rest (its speed back to 0), a line: its detents, the values moved, the most values a detent, and
// how long it took. 64 at most.
enum { FREQ_SAID_MOST = 64 };
static struct {
    int last[BANDS];                                     // the value set last, and at which place (PLACES for none)
    u32 last_at[BANDS];
    int detents[BANDS], moved[BANDS];                    // the turn being told of: detents in 1024ths, values moved
    u32 most[BANDS], from_ms[BANDS], active[BANDS];      // the most values a detent, in 256ths
    u32 lines;
} freq = { { 0, 0, 0, 0 }, { PLACES, PLACES, PLACES, PLACES }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 },
           { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, 0 };

static void take_frequency(u32 p, u32 ms) {
    for (u32 b = 0; b < (u32)BANDS; ++b) {
        int total = freq_turned[b];
        int d = total - keeps.freq_seen[b];
        keeps.freq_seen[b] = total;
        if (p >= (u32)PLACES) d = 0;                     // no place up: the turn is let go
        EqTurn& t = keeps.turn[b];
        int moved = eq_turn_step(t, d, ms);
        if (d != 0) {
            if (!freq.active[b]) { freq.active[b] = 1; freq.detents[b] = 0; freq.moved[b] = 0; freq.most[b] = 0; freq.from_ms[b] = ms; }
            freq.detents[b] += d;
            u32 g = eq_turn_gain(t.speed);
            if (g > freq.most[b]) freq.most[b] = g;
        }
        if (moved != 0 && p < (u32)PLACES) {
            int v = 0;
            if (op1f_param_get(&op1f_card_zooq, ASK, p, b, &v) == 0) {
                if (freq.last_at[b] == p && v - freq.last[b] <= 1 && freq.last[b] - v <= 1) v = freq.last[b];
                int next = (int)held(v + moved, VALUE_LEAST[b], VALUE_MOST[b]);
                if (next != v && op1f_param_set(&op1f_card_zooq, ASK, p, b, next) == 0) {
                    freq.moved[b] += next - v;
                    freq.last[b] = next;
                    freq.last_at[b] = p;
                }
            }
        }
        if (freq.active[b] && t.speed == 0) {            // the turn has come to rest: tell of it
            freq.active[b] = 0;
            if (++freq.lines <= (u32)FREQ_SAID_MOST && p < (u32)PLACES)
                op1f_log(3, LOG_FILE, 10, "zooq: %s %u, band %u: frequency turned %d detents, moved %d values, most %u.%02u a detent, over %u ms",
                         place_name(p), place_number(p), b + 1u, freq.detents[b] / 1024, freq.moved[b], freq.most[b] >> 8,
                         ((freq.most[b] & 255u) * 100u) >> 8, ms - freq.from_ms[b]);
        }
    }
}

// ---------------------------------------------------------------- the page, on the display thread

static volatile u32 shown_where, shown_how;               // written by `shown`, read by the frame function

extern "C" void zooq_shown(unsigned where, unsigned how) OP1F_NAMED("zooq_shown");
extern "C" void zooq_shown(unsigned where, unsigned how) {
    shown_where = where;
    shown_how = how;
}

static_assert(EQ_COLOUR(0x7a, 0xa4, 0xcc) == OP1F_COLOUR(0x7a, 0xa4, 0xcc), "eq_page.h's colour is the base's");

// What eq_page.h paints through: the base's paint calls, on this frame's canvas.
struct PackSink {
    void* canvas;
    void mask(int x, int y, int w, int h, const unsigned char* cover, int stride, unsigned colour) {
        op1f_paint_mask(canvas, x, y, w, h, cover, stride, colour);
    }
    void box(int x, int y, int w, int h, unsigned colour) { op1f_paint_box(canvas, x, y, w, h, colour); }
};

// The page of layout N (eq_page.h), the glyphs our own (eq_glyphs.h): the four frequency numerals, each as heard. The
// page's input is filled field by field: a whole-struct copy or clear might call memcpy or memset, which the pack may not.
static void paint(void* canvas, u32 where, u32 how, u32 ms) {
    EqPageIn page;
    u32 index[BANDS];
    page.effect_off = (how & (u32)OP1F_SHOWN_OFF) != 0;
    for (u32 b = 0; b < (u32)BANDS; ++b) {
        u32 w = where < (u32)PLACES ? keeps.mine[where][b] : FIRST[b];
        index[b] = w_type(w);
        EqCornerIn& c = page.band[b];
        c.kind = kind_at(b, w);
        c.q = w_q(w);
        c.gain = w_gain(w);
        c.off = w_off(w);
        c.readout = eq_readout_live(readouts.band[b], ms);
        int value = 0;
        c.heard = op1f_param_heard(&op1f_card_zooq, ASK, where, b, &value) == 0;
        c.hz = c.heard ? eq_hz_of_fine(held(value, VALUE_LEAST[b], VALUE_MOST[b])) : 0u;
    }
    PackSink sink = { canvas };
    eq_paint_page(sink, page);
    EqAnimalsIn anim;                                    // what eq_react.h decides: the animals are painted over the ground line
    eq_animals_fill(anim, page, index, animals, ms);
    eq_paint_animals(sink, anim);
}

static struct { u32 said, lines, stood, refusal_said; } page;

// The page stands in as the base's blank page, which the pack paints itself: so the base paints no title (the effect's name)
// at its top. Asked at every frame until the base takes it (it answers 1), once a start; a refusal is said once, and the
// page then shows the base's blank page with the name on it, as before.
static void stand_in() {
    if (page.stood) return;
    if (op1f_page_stand_in(&op1f_card_zooq, ASK, 0)) {
        page.stood = 1;
        op1f_log(3, LOG_FILE, 11, "zooq: its page stands in as the base's blank page, painted by the pack, with no title");
    } else if (!page.refusal_said) {
        page.refusal_said = 1;
        op1f_log(2, LOG_FILE, 12, "zooq: the base did not take its page; T3 shows the base's blank page with its name");
    }
}

// A line when the page comes onto the screen or goes, or the effect is switched on or off under it: the first 16.
static void say_page(u32 how, u32 where) {
    u32 up = how & (u32)OP1F_SHOWN_UP, off = how & (u32)OP1F_SHOWN_OFF;
    u32 said = up ? (up | off | ((where & 63u) << 4)) : 0u;
    if (said == page.said) return;
    page.said = said;
    if (++page.lines > (u32)SAID_MOST) return;
    if (up) op1f_log(3, LOG_FILE, 3, "zooq: its page is on the screen for place %u, switched %s", where, off ? "off" : "on");
    else op1f_log(3, LOG_FILE, 4, "zooq: its page is no longer on the screen");
}

static struct { u32 seen, lines, sections, quiet, metering_lines, whole_lines, whole_high; } cost;

// A line when the most sections of 1024 calls changed, or when the most whole call of its window (the largest of the
// cost_by_highest figures) is above every earlier window's, else one in 16 (about every 12 s at two places): 256 at most. So
// the worst window always shows, and a run of quiet windows after a first one cannot hide it. The filtering figure of the id 5
// line includes the metering (its own id 7 line follows it, 256 at most), and the id 9 line follows them under a cap of its
// own: the most whole call at each section count 0 to 10, 0 where no call had that many. The text of the first line is the
// one the unit-run records of version 8 parse, and stays as it was; so does the id 7 line's.
static void say_cost() {
    u32 handed = cost_handed;
    if (handed == cost.seen) return;
    cost.seen = handed;
    u32 sections = cost_highest[2], whole = 0, by[11];
    for (u32 i = 0; i < 11u; ++i) {
        by[i] = cost_by_highest[i];
        if (by[i] > whole) whole = by[i];
    }
    u32 higher = whole > cost.whole_high;
    if (higher) cost.whole_high = whole;
    if (sections == cost.sections && !higher && ++cost.quiet < 16u) return;
    cost.sections = sections;
    cost.quiet = 0;
    if (++cost.lines > (u32)COST_SAID_MOST) return;
    op1f_log(3, LOG_FILE, 5, "zooq: 1024 calls: setting up %u cycles on average, %u most; filtering %u on average, %u most; sections %u on average, %u most",
             cost_average[0], cost_highest[0], cost_average[1], cost_highest[1], cost_average[2], cost_highest[2]);
    if (++cost.metering_lines <= (u32)METER_SAID_MOST)
        op1f_log(3, LOG_FILE, 7, "zooq: metering, 1024 calls: %u cycles on average, %u most", cost_average[3], cost_highest[3]);
    if (++cost.whole_lines <= (u32)WHOLE_SAID_MOST)
        op1f_log(3, LOG_FILE, 9, "zooq: 1024 calls, the most a call by sections 0 to 10: %u %u %u %u %u %u %u %u %u %u %u",
                 by[0], by[1], by[2], by[3], by[4], by[5], by[6], by[7], by[8], by[9], by[10]);
}

extern "C" void zooq_frame(const Op1fFrame* now) OP1F_NAMED("zooq_frame");
extern "C" void zooq_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    stand_in();
    if (!keeps.started) {
        keeps.started = 1;
        for (u32 p = 0; p < (u32)PLACES; ++p)
            for (u32 b = 0; b < (u32)BANDS; ++b) keeps.mine[p][b] = FIRST[b];
        keeps.to_read = (1u << PLACES) - 1u;
    }
    // Read the settings of the places that ride the EQ and were loaded, or have just begun to ride it.
    u32 riding = op1f_riding(&op1f_card_zooq, ASK) & ((1u << PLACES) - 1u);
    keeps.to_read |= told | (riding & ~keeps.riding);
    told = 0;
    keeps.riding = riding;
    keeps.to_read &= riding;                             // one that rides later is read then
    for (u32 p = 0; p < (u32)PLACES; ++p)
        if ((keeps.to_read >> p) & 1u)
            if (read_place(p) == 0) keeps.to_read &= ~(1u << p);
    u32 how = shown_how, where = shown_where;
    u32 up = now->page == &op1f_card_zooq && (how & (u32)OP1F_SHOWN_UP);
    u32 ready = where < (u32)PLACES && !((keeps.to_read >> where) & 1u);
    u32 shown = up && ready ? where : (u32)PLACES;
    if (shown != readouts.where) {                       // the page left, or another place's came up: no stale readout
        for (u32 b = 0; b < (u32)BANDS; ++b) eq_readout_clear(readouts.band[b]);
        eq_react_clear(animals);                         // nor a stale animal: the levels of this place are read afresh
        tuning_clear();
        readouts.where = shown;
    }
    for (u32 b = 0; b < (u32)BANDS; ++b) {
        u32 turns = freq_turns[b];
        if (turns != readouts.freq_seen[b]) {            // the frequency was turned: its corner goes back to it at once
            readouts.freq_seen[b] = turns;
            eq_readout_clear(readouts.band[b]);
        }
    }
    take_holds(shown, now->ms);
    take_gestures(shown, now->ms);
    take_frequency(up && where < (u32)PLACES ? where : (u32)PLACES, now->ms);
    if (shown < (u32)PLACES) {                           // the animals follow the place whose page is up
        EqReactIn in[BANDS];
        for (u32 b = 0; b < (u32)BANDS; ++b) {
            u32 w = keeps.mine[shown][b];
            eq_react_kind(animals, b, w_type(w), now->ms, 0);   // a load, a reset, a hold or a page coming up swaps the animal quietly
            in[b].word = levels[shown][b];
            in[b].kind = kind_at(b, w);
            in[b].gain = w_gain(w);
            in[b].off = w_off(w);
        }
        eq_react_step(animals, in, now->ms);
        for (u32 b = 0; b < (u32)BANDS; ++b) {
            const EqReact& a = animals.band[b];
            if (a.level > tuning.most[b]) tuning.most[b] = a.level;
            if (a.strength > 0u) ++tuning.moving[b];
            if (a.strength >= 3u) ++tuning.strong[b];
        }
        if (++tuning.frames >= 256u) say_levels(shown);
    }
    for (u32 p = 0; p < (u32)PLACES; ++p)
        if ((keeps.to_write >> p) & 1u)
            if (write_place(p) == 0) keeps.to_write &= ~(1u << p);
    say_page(how, where);
    say_cost();
    if (up && now->canvas != 0) paint(now->canvas, where, how, now->ms);
}
