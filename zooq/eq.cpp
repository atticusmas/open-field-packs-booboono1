// eq, step 4: the four-band EQ for open-field on OS 1.7.3. Through level 8 of the base (docs/level-8.md), level 7's
// kept values (docs/level-7.md) and level 10's op1f_param_heard. The filters are eq_filter.h's, tested by tests.cpp.
//
// What the owner meets:
//   `eq` in the unit's lists of effects. It stands on the unit's `nitro`: a sound saved with it keeps nitro's name and
//   knobs, switched off, and plays dry without the pack.
//   Four bands, one on each knob: blue, ochre, grey, red. On the EQ's page (T3):
//     turn            the band's frequency (the effect's four values: the unit turns them, and the LFOs move them)
//     shift + turn    its gain, -12 to +12 dB in half dB (kept even while the band's kind has none)
//     click           its next Q preset, the last back to the first
//     press + turn    its kind, through what the band offers (eq_filter.h's kinds):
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

enum { ASK = 0, BLOCK_LEVEL_8 = 44, FRAME_LEVEL_4 = 40, INPUT_LEVEL_2 = 36, SAID_MOST = 16, GESTURES_SAID_MOST = 64,
       COST_SAID_MOST = 256 };
enum { PLACES = 17, MASTER = 16, BANDS = 4, KINDS_MOST = 6, GAIN_ZERO = EQ_GAIN_ZERO, GAIN_MOST = EQ_GAINS - 1 };

extern "C" const Op1fCard op1f_card_eq OP1F_NAMED("op1f_card_eq");

static_assert(sizeof(Eq) <= 4096, "the recipe asks 4096 bytes a place");

// The kinds each band offers, in the order press and turn steps through them, and the range of its frequency (the
// recipe's values: steps of a 24th of an octave above 20 Hz).
static const unsigned char OFFERS[BANDS][KINDS_MOST] = {
    { EQ_LSHELF, EQ_HP6, EQ_HP12, EQ_HP24, EQ_HP36, EQ_NOTCH },
    { EQ_BELL, EQ_NOTCH, EQ_BPASS, EQ_LSHELF, 0, 0 },
    { EQ_BELL, EQ_NOTCH, EQ_BPASS, EQ_HSHELF, 0, 0 },
    { EQ_HSHELF, EQ_LP6, EQ_LP12, EQ_LP24, EQ_LP36, EQ_NOTCH } };
static const u32 OFFERED[BANDS] = { 6, 4, 4, 6 };
static const u32 STEP_LEAST[BANDS] = { 14, 48, 48, 159 }, STEP_MOST[BANDS] = { 111, 222, 222, 231 };
static const int STEP_FIRST[BANDS] = { 56, 111, 159, 207 };   // the recipe's `start` of each value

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

static inline u32 held(int v, u32 least, u32 most) { return v < (int)least ? least : v > (int)most ? most : (u32)v; }

static inline u32 kind_at(u32 band, u32 w) {             // the kind the word names, switched off or not
    u32 t = w_type(w);
    return (u32)OFFERS[band][t < OFFERED[band] ? t : 0u];
}

// ---------------------------------------------------------------- the sound, on the audio thread

// What the calls cost, in two parts: the setting up (glides, filters worked out) and the filtering, with the sections
// that ran. Summed over 1024 calls on the audio thread, then handed over in single words for the frame function's log.
static u32 cost_calls, cost_sums[3], cost_most[3];       // the audio thread's alone
static volatile u32 cost_handed, cost_average[3], cost_highest[3];

static void cost_count(u32 set_up, u32 filtering, u32 sections) {
    u32 v[3] = { set_up, filtering, sections };
    for (u32 i = 0; i < 3u; ++i) {
        cost_sums[i] += v[i];
        if (v[i] > cost_most[i]) cost_most[i] = v[i];
    }
    if (++cost_calls < 1024u) return;
    for (u32 i = 0; i < 3u; ++i) {
        cost_average[i] = cost_sums[i] >> 10;
        cost_highest[i] = cost_most[i];
        cost_sums[i] = cost_most[i] = 0;
    }
    cost_calls = 0;
    ++cost_handed;
}

static u32 sections_of(const EqFilt& f) { return f.kind == (u32)EQ_OFF ? 0u : f.sections ? f.sections : 1u; }

static u32 sections_run(const Eq& e) {
    u32 n = 0;
    for (u32 i = 0; i < (u32)BANDS; ++i) {
        const EqBand& b = e.band[i];
        u32 fading = b.fade < (u32)EQ_FADE_BLOCKS;
        if (b.idle || (b.type == (u32)EQ_OFF && !fading)) continue;
        n += sections_of(b.c);
        if (fading) n += sections_of(b.o);
    }
    return n;
}

extern "C" void eq_process(const Op1fEffectBlock* now) OP1F_NAMED("eq_process");
extern "C" void eq_process(const Op1fEffectBlock* now) {
    if (now->bytes < (u32)BLOCK_LEVEL_8 || now->state == 0) return;
    const volatile u32* w = now->place < (u32)PLACES ? words[now->place] : FIRST;
    const int* v = now->values;
    EqSet set[BANDS];
    for (u32 i = 0; i < (u32)BANDS; ++i) {
        u32 x = w[i];
        set[i].step = held(v[i], STEP_LEAST[i], STEP_MOST[i]);
        set[i].kind = w_off(x) ? (u32)EQ_OFF : kind_at(i, x);
        set[i].q = w_q(x);
        set[i].gain = w_gain(x);
    }
    Eq& e = *(Eq*)now->state;
    u32 t0 = eq_cycles(), t1 = t0;
    eq_block(e, now->left, now->right, now->frames, set, now->fresh, &t1);
    u32 t2 = eq_cycles();
    cost_count(t1 - t0, t2 - t1, sections_run(e));
}

// ---------------------------------------------------------------- keys and knobs, on the key thread

// Totals only the input function writes, single words; the frame function takes what changed since it last looked.
static volatile int gain_turned[BANDS], kind_turned[BANDS];
static volatile u32 q_clicked[BANDS], resets[BANDS];
static volatile u32 presses[BANDS];                      // the knob's presses counted, a new press a new number
static volatile u32 pressed, turned_in_press, shifted_press;   // knobs held down, turned or with shift, by bit
// Written by the frame function alone: the press whose hold switched the band, so its click is not a Q.
static volatile u32 held_press[BANDS];

enum { KEY_CLICK = 54, KEY_PRESS = 61 };

extern "C" int eq_input(const Op1fInput* e) OP1F_NAMED("eq_input");
extern "C" int eq_input(const Op1fInput* e) {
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
        if (pressed & bit) {                             // press and turn: the kind
            kind_turned[key] += e->turn;
            turned_in_press |= bit;
            return 1;
        }
        if (e->shift) {                                  // shift and turn: the gain
            gain_turned[key] += e->turn;
            return 1;
        }
        return 0;                                        // a turn: the unit turns the frequency
    }
    if (key - (u32)KEY_CLICK < (u32)BANDS) {             // a click: the next Q; with shift, the band's first settings
        u32 band = key - (u32)KEY_CLICK, bit = 1u << band;
        u32 down = what == (u32)OP1F_DOWN || what == (u32)OP1F_DOWN_SHIFT;
        if (down && !(turned_in_press & bit) && held_press[band] != presses[band]) {
            if (what == (u32)OP1F_DOWN_SHIFT || e->shift || (shifted_press & bit)) ++resets[band];
            else ++q_clicked[band];
        }
        return down || what == (u32)OP1F_UP;
    }
    return 0;
}

// ---------------------------------------------------------------- the kept values, on the display thread

static const char LOG_FILE[] = "op1f/eq.cpp";             // the log shows "eq"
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

extern "C" void eq_changed(unsigned where, unsigned which, unsigned how) OP1F_NAMED("eq_changed");
extern "C" void eq_changed(unsigned where, unsigned which, unsigned how) {
    u32 p = place_of(where, which);
    if (p >= (u32)PLACES || how == (unsigned)OP1F_KEPT_SAVED) return;
    told |= 1u << p;
}

static struct {
    u32 started, riding, to_read, to_write, lines, gesture_lines;
    u32 mine[PLACES][BANDS];                             // what the frame function set the words to
    int gain_seen[BANDS], kind_seen[BANDS];
    u32 q_seen[BANDS], resets_seen[BANDS];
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
    op1f_log(3, LOG_FILE, 1, "eq: %s %u: %s (answer %d)", place_name(p), place_number(p), what, answer);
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

static u32 put_text(char* out, u32 at, const char* text) {
    while (*text) out[at++] = *text++;
    return at;
}

static u32 put_digits(char* out, u32 at, u32 n) {        // n from 0 to 99,999, no division
    static const u32 TENS[5] = { 10000, 1000, 100, 10, 1 };
    u32 started = 0;
    for (u32 i = 0; i < 5u; ++i) {
        u32 d = 0;
        while (n >= TENS[i]) { n -= TENS[i]; ++d; }
        if (d || started || i == 4u) { out[at++] = (char)('0' + d); started = 1; }
    }
    return at;
}

static u32 put_int(char* out, u32 at, int n) {
    if (n < 0) { out[at++] = '-'; n = -n; }
    return put_digits(out, at, (u32)n);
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
    int got = op1f_value_get(&op1f_card_eq, where, which, KEPT, keeps.text, sizeof keeps.text);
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
    int answer = op1f_value_set(&op1f_card_eq, where, which, KEPT, keeps.text);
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
    op1f_log(3, LOG_FILE, 6, "eq: %s %u, band %u: %s", place_name(p), place_number(p), b + 1u, what);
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
        held_press[b] = press;                           // its click, when the knob comes up, is not a Q
        if (p >= (u32)PLACES) continue;
        u32 w = keeps.mine[p][b];
        keeps.mine[p][b] = word_of(w_type(w), w_q(w), w_gain(w), !w_off(w));
        words[p][b] = keeps.mine[p][b];
        keeps.to_write |= 1u << p;
        say_gesture(p, b, w_off(w) ? "held: on again" : "held: off");
    }
}

// What the input function noted since the last frame, onto the place whose page is up (nowhere when none is).
static void take_gestures(u32 p) {
    for (u32 b = 0; b < (u32)BANDS; ++b) {
        int gain = steps_of(gain_turned[b], &keeps.gain_seen[b]);
        int kind = steps_of(kind_turned[b], &keeps.kind_seen[b]);
        u32 clicks = q_clicked[b] - keeps.q_seen[b];
        keeps.q_seen[b] += clicks;
        u32 reset = resets[b] - keeps.resets_seen[b];
        keeps.resets_seen[b] += reset;
        if (p < (u32)PLACES && reset) {                  // the band's first settings, its frequency too
            keeps.mine[p][b] = FIRST[b];
            words[p][b] = FIRST[b];
            keeps.to_write |= 1u << p;
            int answer = op1f_param_set(&op1f_card_eq, ASK, p, b, STEP_FIRST[b]);
            say_gesture(p, b, answer == 0 ? "shift+click: its first settings" : "shift+click: its first settings, but not its frequency");
            continue;
        }
        if (p >= (u32)PLACES || (gain == 0 && kind == 0 && clicks == 0)) continue;
        u32 w = keeps.mine[p][b];
        u32 t = held((int)w_type(w) + kind, 0, OFFERED[b] - 1u);
        u32 g = held((int)w_gain(w) + gain, 0, GAIN_MOST);
        u32 q = (w_q(w) + clicks) & 3u;
        keeps.mine[p][b] = word_of(t, q, g, w_off(w));
        words[p][b] = keeps.mine[p][b];
        keeps.to_write |= 1u << p;
        if (++keeps.gesture_lines <= (u32)GESTURES_SAID_MOST)
            op1f_log(3, LOG_FILE, 2, "eq: %s %u, band %u: press+turn %d, shift+turn %d, clicks %u: kind %u, gain %d, q %u",
                     place_name(p), place_number(p), b + 1u, kind, gain, clicks, t, (int)g - GAIN_ZERO, q);
    }
}

// ---------------------------------------------------------------- the page, on the display thread

static volatile u32 shown_where, shown_how;               // written by `shown`, read by the frame function

extern "C" void eq_shown(unsigned where, unsigned how) OP1F_NAMED("eq_shown");
extern "C" void eq_shown(unsigned where, unsigned how) {
    shown_where = where;
    shown_how = how;
}

static const unsigned BAND[BANDS] = { OP1F_COLOUR(0x7a, 0xa4, 0xcc), OP1F_COLOUR(0xc9, 0xa2, 0x71),   // blue, ochre,
                                      OP1F_COLOUR(0xb9, 0xbc, 0xaf), OP1F_COLOUR(0xff, 0x5b, 0x3b) };  // grey, red
static const unsigned LIGHT_GREY = OP1F_COLOUR(0xcd, 0xd0, 0xc2);
static const unsigned GREY = OP1F_COLOUR(0xa2, 0xa4, 0xa6);
static const unsigned DARK_GREY = OP1F_COLOUR(0x37, 0x3d, 0x42);
enum { FREQ_Y = 40, FREQ_SCALE = 3, UNIT_Y = 72, KIND_Y = 104, GAIN_Y = 132, Q_Y = 160, OFF_Y = 186, SMALL = 2,
       SWITCHED_Y = 210, SWITCHED_SCALE = 1 };
static const int MIDDLES[BANDS] = { 60, 180, 300, 420 };

// 2^(k/24) for k = 0 to 23, in 65536ths.
static const u32 STEP_RATIO[24] = { 65536, 67456, 69433, 71468, 73562, 75717, 77936, 80220, 82570, 84990, 87480, 90043,
                                    92682, 95398, 98193, 101070, 104032, 107080, 110218, 113448, 116772, 120194, 123715, 127341 };

// The frequency of step s in whole Hz: 20 x 2^(s/24), rounded. Octaves by subtraction: no division.
static u32 hz_of(u32 s) {
    u32 octave = 0;
    while (s >= 24u && octave < 10u) { s -= 24u; ++octave; }
    return (((20u * STEP_RATIO[s]) << octave) + 32768u) >> 16;
}

// "101" with unit "hz", or "2.5" with unit "khz" (one decimal, rounded) from 1,000 Hz up.
static const char* hz_text(char* out, u32 hz, const char** unit) {
    u32 at = 0;
    if (hz < 1000u) {
        at = put_digits(out, 0, hz);
        *unit = "hz";
    } else {
        u32 tenths = 0;
        hz += 50u;
        while (hz >= 100u) { hz -= 100u; ++tenths; }
        u32 whole = 0;
        while (tenths >= 10u) { tenths -= 10u; ++whole; }
        at = put_digits(out, 0, whole);
        out[at++] = '.';
        out[at++] = (char)('0' + tenths);
        *unit = "khz";
    }
    out[at] = 0;
    return out;
}

static const char* gain_text(char* out, u32 g) {          // "+3.5db", "0db", "-12db"
    int half = (int)g - GAIN_ZERO;
    u32 at = 0;
    if (half != 0) out[at++] = half > 0 ? '+' : '-';
    u32 a = (u32)(half < 0 ? -half : half);
    at = put_digits(out, at, a >> 1);
    if (a & 1u) { out[at++] = '.'; out[at++] = '5'; }
    at = put_text(out, at, "db");
    out[at] = 0;
    return out;
}

static const char KIND_NAMES[EQ_KINDS][10] = { "off", "hp 6", "hp 12", "hp 24", "hp 36", "lp 6", "lp 12", "lp 24", "lp 36",
                                               "lo shelf", "hi shelf", "bell", "notch", "band" };
static const char BELL_QS[4][6] = { "q 0.5", "q 1", "q 2", "q 4" };
static const char SHELF_QS[4][6] = { "q 0.5", "q 0.7", "q 1", "q 1.4" };
static const char RESONANCES[4][8] = { "flat", "mild", "strong", "extreme" };

static void paint_centred(void* canvas, int middle, int y, const char* text, unsigned colour, int scale) {
    int characters = 0;
    while (text[characters]) ++characters;
    op1f_paint_text(canvas, middle - (((6 * characters - 1) * scale) >> 1), y, text, colour, scale);
}

static void paint(void* canvas, u32 where, u32 how) {
    char text[12];
    for (u32 b = 0; b < (u32)BANDS; ++b) {
        u32 w = where < (u32)PLACES ? keeps.mine[where][b] : FIRST[b];
        u32 off = w_off(w), kind = kind_at(b, w);
        unsigned colour = off ? GREY : BAND[b];
        int value = 0;
        const char* unit = "";
        const char* shown = "-";
        if (op1f_param_heard(&op1f_card_eq, ASK, where, b, &value) == 0)
            shown = hz_text(text, hz_of(held(value, STEP_LEAST[b], STEP_MOST[b])), &unit);
        int m = MIDDLES[b];
        paint_centred(canvas, m, FREQ_Y, shown, colour, FREQ_SCALE);
        paint_centred(canvas, m, UNIT_Y, unit, colour, SMALL);
        paint_centred(canvas, m, KIND_Y, KIND_NAMES[kind], LIGHT_GREY, SMALL);
        u32 has_gain = kind == (u32)EQ_BELL || kind == (u32)EQ_LSHELF || kind == (u32)EQ_HSHELF;
        paint_centred(canvas, m, GAIN_Y, gain_text(text, w_gain(w)), has_gain ? LIGHT_GREY : DARK_GREY, SMALL);
        const char* q = eq_is_cut(kind) ? ((kind - 1u) & 3u ? RESONANCES[w_q(w)] : "n/a")
                      : kind == (u32)EQ_LSHELF || kind == (u32)EQ_HSHELF ? SHELF_QS[w_q(w)] : BELL_QS[w_q(w)];
        paint_centred(canvas, m, Q_Y, q, LIGHT_GREY, SMALL);
        if (off) paint_centred(canvas, m, OFF_Y, "off", GREY, SMALL);
    }
    if (how & (u32)OP1F_SHOWN_OFF) paint_centred(canvas, 240, SWITCHED_Y, "switched off", GREY, SWITCHED_SCALE);
}

static struct { u32 said, lines; } page;

// A line when the page comes onto the screen or goes, or the effect is switched on or off under it: the first 16.
static void say_page(u32 how, u32 where) {
    u32 up = how & (u32)OP1F_SHOWN_UP, off = how & (u32)OP1F_SHOWN_OFF;
    u32 said = up ? (up | off | ((where & 63u) << 4)) : 0u;
    if (said == page.said) return;
    page.said = said;
    if (++page.lines > (u32)SAID_MOST) return;
    if (up) op1f_log(3, LOG_FILE, 3, "eq: its page is on the screen for place %u, switched %s", where, off ? "off" : "on");
    else op1f_log(3, LOG_FILE, 4, "eq: its page is no longer on the screen");
}

static struct { u32 seen, lines, sections, quiet; } cost;

// A line when the most sections of 1024 calls changed, else one in 16 (about every 12 s at two places): 256 at most.
static void say_cost() {
    u32 handed = cost_handed;
    if (handed == cost.seen) return;
    cost.seen = handed;
    u32 sections = cost_highest[2];
    if (sections == cost.sections && ++cost.quiet < 16u) return;
    cost.sections = sections;
    cost.quiet = 0;
    if (++cost.lines > (u32)COST_SAID_MOST) return;
    op1f_log(3, LOG_FILE, 5, "eq: 1024 calls: setting up %u cycles on average, %u most; filtering %u on average, %u most; sections %u on average, %u most",
             cost_average[0], cost_highest[0], cost_average[1], cost_highest[1], cost_average[2], cost_highest[2]);
}

extern "C" void eq_frame(const Op1fFrame* now) OP1F_NAMED("eq_frame");
extern "C" void eq_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    if (!keeps.started) {
        keeps.started = 1;
        for (u32 p = 0; p < (u32)PLACES; ++p)
            for (u32 b = 0; b < (u32)BANDS; ++b) keeps.mine[p][b] = FIRST[b];
        keeps.to_read = (1u << PLACES) - 1u;
    }
    // Read the settings of the places that ride the EQ and were loaded, or have just begun to ride it.
    u32 riding = op1f_riding(&op1f_card_eq, ASK) & ((1u << PLACES) - 1u);
    keeps.to_read |= told | (riding & ~keeps.riding);
    told = 0;
    keeps.riding = riding;
    keeps.to_read &= riding;                             // one that rides later is read then
    for (u32 p = 0; p < (u32)PLACES; ++p)
        if ((keeps.to_read >> p) & 1u)
            if (read_place(p) == 0) keeps.to_read &= ~(1u << p);
    u32 how = shown_how, where = shown_where;
    u32 up = now->page == &op1f_card_eq && (how & (u32)OP1F_SHOWN_UP);
    u32 ready = where < (u32)PLACES && !((keeps.to_read >> where) & 1u);
    take_holds(up && ready ? where : (u32)PLACES, now->ms);
    take_gestures(up && ready ? where : (u32)PLACES);
    for (u32 p = 0; p < (u32)PLACES; ++p)
        if ((keeps.to_write >> p) & 1u)
            if (write_place(p) == 0) keeps.to_write &= ~(1u << p);
    say_page(how, where);
    say_cost();
    if (up && now->canvas != 0) paint(now->canvas, where, how);
}
