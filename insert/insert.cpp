// Made for OS 1.7.3. The pack `insert`, version 6: an insert effect slot on each of the tape tracks 1 to 4.
//
// The owner: in tape mode a short press of the help key opens the page of the selected track's slot, and closes it. Held,
// the help key shows the firmware's overlay as ever. T1 to T4 pick the track as ever. Blue and the second knob: the effect's two values; the third: the amount; red: the effect.
// Shift and a knob's click on the page: that value back to where it starts; shift and red's click: the slot off.
// While any slot is on, the tape screen shows FX and the four tracks' slots beside the selected track's number.
// The slots are kept with the tape. Nothing is done and nothing written while every slot is off.
//
// op1f_insert_block runs on the audio thread once a tape block (insert.s), after the resampler wrote each track's own
// output and the stereo sums, and before the firmware's mixer filters the sums. A track's output is after its level and
// pan and is exactly what the sums hold of it. The firmware adds the four outputs in order, saturating after each, so
// where nothing clips adding (wet - dry) to the sums is exact, and cheap. A block in which any sample of the sums or of
// a wet output is within 6 dB of full scale is made the long way: the saturated sum twice, of the dry outputs and with
// the wet ones in their places, and the sums become the wet one plus whatever they held beside the four tracks (8 tracks
// adds its own). That is exact where the tape clips too, unless something beside the tracks is in a sum that clipped.
// (Not met by the 6 dB rule: tracks that clip part way through the adding and cancel to under half of full scale in
// every one of a block's 128 samples.) The track's own output (dry) is only read.
//
// The valve. Blocks are 581,000 cycles apart; one is late past 590,000 (the slack keeps a clock that is a little off
// from adding up). When they come late by more than 32 blocks in all (46 ms), net of the others, the processor is
// overloaded: the slots glide off and stay off until the owner turns a knob of the page. It gives back what this pack
// costs and no more.
//
// The base address of the outputs depends on a mode word of the firmware: it is asked every block, never kept.

#include "build_r6e_card.h"
#include "fx.h"
#include "fx_lowpass.h"
#include "fx_level.h"

// The effects, in the red knob's order: 0 is off. A tape keeps an effect by its number here: add new ones at the end.
static const Effect EFFECTS[] = {
    { "OFF", 0, 0, 0, 0, 0, 0, 0, 0, -1 },
    { "LOW-PASS", "CUTOFF", "RES", LP_CUT - 1, LP_CUT - 1, LP_RES - 1, 0, lowpass_hz, lowpass_run, -1 },   // starts open: nothing heard until it is turned
    { "LEVEL", "LEVEL", 0, 64, 64, 0, 0, level_percent, level_run, -1 },
    // spike: the unit's own effects, built and run as fx train builds its wagons (Faust, MIT). Blue and ochre: their first two words.
    { "DELAY", "A", "B", 64, 16, 64, 16, 0, 0, 0 },
    { "GRID", "A", "B", 64, 16, 64, 16, 0, 0, 1 },
    { "PUNCH", "A", "B", 64, 12, 64, 30, 0, 0, 2 },
    { "PHONE", "A", "B", 64, 16, 64, 16, 0, 0, 3 },
    { "NITRO", "A", "B", 64, 1, 64, 0, 0, 0, 6 },
    { "CWO", "A", "B", 64, 10, 64, 16, 0, 0, 7 },
    { "TERMINAL", "A", "B", 64, 36, 64, 26, 0, 0, 9 },                                   // starts at 100 %
    { "SPRING", "A", "B", 64, 16, 64, 16, 0, 0, 4 },                                     // only with fx train (its region words)
    { "MOTHER", "A", "B", 64, 16, 64, 16, 0, 0, 5 },                                     // only with fx train (its region words)
    { "FAZER", "A", "B", 64, 16, 64, 16, 0, 0, 10 },                                     // only while the unit shows fazer (unlocked)
};
enum { EFFECT_COUNT = sizeof EFFECTS / sizeof EFFECTS[0] };

static const char LOG_FILE[] = "op1f/insert.cpp";
static const char KEPT[] = "insert_fx";
enum { PERIOD_MS = 10000, TRACKS = 4, FULL = 1024, TRACK_WORDS = 128, AMOUNT_MOST = 64, KEPT_VERSION = 1, KEPT_WORDS = 1 + TRACKS * 4 };
enum { BLOCK_CYCLES = 590000, LATE_MOST = 32 * BLOCK_CYCLES, GAP = 8 * BLOCK_CYCLES, NEAR_CLIP = 1 << 30 };
enum { KEY_HELP = 0, MODE_TAPE = 2, SCREEN_TAPE = 27, TAP_MS = 350, KNOBS = 4, PRESS0 = 61, CLICK0 = 54, RED_DETENTS = 4, SAVE_MS = 400, OPEN_MS = 40, OPEN_MOST_MS = 1000 };

typedef i32* (*TrackOutputFn)(int track);               // the address of a track's output: 64 left words, 64 right words
#define STOCK_TRACK_OUTPUT ((TrackOutputFn)0x8f01e3ecu)
#define SUM_LEFT ((i32*)0x119027a0u)
#define SUM_RIGHT ((i32*)0x119028a0u)
#define SELECTED_TRACK (*(volatile int*)0x11905a08u)    // 0 to 3; 4 to 7 are tracks 5 to 8 of 8 tracks

extern "C" const Op1fCard op1f_card_insert OP1F_NAMED("op1f_card_insert");
extern "C" void op1f_insert_block() OP1F_NAMED("op1f_insert_block");
extern "C" void insert_frame(const Op1fFrame* now) OP1F_NAMED("insert_frame");
extern "C" int insert_input(const Op1fInput* e) OP1F_NAMED("insert_input");
extern "C" void insert_changed(unsigned where, unsigned which, unsigned how) OP1F_NAMED("insert_changed");

// A slot as the owner set it: written by the frame function, read by the audio thread, single words.
struct Want { volatile int type, a, b, amount; };
static Want want[TRACKS];

// ---------------------------------------------------------------- the audio thread

struct Slot { int type; i32 amount; i32 state[2][FX_STATE]; };      // what plays: the effect, its amount (0 to FULL), its memory
static Slot slot[TRACKS];
static i32 room[TRACKS][2][SAMPLES];                    // the wet outputs
static volatile u32 blocks, most, total, timed, exact, trips, worst_gap, clear;
static volatile int tripped;                            // the valve is closed: the audio thread sets it, the frame function clears it
static u32 last_start;
static i32 late;

static inline u32 cycles() {
    u32 r;
    asm volatile("%0 = CYCLES;" : "=d"(r));
    return r;
}

// The amount a block later.
static inline i32 glide(i32 a, i32 target) {
    if (a < target) return a + SAMPLES > target ? target : a + SAMPLES;
    return a - SAMPLES < target ? target : a - SAMPLES;
}

// The wet output by the amount: dry + amount x (wet - dry), the amount moving a step a sample. Answers the OR of the
// magnitudes, to see a wet output near full scale.
static i32 blend(i32* wet, const i32* dry, i32 a, i32 target) {
    i32 all = 0;
    if (a == FULL && target == FULL) {
        for (int i = 0; i < SAMPLES; ++i) all |= wet[i] ^ (wet[i] >> 31);
        return all;
    }
    for (int i = 0; i < SAMPLES; ++i) {
        if (a < target) ++a;
        else if (a > target) --a;
        i32 w = a == FULL ? wet[i] : add_s(dry[i], mult_t(sub_s(wet[i], dry[i]), a << 21));
        wet[i] = w;
        all |= w ^ (w >> 31);
    }
    return all;
}

// The OR of the magnitudes of the sums.
static i32 sums_all() {
    const i32 *l = SUM_LEFT, *r = SUM_RIGHT;
    i32 all = 0;
    for (int i = 0; i < SAMPLES; ++i) all |= (l[i] ^ (l[i] >> 31)) | (r[i] ^ (r[i] >> 31));
    return all;
}

// (wet - dry) of one channel of one track into the sums.
static void add(i32* sum, const i32* dry, const i32* wet) {
    for (int i = 0; i < SAMPLES; ++i) sum[i] = add_s(sum[i], sub_s(wet[i], dry[i]));
}

// The sums made again: the saturated sum of the wet outputs, and what the sums held beside the dry ones.
static void mix(i32* sum, const i32* const* dry, const i32* const* wet) {
    const i32 *d0 = dry[0], *d1 = dry[1], *d2 = dry[2], *d3 = dry[3];
    const i32 *w0 = wet[0], *w1 = wet[1], *w2 = wet[2], *w3 = wet[3];
    for (int i = 0; i < SAMPLES; ++i) {
        i32 d = add_s(add_s(add_s(d0[i], d1[i]), d2[i]), d3[i]);
        i32 w = add_s(add_s(add_s(w0[i], w1[i]), w2[i]), w3[i]);
        sum[i] = add_s(w, sub_s(sum[i], d));
    }
}

static void forget(Slot* s) {
    for (int k = 0; k < FX_STATE; ++k) s->state[0][k] = s->state[1][k] = 0;
}

// The valve: how late the blocks come, net. A wide gap is a stopped tape: answers 1, and the effects forget the sound before.
static int watch(u32 now) {
    u32 gap = now - last_start;
    last_start = now;
    if (gap > (u32)GAP) { late = 0; return 1; }
    if (gap > worst_gap) worst_gap = gap;
    late += (i32)gap - (i32)BLOCK_CYCLES;
    if (late < 0) late = 0;
    if (late > (i32)LATE_MOST && !tripped) { tripped = 1; ++trips; late = 0; }
    return 0;
}

static inline int held_to(int v, int most_) { return v < 0 ? 0 : v > most_ ? most_ : v; }

// ---------------------------------------------------------------- spike: the unit's own effects on a slot
//
// As fx train builds its wagons (Faust's `fx train`, build_r6c_chain.cpp, MIT): the type's constructor into memory of
// our own, its init (vtable + 0xc)(this, 0), and on the audio thread its process (vtable + 8)(this, left, right, words),
// the eight words each a value shifted left by sixteen. Delay and cwo read a pointer table's entry 0 inside process, and
// nitro keeps three static words: around our call they are pointed at a region of our own and put back after, so the
// unit's own instances never see ours. Spring and mother need fx train's code patches: not here.
typedef unsigned char u8;
typedef void (*StockCtorFn)(void* storage);
typedef void (*StockInitFn)(void* self, int index);
typedef void (*StockProcessFn)(void* self, i32* left, i32* right, void* words);
typedef void (*StockArrayCtorFn)(void* storage, int count, int size, void* ctor, void* dtor);
typedef void* (*StockMallocFn)(int heap, u32 bytes);
static const u32 STOCK_CTOR[11] = { 0x8d5061fcu, 0x8d508984u, 0x8d50f8f0u, 0x8d511ac8u, 0x8d517c84u, 0x11a071bau, 0x8d50822cu, 0x8d50256cu, 0, 0, 0x8d510616u };   // fx train's CTOR
static const short STOCK_DEFAULT[11][8] = {
    { 8000, 8000, 8000, 8000, 0, 0, 0, 0 }, { 8000, 8000, 18000, 18000, 8000, 8000, 8000, 8000 }, { 6000, 15000, 20000, 28000, 8000, 8000, 8000, 8000 },
    { 8000, 8000, 8000, 16000, 8000, 8000, 8000, 8000 }, { 8000, 15000, 2000, 20000, 8000, 8000, 8000, 8000 }, { 17000, 0, 17000, 17000, 0, 0, 0, 0 },
    { 500, 0, 10500, 16000, 0, 0, 0, 0 }, { 5000, 8192, 16384, 32767, 0, 0, 0, 0 }, { 16384, 16384, 16384, 11253, 0, 0, 0, 0 },
    { 18203, 13235, 8091, 32767, 0, 0, 0, 0 }, { 7802, 20560, 9322, 21695, 0, 0, 0, 0 } };
enum { STOCK_TERMINAL = 9, STOCK_SPRING = 4, STOCK_MOTHER = 5, STOCK_FAZER = 10, STOCK_OBJ_WORDS = 128, STOCK_REGION = 512 * 1024,
       KIND_NONE = 0, KIND_DELAY = 1, KIND_CWO = 2, KIND_NITRO = 3, KIND_SPRING = 4, KIND_MOTHER = 5, SPRING_BYTES = 58272 };
// Spring and mother compute their state's address from an immediate in their process (spring 0x84ab3fb0 + 58,272 x
// index, mother 0x8402960c + 0x42318 x index), so an instance cannot be handed another region through its object.
// fx train replaces the three loads with stubs that read its words op1f_spring_base / op1f_mother_base, and points
// them at a wagon's region around its call (Faust's fx train, build_h_regions.s, MIT). Insert asks for the two words
// weakly and does the same around its own call; without fx train they are 0 and spring and mother are not built.
extern "C" volatile u32 __attribute__((weak)) op1f_spring_base asm("op1f_spring_base");
extern "C" volatile u32 __attribute__((weak)) op1f_mother_base asm("op1f_mother_base");
typedef void (*StockRegionCtorFn)(void* region);
#define MOTHER_REGION_CTOR ((StockRegionCtorFn)0x8d507338u)   // a mother region as the boot makes stock's (fx train's)
#define FAZER_SHOWN (*(volatile u8*)0x8401f0f4u)               // not 0 while the unit shows fazer (unlocked; fx train reads it)

// Spike only, until fx train exports the two words: find them through fx train's own patch. At 0x8d517dfe its
// absolute call (0xde00, target high, target low) goes to its stub op1f_spring_base_p4 (P4.H = hi; P4.L = lo;
// P4 = [P4]; RTS), and two stubs on (+0x1c) is op1f_mother_base_p4 in the same shape (the mother's site is L1 code,
// not readable as data). Any word that does not match: nothing found, spring and mother stay off. Read only.
static volatile u32* spring_word;
static volatile u32* mother_word;
static volatile u32* stub_word(u32 stub) {
    const volatile unsigned short* h = (const volatile unsigned short*)stub;
    if (h[0] != 0xe14cu || h[2] != 0xe10cu || h[4] != 0x9164u || h[5] != 0x0010u) return 0;
    return (volatile u32*)(((u32)h[1] << 16) | h[3]);
}
static void find_region_words() {
    if (&op1f_spring_base && &op1f_mother_base) { spring_word = &op1f_spring_base; mother_word = &op1f_mother_base; return; }
    const volatile unsigned short* site = (const volatile unsigned short*)0x8d517dfeu;
    if (site[0] != 0xde00u) return;
    u32 stub = ((u32)site[1] << 16) | site[2];
    if (stub < 0x85000000u || stub >= 0x86000000u) return;         // in the packs' pool
    volatile u32* s = stub_word(stub);
    volatile u32* m = stub_word(stub + 0x1cu);
    if (!s || !m) return;
    spring_word = s;
    mother_word = m;
}
#define STOCK_DELAY_TABLE ((volatile u32*)0x84ad0700u)
#define STOCK_CWO_TABLE ((volatile u32*)0x84ad06f8u)
#define STOCK_NITRO_STATIC ((volatile u32*)0x080266e8u)
#define STOCK_MALLOC ((StockMallocFn)0x8fcc5a68u)
#define METER_TABLE ((volatile u32*)0x119047d4u)            // 16 entries of 8 bytes: the levels effects keep for their pages
enum { METER_WORDS = 32 };

struct Stock {
    void* volatile obj;                                 // the audio thread reads it once a block; 0 while none is built
    volatile int kind;                                  // written before obj
    int type;                                           // the type built, -1 none, -2 waiting a frame for the audio thread to leave the old one
    u32 which;
    u32 buf[2][STOCK_OBJ_WORDS];
    u8* region;
    u32 nitro[3];
    u32 words[8];                                       // the eight words its process reads (the audio thread writes 0 and 1)
    u32 meter[METER_WORDS];                             // its own copy of the effects' meter table, swapped in around its process
};
static Stock stock[TRACKS];
static volatile u32 stock_calls, stock_builds;
static int stock_regions;

static void stock_construct(void* storage, int type) {
    if (type == STOCK_TERMINAL) {                       // the factory's own sequence (fx train's construct)
        u8* b = (u8*)storage;
        *(u32*)b = 0x840ae684u;
        StockArrayCtorFn arr = (StockArrayCtorFn)0x8fcc76bcu;
        arr(b + 0x0c, 4, 8, (void*)0x8f011052u, 0);
        arr(b + 0x2c, 4, 8, (void*)0x8f011052u, 0);
        arr(b + 0x4c, 2, 8, (void*)0x8f011052u, 0);
        arr(b + 0x64, 2, 16, (void*)0x8f011038u, 0);
        arr(b + 0x84, 2, 16, (void*)0x8f011038u, 0);
        return;
    }
    ((StockCtorFn)STOCK_CTOR[type])(storage);
}

// The display thread: the instance a track's slot wants. Another type is built at the frame after the old one was
// unpublished (a frame is 17 ms, a block 1.45 ms), into the other buffer.
static void stock_frame() {
    if (!stock_regions) {
        stock_regions = -1;
        u8* pool = (u8*)STOCK_MALLOC(0, (u32)STOCK_REGION * TRACKS + 32);
        if (pool) {
            u32 base = ((u32)pool + 31u) & ~31u;
            for (int t = 0; t < TRACKS; ++t) stock[t].region = (u8*)(base + (u32)STOCK_REGION * t);
            stock_regions = 1;
        }
        op1f_log(3, LOG_FILE, 20, "insert stock: regions %s at %p; fx train's region words %p %p, fazer shown %d", stock_regions > 0 ? "made" : "REFUSED", pool, &op1f_spring_base, &op1f_mother_base, (int)FAZER_SHOWN);
        for (int t = 0; t < TRACKS; ++t) stock[t].type = -1;
        find_region_words();
        op1f_log(3, LOG_FILE, 22, "insert stock: spring's region word %p, mother's %p (%s)", spring_word, mother_word, &op1f_spring_base ? "fx train's names" : "found through fx train's patch");
    }
    for (int t = 0; t < TRACKS; ++t) {
        Stock* k = &stock[t];
        int ty = want[t].type;
        int wanted = ty > 0 && ty < (int)EFFECT_COUNT ? EFFECTS[ty].stock : -1;
        if (wanted == 9 || (wanted >= 0 && STOCK_CTOR[wanted])) {} else wanted = -1;
        if (wanted == STOCK_SPRING && !spring_word) wanted = -1;            // no fx train: no region word to point
        if (wanted == STOCK_MOTHER && !mother_word) wanted = -1;
        if (wanted == STOCK_FAZER && !FAZER_SHOWN) wanted = -1;
        if (k->type == wanted) continue;
        if (k->obj) { k->obj = 0; k->type = -2; continue; }
        if (wanted < 0) { k->type = -1; continue; }
        int kind = wanted == 0 ? KIND_DELAY : wanted == 7 ? KIND_CWO : wanted == 6 ? KIND_NITRO : wanted == STOCK_SPRING ? KIND_SPRING : wanted == STOCK_MOTHER ? KIND_MOTHER : KIND_NONE;
        if (kind != KIND_NONE && stock_regions <= 0) { k->type = -1; continue; }
        if (kind == KIND_DELAY || kind == KIND_CWO) { u32* r = (u32*)k->region; for (u32 i = 0; i < 262144u / 4; ++i) r[i] = 0; }
        if (kind == KIND_SPRING) { u32* r = (u32*)k->region; for (u32 i = 0; i < (u32)SPRING_BYTES / 4; ++i) r[i] = 0; }
        if (kind == KIND_MOTHER) MOTHER_REGION_CTOR(k->region);
        k->nitro[0] = k->nitro[1] = k->nitro[2] = 0;
        u32 which = k->which ^ 1u;
        u32* b = k->buf[which];
        for (int i = 0; i < STOCK_OBJ_WORDS; ++i) b[i] = 0;
        stock_construct(b, wanted);
        ((StockInitFn)(*(u32**)b)[3])(b, 0);
        for (int i = 0; i < 8; ++i) k->words[i] = (u32)(unsigned short)STOCK_DEFAULT[wanted][i] << 16;
        for (int i = 0; i < METER_WORDS; ++i) k->meter[i] = 0;
        k->which = which;
        k->type = wanted;
        k->kind = kind;
        asm volatile("" ::: "memory");
        k->obj = b;
        ++stock_builds;
        op1f_log(3, LOG_FILE, 21, "insert stock: track %d built type %d (kind %d) at %p, vtable %08x", t + 1, wanted, kind, b, *(u32*)b);
    }
}

// The audio thread: the instance's process on the two buffers, its fixed state pointed at its region for the call.
static void stock_run(int t, int type, i32* left, i32* right, int a, int b) {
    Stock* k = &stock[t];
    void* obj = k->obj;
    if (!obj || k->type != type) return;                // not built yet: the buffers stay dry
    StockProcessFn process = (StockProcessFn)(*(u32**)obj)[2];
    u32 theirs[METER_WORDS];                            // the sound's meters out, the track's in, and back after
    for (int i = 0; i < METER_WORDS; ++i) { theirs[i] = METER_TABLE[i]; METER_TABLE[i] = k->meter[i]; }
    switch (k->kind) {
    case KIND_DELAY: { u32 saved = STOCK_DELAY_TABLE[0]; STOCK_DELAY_TABLE[0] = (u32)k->region; process(obj, left, right, k->words); STOCK_DELAY_TABLE[0] = saved; break; }
    case KIND_CWO: { u32 saved = STOCK_CWO_TABLE[0]; STOCK_CWO_TABLE[0] = (u32)k->region; process(obj, left, right, k->words); STOCK_CWO_TABLE[0] = saved; break; }
    case KIND_NITRO: {
        u32 saved[3];
        for (int i = 0; i < 3; ++i) { saved[i] = STOCK_NITRO_STATIC[i]; STOCK_NITRO_STATIC[i] = k->nitro[i]; }
        process(obj, left, right, k->words);
        for (int i = 0; i < 3; ++i) { k->nitro[i] = STOCK_NITRO_STATIC[i]; STOCK_NITRO_STATIC[i] = saved[i]; }
        break;
    }
    case KIND_SPRING: { u32 saved = *spring_word; *spring_word = (u32)k->region; process(obj, left, right, k->words); *spring_word = saved; break; }
    case KIND_MOTHER: { u32 saved = *mother_word; *mother_word = (u32)k->region; process(obj, left, right, k->words); *mother_word = saved; break; }
    default: process(obj, left, right, k->words); break;
    }
    for (int i = 0; i < METER_WORDS; ++i) { k->meter[i] = METER_TABLE[i]; METER_TABLE[i] = theirs[i]; }
    ++stock_calls;
}

// ---------------------------------------------------------------- spike: the stock effect's page in tape mode
//
// The tape's controller answers the screen the firmware shows through the word +0x24 of its table (0x8401023c:
// 0x8c0c1ac8, screen 27). While a track's stock page is wanted, our function in that word answers the effect's screen
// (screen_of 0x8fc273f0) instead, and the firmware's request (0x8c0b2554, with interrupts masked) shows it.
typedef u32 (*ScreenGetFn)(void* self);
typedef u32 (*ScreenOfFn)(u32 type);
typedef void (*RequestFn)();
#define TAPE_VTABLE_SCREEN ((volatile u32*)(0x8401023cu + 0x24u))
static volatile u32 tape_screen_orig;                   // what stood in the word before ours
static volatile int fxpage_screen;                      // the screen to answer, 0: the tape's own
static volatile int fxpage_track = -1;
extern "C" volatile u32 op1f_insert_fxread_synth OP1F_NAMED("op1f_insert_fxread_synth");
extern "C" volatile u32 op1f_insert_fxread_drum OP1F_NAMED("op1f_insert_fxread_drum");
extern "C" volatile u32 op1f_insert_fxtype_synth OP1F_NAMED("op1f_insert_fxtype_synth");
extern "C" volatile u32 op1f_insert_fxtype_drum OP1F_NAMED("op1f_insert_fxtype_drum");
extern "C" volatile u32 op1f_insert_fxmeter OP1F_NAMED("op1f_insert_fxmeter");
static volatile u32 fxpage_type;                        // the track's type, for the page's read of a slot's type
static volatile int fx_turn[2][4];                      // turns taken over the stock page: [0] plain, [1] with shift; 1024 a step
typedef u32 (*KnobMoveFn)(u32 delta, u32 row, u32* word);   // 0x8d511d24: moves a word by the knob row of its effect
#define STOCK_KNOB_MOVE ((KnobMoveFn)0x8d511d24u)
#define STOCK_KNOB_ROWS 0x840afe60u                      // 48 bytes a type, 6 a knob

extern "C" u32 insert_tape_screen(void* self) OP1F_NAMED("insert_tape_screen");
extern "C" u32 insert_tape_screen(void* self) {
    int s = fxpage_screen;
    if (s) return (u32)s;
    return ((ScreenGetFn)tape_screen_orig)(self);
}

static void fxpage_request() {
    u32 mask;
    asm volatile("cli %0;" : "=d"(mask) : : "memory");
    ((RequestFn)0x8c0b2554u)();
    asm volatile("sti %0;" : : "d"(mask) : "memory");
}

static void fxpage_hook() {
    if (tape_screen_orig) return;
    u32 now = *TAPE_VTABLE_SCREEN;
    tape_screen_orig = now;
    *TAPE_VTABLE_SCREEN = (u32)&insert_tape_screen;
    op1f_log(3, LOG_FILE, 30, "insert fxpage: the tape's screen word held %08x, ours now", now);
}

extern "C" void op1f_insert_block() {
    ++blocks;
    u32 start = cycles();
    int fresh = watch(start);
    int target[TRACKS], work = 0;
    for (int t = 0; t < TRACKS; ++t) {
        Slot* s = &slot[t];
        int type = want[t].type;
        if (type < 0 || type >= (int)EFFECT_COUNT) type = 0;
        if (s->amount == 0 && s->type != type) { s->type = type; forget(s); }     // swapped only while nothing is heard of it
        target[t] = s->type == type && type != 0 && !tripped ? held_to(want[t].amount, AMOUNT_MOST) << 4 : 0;
        if (s->type != 0 && (s->amount || target[t])) work = 1;
        if (fresh) forget(s);
    }
    if (!work) return;                                  // all off: nothing is written
    const i32* out = STOCK_TRACK_OUTPUT(0);
    const i32 *dry[2][TRACKS], *wet[2][TRACKS];
    i32 loud = 0;
    for (int t = 0; t < TRACKS; ++t) {
        Slot* s = &slot[t];
        const Effect* fx = &EFFECTS[s->type];
        int on = (fx->run != 0 || fx->stock >= 0) && (s->amount || target[t]);
        if (!on && s->type != 0) forget(s);                          // not run: it starts from silence when it is heard again
        int a = on ? held_to(want[t].a, fx->most_a) : 0, b = on ? held_to(want[t].b, fx->most_b) : 0;
        if (on && fx->stock >= 0) {                         // spike: the unit's own effect works on both sides at once
            const i32* d = out + t * TRACK_WORDS;
            for (int i = 0; i < SAMPLES; ++i) { room[t][0][i] = d[i]; room[t][1][i] = d[SAMPLES + i]; }
            stock_run(t, fx->stock, room[t][0], room[t][1], a, b);
        }
        for (int side = 0; side < 2; ++side) {
            const i32* d = out + t * TRACK_WORDS + side * SAMPLES;
            dry[side][t] = wet[side][t] = d;
            if (!on) continue;
            i32* w = room[t][side];
            if (fx->run) fx->run(s->state[side], d, w, a, b);
            loud |= blend(w, d, s->amount, target[t]);
            wet[side][t] = w;
        }
        if (on) s->amount = glide(s->amount, target[t]);
    }
    if ((loud | sums_all()) >= (i32)NEAR_CLIP) {
        ++exact;
        mix(SUM_LEFT, dry[0], wet[0]);
        mix(SUM_RIGHT, dry[1], wet[1]);
    } else {
        for (int t = 0; t < TRACKS; ++t) {
            if (wet[0][t] == dry[0][t]) continue;
            add(SUM_LEFT, dry[0][t], wet[0][t]);
            add(SUM_RIGHT, dry[1][t], wet[1][t]);
        }
    }
    asm volatile("CSYNC;");                             // open-field's emulator/docs/FREEZE-ADVISORY.md: free, and may help
    u32 spent = cycles() - start;
    if (clear) { clear = 0; most = 0; }
    if (spent > most) most = spent;
    total += spent;
    ++timed;
}

// ---------------------------------------------------------------- keys and knobs, on the key thread

static volatile int turned[KNOBS];                      // steps since the start, totals only this function writes
static volatile int taps;                               // short presses of the help key
static volatile int resets[KNOBS];                      // shift and a knob's click, totals only this function writes
static volatile int fxpage_asks, fxpage_ends;           // spike: red's click on the page, help's tap over the stock page
static u32 tap_ms;
static int tap;                                         // the help key is down and may be a short press

// Probe (spike): every knob event on insert's page, as the base hands it, for the 24 gestures. The key thread writes an
// entry and then the count; the frame function logs what is new. Only looks: the page does what it did.
struct ProbeEvent { u32 what, key, shift, ms; int turn; };
enum { PROBE_EVENTS = 64 };
static ProbeEvent probe_ring[PROBE_EVENTS];
static volatile u32 probe_written;

extern "C" int insert_input(const Op1fInput* e) {
    if (e->bytes < 36u) return 0;
    if (e->mine && (e->key < (u32)KNOBS || (e->key >= (u32)CLICK0 && e->key < (u32)(CLICK0 + KNOBS)) || (e->key >= (u32)PRESS0 && e->key < (u32)(PRESS0 + KNOBS)))) {
        u32 n = probe_written;
        ProbeEvent* p = &probe_ring[n % PROBE_EVENTS];
        p->what = e->what; p->key = e->key; p->shift = e->shift; p->turn = e->turn; p->ms = op1f_ms();
        asm volatile("" ::: "memory");
        probe_written = n + 1;
    }
    if (e->what == (u32)OP1F_DOWN && e->key == (u32)KEY_HELP) {
        if (e->mine) { tap = 0; op1f_page_close(&op1f_card_insert); return 1; }
        tap = e->mode == (u32)MODE_TAPE;
        tap_ms = op1f_ms();
        return tap ? OP1F_SEEN : 0;                     // the firmware gets it too: its overlay while the key is held
    }
    if (e->what == (u32)OP1F_UP) {
        if (e->key != (u32)KEY_HELP) return 0;
        if (tap && op1f_ms() - tap_ms < (u32)TAP_MS) {
            if (fxpage_screen) { ++fxpage_ends; tap = 0; return 0; }
            ++taps;                                     // the frame function opens the page: the mode is the overlay's still
        }
        tap = 0;
        return 0;
    }
    tap = 0;                                            // another key or knob while it is held: not a short press
    if (fxpage_screen && e->what == (u32)OP1F_TURN && e->key < (u32)KNOBS) {
        int f = e->shift ? 1 : 0;
        fx_turn[f][e->key] = fx_turn[f][e->key] + e->turn;
        return 1;
    }
    if (!e->mine) return 0;
    if (e->what == (u32)OP1F_DOWN && !e->shift && e->key == (u32)(CLICK0 + 3)) { fxpage_asks = fxpage_asks + 1; return 1; }
    if ((e->what == (u32)OP1F_DOWN_SHIFT || (e->what == (u32)OP1F_DOWN && e->shift)) && e->key >= (u32)CLICK0 && e->key < (u32)(CLICK0 + KNOBS)) {
        resets[e->key - CLICK0] = resets[e->key - CLICK0] + 1;
        return 1;
    }
    if (e->what == (u32)OP1F_TURN) {
        if (e->key < (u32)KNOBS) turned[e->key] = turned[e->key] + (e->turn >> 10);
        return e->key < (u32)KNOBS;
    }
    return (e->key >= (u32)PRESS0 && e->key < (u32)(PRESS0 + KNOBS)) || (e->key >= (u32)CLICK0 && e->key < (u32)(CLICK0 + KNOBS));
}

// ---------------------------------------------------------------- kept with the tape

static volatile u32 load_told;                          // 1 a tape to read, 2 a new one

extern "C" void insert_changed(unsigned where, unsigned which, unsigned how) {
    if (where != (unsigned)OP1F_KEEP_TAPE) return;
    if (how == (unsigned)OP1F_KEPT_LOADED || how == (unsigned)OP1F_KEPT_START) load_told = 1;
    if (how == (unsigned)OP1F_KEPT_MADE) load_told = 2;
}

static char text[160];
static int have_tape, dirty;
static u32 dirty_ms;

// The whole numbers of "[1,2,...]": answers how many, or -1 for anything else.
static int read_numbers(const char* p, int* out, int room_) {
    int n = 0;
    if (*p++ != '[') return -1;
    for (;;) {
        while (*p == ' ') ++p;
        int v = 0, digits = 0;
        while (*p >= '0' && *p <= '9') { if (v > 9999) return -1; v = v * 10 + (*p++ - '0'); ++digits; }
        if (!digits || n >= room_) return -1;
        out[n++] = v;
        while (*p == ' ') ++p;
        if (*p == ']') return n;
        if (*p++ != ',') return -1;
    }
}

static char* put_number(char* p, u32 v) {
    static const u32 TENS[5] = { 10000, 1000, 100, 10, 1 };
    int begun = 0;
    for (int k = 0; k < 5; ++k) {
        u32 d = 0;
        while (v >= TENS[k] && d < 9) { v -= TENS[k]; ++d; }
        if (d || begun || k == 4) { *p++ = (char)('0' + d); begun = 1; }
    }
    *p = 0;
    return p;
}

static void all_off() {
    for (int t = 0; t < TRACKS; ++t) { want[t].type = 0; want[t].a = 0; want[t].b = 0; want[t].amount = AMOUNT_MOST; }
}

static void tape_load() {
    u32 told = load_told;
    if (!told) return;
    int got = op1f_value_get(&op1f_card_insert, OP1F_KEEP_TAPE, 0, KEPT, text, sizeof text);
    if (got == OP1F_NOT_NOW) return;                    // asked again at the next frame
    if (load_told == told) load_told = 0;
    int v[KEPT_WORDS];
    int n = got >= 0 ? read_numbers(text, v, KEPT_WORDS) : -1;
    all_off();
    have_tape = got >= 0 || got == OP1F_NO_FILE;
    dirty = 0;
    if (n == KEPT_WORDS && v[0] == KEPT_VERSION)
        for (int t = 0; t < TRACKS; ++t) {
            const int* w = v + 1 + 4 * t;
            int type = w[0] < (int)EFFECT_COUNT ? w[0] : 0;             // an effect of a later version: off
            want[t].a = held_to(w[1], EFFECTS[type].most_a);
            want[t].b = held_to(w[2], EFFECTS[type].most_b);
            want[t].amount = held_to(w[3], AMOUNT_MOST);
            want[t].type = type;
        }
    op1f_log(3, LOG_FILE, 2, "insert: a tape's slots (answer %d, %d numbers): effects %d %d %d %d", got, n, want[0].type, want[1].type, want[2].type, want[3].type);
}

static void tape_keep(u32 ms) {
    if (!dirty || !have_tape || load_told || ms - dirty_ms < (u32)SAVE_MS) return;
    char* p = text;
    *p++ = '[';
    p = put_number(p, KEPT_VERSION);
    for (int t = 0; t < TRACKS; ++t) {
        *p++ = ','; p = put_number(p, want[t].type);
        *p++ = ','; p = put_number(p, want[t].a);
        *p++ = ','; p = put_number(p, want[t].b);
        *p++ = ','; p = put_number(p, want[t].amount);
    }
    *p++ = ']';
    *p = 0;
    int answer = op1f_value_set(&op1f_card_insert, OP1F_KEEP_TAPE, 0, KEPT, text);
    if (answer == OP1F_NOT_NOW) return;
    dirty = 0;
    if (answer != 0) op1f_log(2, LOG_FILE, 3, "insert: the slots could not be kept with the tape (answer %d)", answer);
}

// ---------------------------------------------------------------- the page

static const unsigned BLUE = OP1F_COLOUR(0x3c, 0x60, 0x87), OCHRE = OP1F_COLOUR(0x8a, 0x65, 0x3c), GREY = OP1F_COLOUR(0xa2, 0xa4, 0xa6);
static const unsigned RED = OP1F_COLOUR(0xe5, 0x28, 0x17), LIGHT = OP1F_COLOUR(0xcd, 0xd0, 0xc2), DARK = OP1F_COLOUR(0x37, 0x3d, 0x42);
static const int COLUMN[KNOBS] = { 60, 180, 300, 420 };
enum { MARK_X = 44, MARK_Y = 8, BAR_TOP = 150, BAR_WIDE = 96, BAR_TALL = 10 };

static void words(void* canvas, int middle, int y, const char* s, unsigned colour, int scale) {
    int n = 0;
    while (s[n]) ++n;
    op1f_paint_text(canvas, middle - (((6 * n - 1) * scale) >> 1), y, s, colour, scale);
}

static void bar(void* canvas, int column, int value, int most_, unsigned colour) {
    int x = COLUMN[column] - (BAR_WIDE >> 1), wide = 0;
    op1f_paint_box(canvas, x, BAR_TOP, BAR_WIDE, BAR_TALL, DARK);
    for (int acc = value * BAR_WIDE; most_ > 0 && acc >= most_; acc -= most_) ++wide;     // value x wide / most, with no division
    if (wide > 0) op1f_paint_box(canvas, x, BAR_TOP, wide, BAR_TALL, colour);
}

static void paint(void* canvas, int track) {
    char n[8];
    for (int t = 0; t < TRACKS; ++t) {                  // the four tracks: the selected one large, a dot where a slot is on
        int x = 24 + t * 44;
        n[0] = (char)('1' + t); n[1] = 0;
        words(canvas, x, 12, n, t == track ? LIGHT : DARK, 4);
        if (want[t].type) op1f_paint_box(canvas, x - 4, 48, 8, 4, tripped ? DARK : t == track ? RED : OCHRE);
    }
    if (track < 0 || track >= TRACKS) { words(canvas, 240, 100, "TRACKS 1 TO 4 ONLY", GREY, 2); return; }
    const Want* w = &want[track];
    const Effect* fx = &EFFECTS[held_to(w->type, EFFECT_COUNT - 1)];
    words(canvas, 350, 12, fx->name, w->type ? LIGHT : GREY, 4);
    if (tripped) words(canvas, 350, 50, "OVERLOAD: TURN A KNOB", RED, 1);
    if (fx->label_a) {
        put_number(n, (u32)(fx->show_a ? fx->show_a(w->a) : w->a));
        words(canvas, COLUMN[0], 112, n, BLUE, 3);
        words(canvas, COLUMN[0], 170, fx->label_a, BLUE, 2);
        bar(canvas, 0, w->a, fx->most_a, BLUE);
    }
    if (fx->label_b) {
        put_number(n, (u32)w->b);
        words(canvas, COLUMN[1], 112, n, OCHRE, 3);
        words(canvas, COLUMN[1], 170, fx->label_b, OCHRE, 2);
        bar(canvas, 1, w->b, fx->most_b, OCHRE);
    }
    if (w->type) {
        put_number(n, (u32)((w->amount * 100) >> 6));
        words(canvas, COLUMN[2], 112, n, GREY, 3);
        words(canvas, COLUMN[2], 170, "AMOUNT", GREY, 2);
        bar(canvas, 2, w->amount, AMOUNT_MOST, GREY);
    }
    words(canvas, COLUMN[3], 170, "EFFECT", RED, 2);
    bar(canvas, 3, w->type, EFFECT_COUNT - 1, RED);
}

// The mark on the tape screen (27 in every tape style), right of the selected track's number, where nothing is drawn: the
// lanes scroll under the reels and 8 tracks' lanes fill the bottom. FX and a box a track, lit where its slot is on, red for
// the selected track. Only while a slot is on, so a tape screen as the firmware draws it means insert does nothing.
static void mark(void* canvas, int track) {
    int on = 0;
    for (int t = 0; t < TRACKS; ++t) on |= want[t].type;
    if (!on) return;
    op1f_paint_text(canvas, MARK_X, MARK_Y, "FX", tripped ? RED : GREY, 1);
    for (int t = 0; t < TRACKS; ++t) {
        unsigned c = !want[t].type ? DARK : tripped ? DARK : t == track ? RED : OCHRE;
        op1f_paint_box(canvas, MARK_X + 16 + t * 10, MARK_Y, 7, 7, c);
    }
}

// ---------------------------------------------------------------- the frame function, on the display thread

static int seen[KNOBS], seen_resets[KNOBS], red_rest, started, said_taps;
static u32 said, said_ms, said_total, said_timed, said_exact, said_trips;

// Shift and a click: blue, the second and the third back to where they start; red, the slot off.
static void reset(int track, u32 ms) {
    int r[KNOBS], any = 0;
    for (int k = 0; k < KNOBS; ++k) { int v = resets[k]; r[k] = v != seen_resets[k]; seen_resets[k] = v; any |= r[k]; }
    if (!any || track < 0 || track >= TRACKS) return;
    Want* w = &want[track];
    const Effect* fx = &EFFECTS[held_to(w->type, EFFECT_COUNT - 1)];
    if (r[3]) { w->type = 0; w->a = 0; w->b = 0; w->amount = AMOUNT_MOST; red_rest = 0; }
    else {
        if (r[0]) w->a = fx->first_a;
        if (r[1]) w->b = fx->first_b;
        if (r[2]) w->amount = AMOUNT_MOST;
    }
    tripped = 0;
    dirty = 1;
    dirty_ms = ms;
}

static void knobs(int track, u32 ms) {
    int d[KNOBS], any = 0;
    for (int k = 0; k < KNOBS; ++k) { int v = turned[k]; d[k] = v - seen[k]; seen[k] = v; any |= d[k]; }
    if (!any) return;
    tripped = 0;                                        // a knob opens the valve again
    if (track < 0 || track >= TRACKS) return;
    Want* w = &want[track];
    red_rest += d[3];
    int type = w->type;
    while (red_rest >= RED_DETENTS) { red_rest -= RED_DETENTS; if (type < (int)EFFECT_COUNT - 1) ++type; }
    while (red_rest <= -RED_DETENTS) { red_rest += RED_DETENTS; if (type > 0) --type; }
    if (type != w->type) {                              // another effect starts at its first values
        w->a = EFFECTS[type].first_a;
        w->b = EFFECTS[type].first_b;
        w->type = type;
    } else if (type) {
        w->a = held_to(w->a + d[0], EFFECTS[type].most_a);
        w->b = held_to(w->b + d[1], EFFECTS[type].most_b);
        w->amount = held_to(w->amount + d[2], AMOUNT_MOST);
    }
    dirty = 1;
    dirty_ms = ms;
}

static void say(u32 ms) {
    u32 count = blocks, shut = trips;
    if (shut == said_trips && taps == said_taps && (ms - said_ms < (u32)PERIOD_MS || count == said)) return;   // the values: as they stand at a line
    said_ms = ms;
    said_trips = shut;
    said_taps = taps;
    u32 m = most, all = total, n = timed, e = exact;    // only the audio thread writes these: the line says what was added
    clear = 1;
    op1f_log(3, LOG_FILE, 1, "insert: effects %d %d %d %d (effect/a/b/amount %d/%d/%d/%d %d/%d/%d/%d %d/%d/%d/%d %d/%d/%d/%d), valve %s, closed %u times; %d taps; hook %u, %u since; %u blocks worked, %u the long way, %u cycles at most, %u in all; widest gap %u",
             want[0].type, want[1].type, want[2].type, want[3].type,
             want[0].type, want[0].a, want[0].b, want[0].amount, want[1].type, want[1].a, want[1].b, want[1].amount,
             want[2].type, want[2].a, want[2].b, want[2].amount, want[3].type, want[3].a, want[3].b, want[3].amount, tripped ? "closed" : "open", shut, said_taps, count, count - said, n - said_timed, e - said_exact, m, all - said_total, worst_gap);
    said_total = all;
    said_timed = n;
    said_exact = e;
    said = count;
    worst_gap = 0;
}

// The stock page of track t, if its slot holds a stock effect whose instance is built: the reads pointed at its words
// and type, and its screen asked. Also from one track's page to another's (a new type is a new screen).
static int fxpage_open(int t) {
    int ty = t >= 0 && t < TRACKS ? want[t].type : 0;
    int st = ty > 0 && ty < (int)EFFECT_COUNT ? EFFECTS[ty].stock : -1;
    if (st < 0 || stock[t].type != st) return 0;
    fxpage_hook();
    op1f_insert_fxread_synth = (u32)stock[t].words - 0x119036e0u;
    op1f_insert_fxread_drum = (u32)stock[t].words - 0x119039e0u;
    fxpage_type = (u32)st;
    op1f_insert_fxtype_synth = ((u32)&fxpage_type - 0x11904794u) >> 2;
    op1f_insert_fxtype_drum = ((u32)&fxpage_type - 0x119047b4u) >> 2;
    op1f_insert_fxmeter = (u32)stock[t].meter - 0x119047d4u;
    u32 scr = ((ScreenOfFn)0x8fc273f0u)((u32)st);
    fxpage_track = t;
    fxpage_screen = (int)scr;
    fxpage_request();
    op1f_log(3, LOG_FILE, 31, "insert fxpage: track %d type %d: screen %u asked", t + 1, st, scr);
    return 1;
}

static void fxpage_end() {
    op1f_insert_fxread_synth = 0;
    op1f_insert_fxread_drum = 0;
    op1f_insert_fxtype_synth = 0;
    op1f_insert_fxtype_drum = 0;
    op1f_insert_fxmeter = 0;
    fxpage_screen = 0;
    fxpage_track = -1;
    fxpage_request();
    op1f_log(3, LOG_FILE, 32, "insert fxpage: back to the tape's screen");
}

static int reopen;                                      // insert's page asked again by the frame function (a track without a stock page)

extern "C" void insert_frame(const Op1fFrame* now) {
    if (now->bytes < 40u) return;
    if (!started) { started = 1; all_off(); }
    // A short press opens the page. While the help key's overlay goes, the mode is the overlay's, and the base drops an
    // open whose mode changes before its next frame: so it is asked again every OPEN_MS until the page is up.
    static int opened, wish;
    static u32 wish_ms, asked_ms;
    if (taps + reopen != opened) { opened = taps + reopen; wish = 1; wish_ms = now->ms; asked_ms = now->ms; }
    if (wish && (now->page == &op1f_card_insert || now->ms - wish_ms > (u32)OPEN_MOST_MS)) wish = 0;
    if (wish && now->mode == (u32)MODE_TAPE && now->ms - asked_ms >= (u32)OPEN_MS) {
        asked_ms = now->ms;
        op1f_page_show(&op1f_card_insert, 0, 0);        // the base's blank page, painted each frame
    }
    tape_load();
    stock_frame();
    {   // spike: the stock page
        static int seen_asks, seen_ends;
        int asks = fxpage_asks, ends = fxpage_ends;
        if (asks != seen_asks) {
            seen_asks = asks;
            int t = SELECTED_TRACK;
            if (fxpage_open(t)) op1f_page_close(&op1f_card_insert);
        }
        if (ends != seen_ends) { seen_ends = ends; if (fxpage_screen) fxpage_end(); }
        if (fxpage_screen && now->mode != (u32)MODE_TAPE) fxpage_end();   // another mode: the page ends there
        static int seen_turn[2][4];
        int t = fxpage_track;
        for (int f = 0; f < 2; ++f)
            for (int k = 0; k < 4; ++k) {
                int v = fx_turn[f][k], d = v - seen_turn[f][k];
                seen_turn[f][k] = v;
                if (!d || !fxpage_screen || t < 0 || stock[t].type < 0) continue;
                short d16 = (short)d;
                if (f) d16 = (short)(d16 >> 4);                 // shift: the fine turn, as the sound's controller makes it
                u32* w = &stock[t].words[k];
                STOCK_KNOB_MOVE((u32)(unsigned short)d16, STOCK_KNOB_ROWS + (u32)stock[t].type * 48u + (u32)k * 6u, w);
                op1f_log(3, LOG_FILE, 33, "insert fxpage: track %d knob %d%s by %d: word %08x", t + 1, k, f ? " fine" : "", (int)d16, *w);
            }
        // T1 to T4 still reach the tape's controller while the page shows: the page follows the selected track, to that
        // track's stock page when its slot holds a built stock effect, else back to insert's page.
        int sel = SELECTED_TRACK;
        if (fxpage_screen && sel != fxpage_track && !fxpage_open(sel)) {
            op1f_log(3, LOG_FILE, 34, "insert fxpage: track %d has no stock page: insert's page", sel + 1);
            fxpage_end();
            ++reopen;
        }
    }
    int track = SELECTED_TRACK;
    reset(track, now->ms);
    knobs(track, now->ms);
    tape_keep(now->ms);
    if (now->page == &op1f_card_insert && now->canvas) paint(now->canvas, track);
    else if (!now->page && now->canvas && now->mode == (u32)MODE_TAPE && now->screen == (u32)SCREEN_TAPE) mark(now->canvas, track);
    {   // the probe's new events
        static u32 probe_read;
        u32 n = probe_written;
        if (n - probe_read > (u32)PROBE_EVENTS) probe_read = n - PROBE_EVENTS;
        for (; probe_read != n; ++probe_read) {
            const ProbeEvent* p = &probe_ring[probe_read % PROBE_EVENTS];
            static const char* const WHAT[5] = { "?", "down", "down-shift", "up", "turn" };
            op1f_log(3, LOG_FILE, 40, "insert probe: %u %s key %u shift %u turn %d at %u ms", probe_read, p->what < 5u ? WHAT[p->what] : "?", p->key, p->shift, p->turn, p->ms);
        }
    }
    say(now->ms);
}
