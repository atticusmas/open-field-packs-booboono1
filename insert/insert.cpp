// Made for OS 1.7.3. The pack `insert`, version 12: a chain of two effect slots on each of the tape tracks 1 to 4, and 5 to 8
// where Faust's `8 tracks` (version 18 on) runs.
//
// The owner, in tape mode: a short press of the help key opens the chain page of the selected track, and closes it. Held,
// the help key shows the firmware's overlay as ever. T1 to T4 pick the track as ever, on every page of insert (with 8
// tracks, tape held and T1 to T4 pick 5 to 8, as 8 tracks has it).
// The chain page (the 24 knob gestures; blue is slot A, ochre slot B, red the chain):
//   blue / ochre   turn: the slot's amount (shift: fine); click: the slot's own page; shift + click: bypass on and off;
//                  press, turn, let go: the list, the effect under the cursor goes in the slot
//   grey           click: swap A and B
//   red            turn: the chain's amount (shift: fine); click: the chain on and off; shift + click: amounts back
// A slot's own page: the unit's own page for one of its effects (its knobs are the effect's, as on a sound), or for
// insert's own effects (low-pass, level) a page insert draws, blue and ochre their two values. A help tap goes back to
// the chain page. While any chain plays, the tape screen shows FX and the tracks beside the selected track's number.
// Everything is kept with the tape. Nothing is done and nothing written while every chain is silent.
//
// op1f_insert_block runs on the audio thread once a tape block (insert.s), after the resampler wrote each track's own
// output and the stereo sums, and before the firmware's mixer filters the sums. A track's output is after its level and
// pan and is exactly what the sums hold of it. The firmware adds the four outputs in order, saturating after each, so
// where nothing clips adding (wet - dry) to the sums is exact, and cheap. A block in which any sample of the sums or of
// a wet output is within 6 dB of full scale is made the long way: the saturated sum twice, of the dry outputs and with
// the wet ones in their places, and the sums become the wet one plus whatever they held beside the four tracks (8 tracks
// adds its own). The track's own output (dry) is only read.
//
// Tracks 5 to 8 (8 tracks 18 on, its three names op1f_ext_share*, weak here): 8 tracks adds each played track's share
// (after its strip and the tape level, as stock's outputs of 1 to 4) into a sum of its own, track 5 first, saturating,
// and that into the sums, before the firmware's mixer where insert's hook sits. A share is this block's when its block
// number is 8 tracks' count; else the track added nothing (its dry output is silence here). So 5 to 8 are taken as 1
// to 4 are: (wet - dry) into the sums, or the long way with 8 tracks' own order of adds.
//
// A track's chain: slot A works on the dry output and is mixed with it by its amount, slot B works on that and is mixed
// with it by its own amount, and the chain's amount mixes the result with the dry output. Amounts move a step a sample.
//
// The valve. Blocks are 581,000 cycles apart; one is late past 590,000. The processor is overloaded when the blocks are
// behind by more than 3 blocks (4.4 ms) net: each block's lateness added, each early one's taken off, so a late start
// that the next blocks catch up with (the firmware's buffer has room for it) counts for nothing. (A count of late gaps,
// tried first, faded slots with no dropout: the emulator's timed soaks have hundreds of gaps past 800,000 cycles that
// are caught up at once.) Before version 14 the net lateness had to pass 32 blocks (46 ms), which a mild overload took
// 1,200 blocks to reach, or when they came late by more than 32 blocks in all (46 ms), net of the others. Then the most
// costly slot still playing glides off (OVERLOAD on its card), and if the blocks keep coming late the next one, until
// the owner turns a knob of the page. It gives back what this pack costs and no more. (Before version 14 only the net
// lateness counted and every chain went off at once: a mild overload, each block a little late, took 1,200 blocks to
// close it; seen in a timed soak on the emulator, 2026-12-05.)
//
// The unit's own effects are built and run as fx train builds its wagons (Faust's `fx train`, MIT): see "The unit's own
// effects" below. Their pages are the unit's own, shown in tape mode through five hooks (insert.s). The packs' effects
// run through the base's rack (level 8): see "The packs' effects" below; their page is one insert draws.

#include "build_r6e_card.h"
#include "fx.h"
#include "fx_lowpass.h"
#include "fx_level.h"
#include "insert_face.h"

// The effects by number: a tape keeps an effect by its number here, so add new ones at the end. LIST is the order the
// owner sees them in.
static const Effect EFFECTS[] = {
    { "OFF", 0, 0, 0, 0, 0, 0, 0, 0, -1 },
    { "LOW-PASS", "CUTOFF", "RES", LP_CUT - 1, LP_CUT - 1, LP_RES - 1, 0, lowpass_hz, lowpass_run, -1 },   // starts open
    { "LEVEL", "LEVEL", 0, 64, 64, 0, 0, level_percent, level_run, -1 },
    { "DELAY", 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "GRID", 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    { "PUNCH", 0, 0, 0, 0, 0, 0, 0, 0, 2 },
    { "PHONE", 0, 0, 0, 0, 0, 0, 0, 0, 3 },
    { "NITRO", 0, 0, 0, 0, 0, 0, 0, 0, 6 },
    { "CWO", 0, 0, 0, 0, 0, 0, 0, 0, 7 },
    { "TERMINAL", 0, 0, 0, 0, 0, 0, 0, 0, 9 },
    { "SPRING", 0, 0, 0, 0, 0, 0, 0, 0, 4 },            // only with fx train (its region words)
    { "MOTHER", 0, 0, 0, 0, 0, 0, 0, 0, 5 },            // only with fx train (its region words)
    { "FAZER", 0, 0, 0, 0, 0, 0, 0, 0, 10 },            // only while the unit shows fazer (unlocked)
};
enum { EFFECT_COUNT = sizeof EFFECTS / sizeof EFFECTS[0] };
static const unsigned char LIST[] = { 0, 3, 4, 5, 6, 10, 11, 7, 8, 9, 12, 1, 2 };     // off, the unit's own, insert's own
enum { LIST_COUNT = sizeof LIST };

static const char LOG_FILE[] = "op1f/insert.cpp";
static const char KEPT[] = "insert_fx";
enum { PERIOD_MS = 10000, TRACKS = 8, STOCK_TRACKS = 4, EXT_TRACKS = TRACKS - STOCK_TRACKS, SLOTS = 2, PLACES = TRACKS * SLOTS, WORDS = 8, FULL = 1024, TRACK_WORDS = 128, AMOUNT_MOST = 64 };
enum { KEPT_VERSION = 3, KEPT_PLACE = 5 + WORDS, KEPT_V1_WORDS = 1 + STOCK_TRACKS * 4, KEPT_V2_WORDS = 1 + STOCK_TRACKS * 2 + STOCK_TRACKS * SLOTS * KEPT_PLACE,
       KEPT_WORDS = 1 + TRACKS * 2 + PLACES * KEPT_PLACE };
enum { BLOCK_CYCLES = 590000, LATE_MOST = 32 * BLOCK_CYCLES, LATE_SHED = 3 * BLOCK_CYCLES, SHED_REST = 32, GAP = 8 * BLOCK_CYCLES, NEAR_CLIP = 1 << 30 };
enum { KEY_HELP = 0, MODE_TAPE = 2, SCREEN_TAPE = 27, TAP_MS = 350, KNOBS = 4, PRESS0 = 61, CLICK0 = 54, SAVE_MS = 400, OPEN_MS = 40, OPEN_MOST_MS = 1000 };
enum { BLUE_K = 0, OCHRE_K = 1, GREY_K = 2, RED_K = 3, STEP = 1024, LIST_DETENTS = 1, AMOUNT_COARSE = 2 };

typedef i32* (*TrackOutputFn)(int track);               // the address of a track's output: 64 left words, 64 right words
#define STOCK_TRACK_OUTPUT ((TrackOutputFn)0x8f01e3ecu)
#define SUM_LEFT ((i32*)0x119027a0u)
#define SUM_RIGHT ((i32*)0x119028a0u)
#define SELECTED_TRACK (*(volatile int*)0x11905a08u)    // 0 to 3; 4 to 7 are tracks 5 to 8 of 8 tracks

// 8 tracks 18's shares of tracks 5 to 8 (its build_b_play.cpp, before op1f_mixer_ext, gives the contract): weak, so
// insert loads without it, and then only tracks 1 to 4 are offered.
extern "C" i32 __attribute__((weak)) op1f_ext_share[EXT_TRACKS][TRACK_WORDS] asm("op1f_ext_share");
extern "C" volatile u32 __attribute__((weak)) op1f_ext_share_blocks asm("op1f_ext_share_blocks");
extern "C" volatile u32 __attribute__((weak)) op1f_ext_share_at[EXT_TRACKS] asm("op1f_ext_share_at");
static inline int tracks_here() { return &op1f_ext_share_blocks && &op1f_ext_share_at && &op1f_ext_share ? TRACKS : STOCK_TRACKS; }
static inline int place_here(int p) { return (p >> 1) < tracks_here(); }

extern "C" const Op1fCard op1f_card_insert OP1F_NAMED("op1f_card_insert");
extern "C" void op1f_insert_block() OP1F_NAMED("op1f_insert_block");
extern "C" void insert_frame(const Op1fFrame* now) OP1F_NAMED("insert_frame");
extern "C" int insert_input(const Op1fInput* e) OP1F_NAMED("insert_input");
extern "C" void insert_changed(unsigned where, unsigned which, unsigned how) OP1F_NAMED("insert_changed");

// A slot as the owner set it (a place: track x 2 + slot, A 0 and B 1), and a track's chain: written by the frame
// function, read by the audio thread, single words. words: a unit's effect's eight values, as its page sets them.
struct Want { volatile int type, a, b, amount, bypass; volatile u32 words[WORDS]; };
struct Chain { volatile int amount, on; };
static Want want[PLACES];
static Chain chain[TRACKS];

static inline int held_to(int v, int most_) { return v < 0 ? 0 : v > most_ ? most_ : v; }
static inline int effect_of(int type) { return type < 0 || type >= (int)EFFECT_COUNT ? 0 : type; }

// ---------------------------------------------------------------- the packs' effects
//
// A slot's type PACK0 + id is the base's effect `id` (an entry of op1f_rack_list): made ready at insert's place (the
// slot's place, 0 to 7, OP1F_RACK_PLACES) by the frame function each frame, run on the audio thread by op1f_rack_run on
// the slot's buffers with its values in its own numbers. A place where it cannot run (memory being made ready, refused,
// switched off for its cost) passes the sound as it came. Its values are kept as words (value - low) << 16 in words 0
// to 3, and word 4 holds a 16-bit sum of its name: a tape finds its effect by number while the name still matches, else
// by name (ids move when packs come and go), else the slot is off. Layers (OP1F_EFFECT_LAYER) are not offered.
enum { PACK0 = 1000, PACK_IDS = 256, PACK_VALUES = OP1F_EFFECT_VALUES_MOST, NAME_WORD = 4 };
static inline int is_pack(int type) { return type >= PACK0 && type < PACK0 + PACK_IDS; }
static inline int slot_type(int type) { return is_pack(type) ? type : effect_of(type); }
extern "C" const Op1fCard op1f_card_insert OP1F_NAMED("op1f_card_insert");

// Other packs' effects: INSERT_PACKS 1 (from version 14; off in the release, version 11, which needs level 7 only and
// lists the unit's own effects and insert's). With it the card's level is 8 in recipe.json.
#ifndef INSERT_PACKS
#define INSERT_PACKS 1
#endif
static const Op1fRackEntry* rack_list(unsigned* count) {
#if INSERT_PACKS
    return op1f_rack_list(&op1f_card_insert, count);
#else
    *count = 0;
    return 0;
#endif
}

static const Op1fRackEntry* rack_entry(unsigned id) {
    unsigned count = 0;
    const Op1fRackEntry* e = rack_list(&count);
    for (unsigned i = 0; e && i < count; ++i, e = (const Op1fRackEntry*)((const char*)e + e->bytes))
        if (e->id == id) return e;
    return 0;
}

static u32 name_sum(const char* s) {                    // FNV-1a folded to 16 bits
    u32 h = 2166136261u;
    for (int i = 0; i < 16 && s[i]; ++i) { h ^= (unsigned char)s[i]; h *= 16777619u; }
    return (h ^ (h >> 16)) & 0xffffu;
}

// Whether an effect declares wagons (base 44): only those have a page a host can show (op1f_rack_page_show).
static int has_wagons(const Op1fEffect* fx) {
    return fx && fx->head.bytes >= (unsigned)OP1F_EFFECT_HOSTED_BYTES && *(const unsigned*)((const char*)fx + OP1F_EFFECT_HOSTED_AT) == (unsigned)OP1F_HOSTED_WAGONS;
}

static int pack_usable(const Op1fRackEntry* e) {
    return e && e->effect && !(e->effect->head.flags & OP1F_EFFECT_LAYER) && e->effect->count >= 1 && e->effect->count <= (unsigned)PACK_VALUES;
}

// The base gives a host OP1F_RACK_PLACES places (8), and insert has a slot for each of 16 places. A slot holding a
// pack's effect takes a free rack place (pack_slot: the rack place + 1, 0 none) and keeps it while it holds one; with
// none free it passes the sound (NO PLACE). Written by the frame function, read once a block by the audio thread.
static volatile int pack_slot[PLACES];

// An instance's own kept text (base 44: an effect that declares wagons keeps settings beyond its four values in a JSON
// object of at most OP1F_HOSTED_KEPT_MOST bytes, op1f_value_set with OP1F_KEEP_HOSTED). Insert asks for it once a frame
// (op1f_rack_kept), keeps it with the tape under KEPT_TEXTS ({"p<place>": the object, ...}) and hands it back
// (op1f_rack_place, before op1f_rack_ready) whenever the instance at a rack place changes: a pick, a load, a swap, a
// rack place taken again. A new pick starts with none. Weak: a base before 44 offers neither, and nothing is kept.
extern "C" int op1f_rack_place(const Op1fCard* card, unsigned which, unsigned place, const char* kept) __attribute__((weak));
extern "C" int op1f_rack_kept(const Op1fCard* card, unsigned which, char* out, unsigned room) __attribute__((weak));
extern "C" const unsigned op1f_hosted_1 __attribute__((weak));
static const char KEPT_TEXTS[] = "insert_kept";
static char kept_text[PLACES][OP1F_HOSTED_KEPT_MOST + 1];
static int placed_key[PLACES];                          // (type << 3 | rack place) + 1 handed with op1f_rack_place last, 0 none

static int rack_used() {
    int used = 0;
    for (int p = 0; p < PLACES; ++p) if (pack_slot[p]) used |= 1 << (pack_slot[p] - 1);
    return used;
}

// Whether place p could hold a pack's effect now.
static int pack_room(int p) { return pack_slot[p] || rack_used() != (1 << OP1F_RACK_PLACES) - 1; }

static int list_types[LIST_COUNT + OP1F_EFFECTS_MOST];   // the list the owner picks from (make_list)
static int list_count;

static const char* name_of(int type) {                  // a pack's name in capitals, as the unit's are shown (four at a time)
    if (is_pack(type)) {
        const Op1fRackEntry* e = rack_entry((unsigned)(type - PACK0));
        if (!e || !e->effect) return "GONE";
        static char upper[4][16];
        static int next;
        char* u = upper[next];
        next = (next + 1) & 3;
        int i = 0;
        for (; i < 15 && e->effect->head.name[i]; ++i) { char ch = e->effect->head.name[i]; u[i] = ch >= 'a' && ch <= 'z' ? (char)(ch - 32) : ch; }
        u[i] = 0;
        return u;
    }
    return EFFECTS[effect_of(type)].name;
}

// ---------------------------------------------------------------- the unit's own effects
//
// As fx train builds its wagons (Faust's `fx train`, build_r6c_chain.cpp, MIT): the type's constructor into memory of
// our own, its init (vtable + 0xc)(this, 0), and on the audio thread its process (vtable + 8)(this, left, right, words),
// the eight words each a value shifted left by sixteen. State the types keep outside their object is pointed at the
// place's own region around our call and put back after, so the unit's own instances never see ours: delay's and cwo's
// pointer-table entry 0, nitro's three static words, spring's and mother's region words (fx train's, below), and the
// effects' meter table (every type keeps its levels there for its page).
typedef unsigned char u8;
typedef void (*StockCtorFn)(void* storage);
typedef void (*StockInitFn)(void* self, int index);
typedef void (*StockProcessFn)(void* self, i32* left, i32* right, void* words);
typedef void (*StockArrayCtorFn)(void* storage, int count, int size, void* ctor, void* dtor);
typedef void* (*StockMallocFn)(int heap, u32 bytes);
typedef void (*StockRegionCtorFn)(void* region);
static const u32 STOCK_CTOR[11] = { 0x8d5061fcu, 0x8d508984u, 0x8d50f8f0u, 0x8d511ac8u, 0x8d517c84u, 0x11a071bau, 0x8d50822cu, 0x8d50256cu, 0, 0, 0x8d510616u };   // fx train's
static const unsigned short STOCK_DEFAULT[11][WORDS] = {
    { 8000, 8000, 8000, 8000, 0, 0, 0, 0 }, { 8000, 8000, 18000, 18000, 8000, 8000, 8000, 8000 }, { 6000, 15000, 20000, 28000, 8000, 8000, 8000, 8000 },
    { 8000, 8000, 8000, 16000, 8000, 8000, 8000, 8000 }, { 8000, 15000, 2000, 20000, 8000, 8000, 8000, 8000 }, { 17000, 0, 17000, 17000, 0, 0, 0, 0 },
    { 500, 0, 10500, 16000, 0, 0, 0, 0 }, { 5000, 8192, 16384, 32767, 0, 0, 0, 0 }, { 16384, 16384, 16384, 11253, 0, 0, 0, 0 },
    { 18203, 13235, 8091, 32767, 0, 0, 0, 0 }, { 7802, 20560, 9322, 21695, 0, 0, 0, 0 } };
enum { STOCK_TERMINAL = 9, STOCK_SPRING = 4, STOCK_MOTHER = 5, STOCK_FAZER = 10, STOCK_OBJ_WORDS = 128, STOCK_REGION = 512 * 1024, REGIONS = 8,
       KIND_NONE = 0, KIND_DELAY = 1, KIND_CWO = 2, KIND_NITRO = 3, KIND_SPRING = 4, KIND_MOTHER = 5, SPRING_BYTES = 58272, METER_WORDS = 32 };
#define STOCK_DELAY_TABLE ((volatile u32*)0x84ad0700u)
#define STOCK_CWO_TABLE ((volatile u32*)0x84ad06f8u)
#define STOCK_NITRO_STATIC ((volatile u32*)0x080266e8u)
#define STOCK_MALLOC ((StockMallocFn)0x8fcc5a68u)
#define METER_TABLE ((volatile u32*)0x119047d4u)            // 16 entries of 8 bytes: the levels effects keep for their pages
#define MOTHER_REGION_CTOR ((StockRegionCtorFn)0x8d507338u)   // a mother region as the boot makes stock's (fx train's)
#define FAZER_SHOWN (*(volatile u8*)0x8401f0f4u)               // not 0 while the unit shows fazer (unlocked; fx train reads it)

// Spring and mother compute their state's address from an immediate in their process (spring 0x84ab3fb0 + 58,272 x
// index, mother 0x8402960c + 0x42318 x index). fx train replaces the three loads with stubs that read its words
// op1f_spring_base / op1f_mother_base (build_h_regions.s). Insert asks for the two names weakly; until fx train exports
// them it finds them through fx train's patch: at 0x8d517dfe its absolute call (0xde00, target high, target low) goes
// to its stub op1f_spring_base_p4 (P4.H = hi; P4.L = lo; P4 = [P4]; RTS), and two stubs on (+0x1c) is op1f_mother_base_p4
// in the same shape. Any word that does not match: nothing found, and spring and mother are not offered. Read only.
extern "C" volatile u32 __attribute__((weak)) op1f_spring_base asm("op1f_spring_base");
extern "C" volatile u32 __attribute__((weak)) op1f_mother_base asm("op1f_mother_base");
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

struct Stock {
    void* volatile obj;                                 // the audio thread reads it once a block; 0 while none is built
    volatile int kind;                                  // written before obj
    int type;                                           // the type built, -1 none, -2 waiting a frame for the audio thread to leave the old one
    u32 which;
    u32 buf[2][STOCK_OBJ_WORDS];
    u8* region;
    u32 nitro[3];
    u32 words[WORDS];                                   // the eight words its process reads
    u32 meter[METER_WORDS];                             // its own copy of the effects' meter table, swapped in around its process
    void* pending;                                      // built, not yet published: its first blocks run on silence first (warm)
    int warm_left;
};
// Grid, spring and mother do about twice their work in their first 16 blocks of process after they are built (grid and
// mother 16 blocks, spring fewer; measured 2026-12-04 with the emulator's unit timing: grid and mother about 75,000
// cycles a block, then 36,000 and 34,000), and only then: a replay after a stop does not. Several such instances built
// together and first heard together made the unit's audio block late as play started. So they run their first
// WARM_BLOCKS blocks on silence on the display thread, one a frame with interrupts masked (their fixed state is shared
// with the sound's own instances), while the tape stands; while it plays they are published at once (one at a time is
// within budget). The others showed no such start.
enum { WARM_BLOCKS = 18 };
static inline int needs_warm(int type) { return type == 1 || type == 4 || type == 5; }
static volatile u32 blocks;                             // tape blocks since the start (the audio thread counts them)
static void stock_warm(Stock* k);
static Stock stock[PLACES];
static volatile u32 stock_calls, stock_builds;
static int stock_regions;
// Delay, cwo, spring and mother keep state in a region of 512 KiB (4 MB for all eight, heap 0, made once). A place takes
// one when such an instance is built and gives it back when the place holds no instance any more (its old one left by
// the audio thread a frame before). The budget lets about five of them play at once, so eight are enough for 16 places.
static u8* region_pool[REGIONS];
static int region_place[REGIONS];                       // the place holding each region, -1 none
static int region_take(int p) {
    for (int r = 0; r < REGIONS; ++r) if (region_place[r] == p) return 1;
    for (int r = 0; r < REGIONS; ++r) if (region_place[r] < 0 && region_pool[r]) { region_place[r] = p; stock[p].region = region_pool[r]; return 1; }
    return 0;
}
static void region_give(int p) {
    for (int r = 0; r < REGIONS; ++r) if (region_place[r] == p) region_place[r] = -1;
    stock[p].region = 0;
}

// The unit's effect a type stands for, if it can be built here now; else -1.
static int stock_of(int type) {
    int st = EFFECTS[effect_of(type)].stock;
    if (st < 0 || (st != STOCK_TERMINAL && !STOCK_CTOR[st])) return -1;
    if (st == STOCK_SPRING && !spring_word) return -1;          // no fx train: no region word to point
    if (st == STOCK_MOTHER && !mother_word) return -1;
    if (st == STOCK_FAZER && !FAZER_SHOWN) return -1;
    return st;
}

// Whether the owner may pick a type here now.
static int offered(int type) { if (is_pack(type)) return pack_usable(rack_entry((unsigned)(type - PACK0))); return EFFECTS[effect_of(type)].stock < 0 || stock_of(type) >= 0; }

// ---------------------------------------------------------------- the budget
//
// Insert keeps the cycles of all its slots under BUDGET a block (25 % of a block of 581,000 cycles). A slot costs what
// its effect was measured to take at most (the unit's own, 2026-12-04, emulator and unit), what a pack's effect
// declares, and SLOT_COST for insert's copy and mix around it. Every slot with an effect counts, bypassed or not, so a
// bypass taken off or a chain switched on never goes over. A pick that would go over is refused (greyed in the list);
// a tape whose chains cost more is taken in place order (track 1 A, 1 B, 2 A...) until the budget, and the slots past
// it pass the sound (OVER BUDGET) and stay kept as they are. On the unit, insert at about 31 % in steady play made no
// late block; at about 40 % with picks and tape loads, it did. With 8 tracks, one budget for all eight tracks. Places of
// tracks 5 to 8 without 8 tracks cost nothing (they are kept, not played).
enum { BUDGET = 145000, SLOT_COST = 5000 };
static const int STOCK_COST[11] = { 22000, 53000, 83000, 47000, 40000, 40000, 41000, 45000, 0, 36000, 18000 };
static volatile int over[PLACES];                       // the frame function: the place is past the budget and passes the sound

static volatile u32 recent_most;                        // insert's cycles a block, the most of late, decaying (for a pick's room)

static int cost_of(int type) {
    if (!type) return 0;
    if (is_pack(type)) {
        const Op1fRackEntry* e = rack_entry((unsigned)(type - PACK0));
        return (pack_usable(e) ? (int)e->effect->cycles : 0) + SLOT_COST;
    }
    int t = effect_of(type);
    int st = EFFECTS[t].stock;
    if (st >= 0) return STOCK_COST[st] + SLOT_COST;
    return (t == 1 ? 8000 : 3000) + SLOT_COST;          // insert's own: low-pass, level
}

// What the places cost now, the place `except` left out, and those past the budget too.
static int cost_now(int except) {
    int sum = 0;
    for (int p = 0; p < PLACES; ++p) if (p != except && !over[p] && place_here(p)) sum += cost_of(want[p].type);
    return sum;
}
// A pick fits when the other places' cost, as declared or as insert has run of late (whichever is more), and the new
// effect's stay within the budget: a running chain that costs more than it declares leaves less room.
static int fits(int p, int type) {
    int others = cost_now(p);
    int seen = (int)recent_most - (want[p].type && !over[p] && place_here(p) ? cost_of(want[p].type) : 0);
    if (seen > others) others = seen;
    return others + cost_of(type) <= BUDGET;
}

// Once a frame: which places are past the budget, in place order.
static void budget_frame() {
    int sum = 0;
    for (int p = 0; p < PLACES; ++p) {
        int cost = place_here(p) ? cost_of(want[p].type) : 0;
        int was = over[p], now = cost && sum + cost > BUDGET;
        if (!now) sum += cost;
        if (now != was) {
            over[p] = now;
            op1f_log(3, LOG_FILE, 26, "insert budget: track %d slot %c %s (%d cycles; %d of %d before it)", (p >> 1) + 1, 'A' + (p & 1),
                     now ? "past the budget: passes the sound" : "within the budget again", cost, sum - (now ? 0 : cost), (int)BUDGET);
        }
    }
}

// Once a frame, after the budget: each place holding a pack's effect keeps its rack place or takes a free one.
static void pack_places_frame() {
    for (int p = 0; p < PLACES; ++p)
        if (pack_slot[p] && (!is_pack(want[p].type) || over[p] || !place_here(p))) {
            pack_slot[p] = 0;
            placed_key[p] = 0;
            op1f_log(3, LOG_FILE, 28, "insert packs: track %d slot %c gives its rack place back", (p >> 1) + 1, 'A' + (p & 1));
        }
    int used = rack_used();
    for (int p = 0; p < PLACES; ++p) {
        if (pack_slot[p] || !is_pack(want[p].type) || over[p] || !place_here(p)) continue;
        for (int w = 0; w < (int)OP1F_RACK_PLACES; ++w)
            if (!(used & (1 << w))) {
                used |= 1 << w;
                pack_slot[p] = w + 1;
                op1f_log(3, LOG_FILE, 29, "insert packs: track %d slot %c takes rack place %d", (p >> 1) + 1, 'A' + (p & 1), w);
                break;
            }
    }
}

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

// The display thread: the instance each place wants. Another type is built at the frame after the old one was
// unpublished (a frame is 17 ms, a block 1.45 ms), into the other buffer, with the place's own words.
static void stock_frame() {
    if (!stock_regions) {
        stock_regions = -1;
        u8* pool = (u8*)STOCK_MALLOC(0, (u32)STOCK_REGION * REGIONS + 32);
        for (int r = 0; r < REGIONS; ++r) region_place[r] = -1;
        if (pool) {
            u32 base = ((u32)pool + 31u) & ~31u;
            for (int r = 0; r < REGIONS; ++r) region_pool[r] = (u8*)(base + (u32)STOCK_REGION * r);
            stock_regions = 1;
        }
        for (int p = 0; p < PLACES; ++p) stock[p].type = -1;
        find_region_words();
        op1f_log(3, LOG_FILE, 20, "insert stock: regions %s at %p; spring's region word %p, mother's %p (%s); fazer shown %d", stock_regions > 0 ? "made" : "REFUSED", pool,
                 spring_word, mother_word, &op1f_spring_base ? "fx train's names" : "found through fx train's patch", (int)FAZER_SHOWN);
    }
    static u32 blocks_seen;
    u32 b_now = blocks;
    int moving = b_now != blocks_seen;                  // the tape moved since the last frame
    blocks_seen = b_now;
    for (int p = 0; p < PLACES; ++p) {
        Stock* k = &stock[p];
        int wanted = over[p] || !place_here(p) ? -1 : stock_of(want[p].type);
        if (k->type == wanted && k->pending) {          // warm a block, or publish
            if (!moving && k->warm_left > 0) { stock_warm(k); --k->warm_left; }
            if (moving || k->warm_left <= 0) {
                void* b = k->pending;
                k->pending = 0;
                asm volatile("" ::: "memory");
                k->obj = b;
                op1f_log(3, LOG_FILE, 23, "insert stock: track %d slot %c type %d published (%d warm blocks left)", (p >> 1) + 1, 'A' + (p & 1), wanted, k->warm_left);
            }
            continue;
        }
        if (k->type == wanted) continue;
        k->pending = 0;
        if (k->obj) { k->obj = 0; k->type = -2; continue; }
        if (wanted < 0) { k->type = -1; region_give(p); continue; }
        int kind = wanted == 0 ? KIND_DELAY : wanted == 7 ? KIND_CWO : wanted == 6 ? KIND_NITRO : wanted == STOCK_SPRING ? KIND_SPRING : wanted == STOCK_MOTHER ? KIND_MOTHER : KIND_NONE;
        int regional = kind == KIND_DELAY || kind == KIND_CWO || kind == KIND_SPRING || kind == KIND_MOTHER;
        if (!regional) region_give(p);
        else if (stock_regions <= 0 || !region_take(p)) {
            k->type = -1;
            static int said_none;
            if (!said_none) { said_none = 1; op1f_log(2, LOG_FILE, 22, "insert stock: no region free for track %d slot %c", (p >> 1) + 1, 'A' + (p & 1)); }
            continue;
        }
        if (kind == KIND_DELAY || kind == KIND_CWO) { u32* r = (u32*)k->region; for (u32 i = 0; i < 262144u / 4; ++i) r[i] = 0; }
        if (kind == KIND_SPRING) { u32* r = (u32*)k->region; for (u32 i = 0; i < (u32)SPRING_BYTES / 4; ++i) r[i] = 0; }
        if (kind == KIND_MOTHER) MOTHER_REGION_CTOR(k->region);
        k->nitro[0] = k->nitro[1] = k->nitro[2] = 0;
        u32 which = k->which ^ 1u;
        u32* b = k->buf[which];
        for (int i = 0; i < STOCK_OBJ_WORDS; ++i) b[i] = 0;
        stock_construct(b, wanted);
        ((StockInitFn)(*(u32**)b)[3])(b, 0);
        for (int i = 0; i < WORDS; ++i) k->words[i] = want[p].words[i];
        for (int i = 0; i < METER_WORDS; ++i) k->meter[i] = 0;
        k->which = which;
        k->type = wanted;
        k->kind = kind;
        ++stock_builds;
        if (needs_warm(wanted)) { k->pending = b; k->warm_left = WARM_BLOCKS; }
        else { asm volatile("" ::: "memory"); k->obj = b; }
        op1f_log(3, LOG_FILE, 21, "insert stock: track %d slot %c built type %d (kind %d) at %p", (p >> 1) + 1, 'A' + (p & 1), wanted, kind, b);
    }
}

// The instance's process on the two buffers in place, its fixed state pointed at its region.
static void stock_call(Stock* k, void* obj, i32* left, i32* right) {
    StockProcessFn process = (StockProcessFn)(*(u32**)obj)[2];
    u32 theirs[METER_WORDS];                            // the sound's meters out, the place's in, and back after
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
}

// The audio thread: a published instance.
static void stock_run(int p, int type, i32* left, i32* right) {
    Stock* k = &stock[p];
    void* obj = k->obj;
    if (!obj || k->type != type) return;                // not built yet: the buffers stay as they came
    stock_call(k, obj, left, right);
    ++stock_calls;
}

// The display thread: one warm block of a pending instance, on silence, with interrupts masked.
static i32 warm_room[2][SAMPLES];
static void stock_warm(Stock* k) {
    for (int i = 0; i < SAMPLES; ++i) warm_room[0][i] = warm_room[1][i] = 0;
    u32 mask;
    asm volatile("cli %0;" : "=d"(mask) : : "memory");
    stock_call(k, k->pending, warm_room[0], warm_room[1]);
    asm volatile("sti %0;" : : "d"(mask) : "memory");
}

// ---------------------------------------------------------------- the audio thread

struct Slot { int type; i32 amount; i32 state[2][FX_STATE]; };      // what plays at a place: the effect, its amount (0 to FULL), its memory
static volatile int pack_ready[PLACES];                 // the frame function: the place's pack effect is ready (op1f_rack_ready answered 0)
static volatile int pack_values[PLACES][PACK_VALUES];   // the frame function: its values in its own numbers
static volatile u32 pack_runs, pack_refused;
static Slot slot[PLACES];
static i32 chain_now[TRACKS];                           // a chain's amount as it plays (0 to FULL)
static i32 room[TRACKS][SLOTS][2][SAMPLES];             // a track's two slots' outputs, left and right
static volatile u32 most, total, timed, exact, trips, worst_gap, clear;
static volatile int tripped;                            // a slot is faded out by the valve (the frame function keeps it)
static volatile int shed[PLACES];                       // the valve faded this place out: the frame function sets and clears it
static volatile u32 shed_asked;                         // the audio thread: one more slot should go
static volatile i32 late_most;                          // the most net lateness since the last gap line
static volatile u32 gaps_over[5];                       // blocks whose gap passed 590K, 610K, 640K, 700K, 800K cycles, since the last line
static int shed_rest;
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

// wet becomes dry + amount x (wet - dry), the amount moving a step a sample. Answers the OR of the magnitudes, to see a
// wet output near full scale.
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

// The sums made again: the saturated sum of the wet outputs, and what the sums held beside the dry ones. In the
// firmware's order: tracks 1 to 4 added one by one, saturating after each; then 8 tracks' own sum of 5 to 8 (from 0,
// track 5 first, saturating after each) added to that once.
static void mix(i32* sum, const i32* const* dry, const i32* const* wet, int here) {
    const i32 *d0 = dry[0], *d1 = dry[1], *d2 = dry[2], *d3 = dry[3];
    const i32 *w0 = wet[0], *w1 = wet[1], *w2 = wet[2], *w3 = wet[3];
    if (here <= STOCK_TRACKS) {
        for (int i = 0; i < SAMPLES; ++i) {
            i32 d = add_s(add_s(add_s(d0[i], d1[i]), d2[i]), d3[i]);
            i32 w = add_s(add_s(add_s(w0[i], w1[i]), w2[i]), w3[i]);
            sum[i] = add_s(w, sub_s(sum[i], d));
        }
        return;
    }
    const i32 *d4 = dry[4], *d5 = dry[5], *d6 = dry[6], *d7 = dry[7];
    const i32 *w4 = wet[4], *w5 = wet[5], *w6 = wet[6], *w7 = wet[7];
    for (int i = 0; i < SAMPLES; ++i) {
        i32 d = add_s(add_s(add_s(add_s(d0[i], d1[i]), d2[i]), d3[i]), add_s(add_s(add_s(d4[i], d5[i]), d6[i]), d7[i]));
        i32 w = add_s(add_s(add_s(add_s(w0[i], w1[i]), w2[i]), w3[i]), add_s(add_s(add_s(w4[i], w5[i]), w6[i]), w7[i]));
        sum[i] = add_s(w, sub_s(sum[i], d));
    }
}
static i32 silence[TRACK_WORDS];                        // the dry output of a track 5 to 8 that added nothing this block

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
    if (gap > 590000u) { gaps_over[0] = gaps_over[0] + 1;
        if (gap > 610000u) { gaps_over[1] = gaps_over[1] + 1;
            if (gap > 640000u) { gaps_over[2] = gaps_over[2] + 1;
                if (gap > 700000u) { gaps_over[3] = gaps_over[3] + 1; if (gap > 800000u) gaps_over[4] = gaps_over[4] + 1; } } } }
    if (late > late_most) late_most = late;
    if (shed_rest) --shed_rest;                         // a slot is gliding off: let it go before asking again
    else if (late > (i32)LATE_SHED) {
        shed_asked = shed_asked + 1;
        late = 0; shed_rest = SHED_REST;
    }
    return 0;
}

extern "C" void op1f_insert_block() {
    ++blocks;
    u32 start = cycles();
    int fresh = watch(start);
    int target[PLACES], chain_target[TRACKS], work = 0;
    int here = tracks_here();
    for (int t = 0; t < TRACKS; ++t) {
        if (t >= here) chain_now[t] = 0;                // no 8 tracks: tracks 5 to 8 are not played
        chain_target[t] = t < here && chain[t].on ? held_to(chain[t].amount, AMOUNT_MOST) << 4 : 0;
        int live = chain_target[t] || chain_now[t];
        for (int s = 0; s < SLOTS; ++s) {
            int p = t * SLOTS + s;
            Slot* sl = &slot[p];
            int type = over[p] || t >= here ? 0 : slot_type(want[p].type);
            if (sl->amount == 0 && sl->type != type) { sl->type = type; forget(sl); }     // swapped only while nothing is heard of it
            target[p] = live && sl->type == type && type != 0 && !want[p].bypass && !shed[p] ? held_to(want[p].amount, AMOUNT_MOST) << 4 : 0;
            if (live && sl->type != 0 && (sl->amount || target[p])) work = 1;
            if (fresh) forget(sl);
        }
    }
    if (!work) {                                        // all silent: nothing is written; the chains' amounts settle
        for (int t = 0; t < TRACKS; ++t) chain_now[t] = chain_target[t];
        return;
    }
    const i32* out = STOCK_TRACK_OUTPUT(0);
    const i32 *dry[2][TRACKS], *wet[2][TRACKS];
    i32 loud = 0;
    u32 ext_block = here > STOCK_TRACKS ? op1f_ext_share_blocks : 0;
    for (int t = 0; t < here; ++t) {
        const i32* src = t < STOCK_TRACKS ? out + t * TRACK_WORDS
                       : op1f_ext_share_at[t - STOCK_TRACKS] == ext_block ? op1f_ext_share[t - STOCK_TRACKS] : silence;
        const i32* d[2] = { src, src + SAMPLES };
        i32* x[2] = { 0, 0 };                           // the chain's sound so far, once a slot played (else the dry output)
        int live = chain_target[t] || chain_now[t];
        for (int s = 0; s < SLOTS; ++s) {
            int p = t * SLOTS + s;
            Slot* sl = &slot[p];
            int pack = is_pack(sl->type);
            const Effect* fx = &EFFECTS[pack ? 0 : sl->type];
            int on = live && (pack || fx->run != 0 || fx->stock >= 0) && (sl->amount || target[p]);
            if (!on) { if (sl->type != 0) forget(sl); continue; }          // not run: it starts from silence when it is heard again
            i32* y[2] = { room[t][s][0], room[t][s][1] };
            const i32* in[2] = { x[0] ? x[0] : d[0], x[1] ? x[1] : d[1] };
            if (pack) {                                 // a pack's effect, through the base's rack, in place
                for (int i = 0; i < SAMPLES; ++i) { y[0][i] = in[0][i]; y[1][i] = in[1][i]; }
                int which = pack_slot[p] - 1;
                if (pack_ready[p] && which >= 0) {
                    int v[PACK_VALUES];
                    for (int i = 0; i < PACK_VALUES; ++i) v[i] = pack_values[p][i];
                    Op1fRackRun run = { (unsigned)sizeof(Op1fRackRun), (unsigned)(sl->type - PACK0), (unsigned)OP1F_RACK_VALUES, (unsigned)SAMPLES,
                                        y[0], y[1], v, 1u, fresh ? 1u : 0u };
#if INSERT_PACKS
                    if (op1f_rack_run(&op1f_card_insert, (unsigned)which, &run) == 0) ++pack_runs;
                    else ++pack_refused;
#else
                    (void)run;
#endif
                }
            } else if (fx->stock >= 0) {                // the unit's own effect works on both sides at once, in place
                for (int i = 0; i < SAMPLES; ++i) { y[0][i] = in[0][i]; y[1][i] = in[1][i]; }
                stock_run(p, fx->stock, y[0], y[1]);
            } else {
                int a = held_to(want[p].a, fx->most_a), b = held_to(want[p].b, fx->most_b);
                for (int side = 0; side < 2; ++side) fx->run(sl->state[side], in[side], y[side], a, b);
            }
            for (int side = 0; side < 2; ++side) { blend(y[side], in[side], sl->amount, target[p]); x[side] = y[side]; }
            sl->amount = glide(sl->amount, target[p]);
        }
        for (int side = 0; side < 2; ++side) {
            dry[side][t] = wet[side][t] = d[side];
            if (!x[side]) continue;                     // no slot played: the track is dry
            loud |= blend(x[side], d[side], chain_now[t], chain_target[t]);
            wet[side][t] = x[side];
        }
        chain_now[t] = glide(chain_now[t], chain_target[t]);
    }
    if ((loud | sums_all()) >= (i32)NEAR_CLIP) {
        ++exact;
        mix(SUM_LEFT, dry[0], wet[0], here);
        mix(SUM_RIGHT, dry[1], wet[1], here);
    } else {
        for (int t = 0; t < here; ++t) {
            if (wet[0][t] == dry[0][t]) continue;
            add(SUM_LEFT, dry[0][t], wet[0][t]);
            add(SUM_RIGHT, dry[1][t], wet[1][t]);
        }
    }
    asm volatile("CSYNC;");                             // open-field's emulator/docs/FREEZE-ADVISORY.md: free, and may help
    u32 spent = cycles() - start;
    if (clear) { clear = 0; most = 0; }
    if (spent > most) most = spent;
    u32 r = recent_most;
    recent_most = spent > r ? spent : r - (r >> 10);
    total += spent;
    ++timed;
}

// ---------------------------------------------------------------- the unit's own page for a slot, in tape mode
//
// The tape's controller answers the screen the firmware shows through the word +0x24 of its table (0x8401023c:
// 0x8c0c1ac8, screen 27). While a slot's page is wanted, our function in that word answers the effect's screen
// (screen_of 0x8fc273f0) instead, and the firmware's request (0x8c0b2554, with interrupts masked) shows it. The page's
// update reads a sound slot's words, type and meters: five hooks (insert.s) point those reads at the place's own.
typedef u32 (*ScreenGetFn)(void* self);
typedef u32 (*ScreenOfFn)(u32 type);
typedef void (*RequestFn)();
typedef u32 (*KnobMoveFn)(u32 delta, u32 row, u32* word);   // 0x8d511d24: moves a word by the knob row of its effect
#define TAPE_VTABLE_SCREEN ((volatile u32*)(0x8401023cu + 0x24u))
#define STOCK_KNOB_MOVE ((KnobMoveFn)0x8d511d24u)
#define STOCK_KNOB_ROWS 0x840afe60u                      // 48 bytes a type, 6 a knob
static volatile u32 tape_screen_orig;                   // what stood in the word before ours
static volatile int fxpage_screen;                      // the screen to answer, 0: the tape's own
static int fxpage_place = -1;
extern "C" volatile u32 op1f_insert_fxread_synth OP1F_NAMED("op1f_insert_fxread_synth");
extern "C" volatile u32 op1f_insert_fxread_drum OP1F_NAMED("op1f_insert_fxread_drum");
extern "C" volatile u32 op1f_insert_fxtype_synth OP1F_NAMED("op1f_insert_fxtype_synth");
extern "C" volatile u32 op1f_insert_fxtype_drum OP1F_NAMED("op1f_insert_fxtype_drum");
extern "C" volatile u32 op1f_insert_fxmeter OP1F_NAMED("op1f_insert_fxmeter");
extern "C" volatile u32 op1f_insert_fxon OP1F_NAMED("op1f_insert_fxon");     // not 0: the sounds' "is the effect on" answer on, so a track's page never shows FX OFF (insert.s)
static volatile u32 fxpage_type;                        // the place's type, for the page's read of a slot's type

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

// The unit's page of place p, if it holds a unit's effect whose instance is built: answers 1.
static int fxpage_open(int p) {
    if (p < 0 || p >= PLACES) return 0;
    int st = stock_of(want[p].type);
    if (st < 0 || stock[p].type != st) return 0;
    fxpage_hook();
    op1f_insert_fxread_synth = (u32)stock[p].words - 0x119036e0u;
    op1f_insert_fxread_drum = (u32)stock[p].words - 0x119039e0u;
    fxpage_type = (u32)st;
    op1f_insert_fxtype_synth = ((u32)&fxpage_type - 0x11904794u) >> 2;
    op1f_insert_fxtype_drum = ((u32)&fxpage_type - 0x119047b4u) >> 2;
    op1f_insert_fxmeter = (u32)stock[p].meter - 0x119047d4u;
    op1f_insert_fxon = 1;
    u32 scr = ((ScreenOfFn)0x8fc273f0u)((u32)st);
    fxpage_place = p;
    fxpage_screen = (int)scr;
    fxpage_request();
    op1f_log(3, LOG_FILE, 31, "insert fxpage: track %d slot %c type %d: screen %u asked", (p >> 1) + 1, 'A' + (p & 1), st, scr);
    return 1;
}

static void fxpage_end() {
    op1f_insert_fxread_synth = 0;
    op1f_insert_fxread_drum = 0;
    op1f_insert_fxtype_synth = 0;
    op1f_insert_fxtype_drum = 0;
    op1f_insert_fxmeter = 0;
    op1f_insert_fxon = 0;
    fxpage_screen = 0;
    fxpage_place = -1;
    fxpage_request();
    op1f_log(3, LOG_FILE, 32, "insert fxpage: back to the tape's screen");
}

// ---------------------------------------------------------------- keys and knobs, on the key thread
//
// The key thread keeps the help key's taps and hands every knob event on insert's page to the frame function through a
// ring (it writes an entry, then the count); the frame function does the rest, in order. Turns over a unit's page go to
// that page's knobs.
struct KnobEvent { u32 what, key, shift; int turn; };
enum { EVENTS = 64 };
static KnobEvent ring[EVENTS];
static volatile u32 written;
static volatile int taps;                               // short presses of the help key over the tape or insert's page
static volatile int page_ends;                          // short presses of the help key over a unit's page
static volatile int fx_turn[2][KNOBS];                  // turns over a unit's page: [0] plain, [1] with shift; 1024 a step
static u32 tap_ms;
static int tap;                                         // the help key is down and may be a short press

// A knob's event: a turn names the knob (0 to 3); a key's down or up names the key, where 2 to 5 are the mode keys (synth,
// drum, tape, mixer), never a knob. Before version 14 a down of synth or drum was taken as a knob's: the mode keys did
// nothing over insert's pages.
static inline int knob_key(u32 what, u32 key) {
    if (what == (u32)OP1F_TURN) return key < (u32)KNOBS;
    return (key >= (u32)CLICK0 && key < (u32)(CLICK0 + KNOBS)) || (key >= (u32)PRESS0 && key < (u32)(PRESS0 + KNOBS));
}

extern "C" int insert_input(const Op1fInput* e) {
    if (e->bytes < 36u) return 0;
    if (e->what == (u32)OP1F_DOWN && e->key == (u32)KEY_HELP) {
        tap = e->mode == (u32)MODE_TAPE || e->mine;
        tap_ms = op1f_ms();
        if (e->mine) return 1;                          // over insert's page: insert's (the frame function answers the tap)
        return tap ? OP1F_SEEN : 0;                     // the firmware gets it too: its overlay while the key is held
    }
    if (e->what == (u32)OP1F_UP && e->key == (u32)KEY_HELP) {
        if (tap && op1f_ms() - tap_ms < (u32)TAP_MS) {
            if (fxpage_screen) page_ends = page_ends + 1;
            else taps = taps + 1;                       // the frame function answers it: the mode is the overlay's still
        }
        tap = 0;
        return 0;
    }
    if (e->what != (u32)OP1F_UP) tap = 0;               // another key or knob while help is held: not a short press
    if (fxpage_screen && e->what == (u32)OP1F_TURN && e->key < (u32)KNOBS) {
        int f = e->shift ? 1 : 0;
        fx_turn[f][e->key] = fx_turn[f][e->key] + e->turn;
        return 1;
    }
    if (!e->mine || !knob_key(e->what, e->key)) return 0;
    u32 n = written;
    KnobEvent* r = &ring[n % EVENTS];
    r->what = e->what; r->key = e->key; r->shift = e->shift; r->turn = e->turn;
    asm volatile("" ::: "memory");
    written = n + 1;
    return 1;
}

// ---------------------------------------------------------------- kept with the tape
//
// "insert_fx": [3, then each of the eight tracks' chain amount and on, then each of the 16 places' type, a, b, amount,
// bypass and eight words]. Version 2 (the same for four tracks) is read into tracks 1 to 4, version 1 (one slot a track:
// type, a, b, amount) into their slot A. Tracks 5 to 8 are kept with the tape whether 8 tracks runs or not.

static volatile u32 load_told;                          // 1 a tape to read, 2 a new one

extern "C" void insert_changed(unsigned where, unsigned which, unsigned how) {
    if (where != (unsigned)OP1F_KEEP_TAPE) return;
    if (how == (unsigned)OP1F_KEPT_LOADED || how == (unsigned)OP1F_KEPT_START) load_told = 1;
    if (how == (unsigned)OP1F_KEPT_MADE) load_told = 2;
}

static char text[OP1F_VALUE_MOST];
static int numbers[KEPT_WORDS];
static int have_tape, dirty;
static u32 dirty_ms;

// The whole numbers of "[1,2,...]", 0 to 65535: answers how many, or -1 for anything else.
static int read_numbers(const char* p, int* out, int room_) {
    int n = 0;
    if (*p++ != '[') return -1;
    for (;;) {
        while (*p == ' ') ++p;
        int v = 0, digits = 0;
        while (*p >= '0' && *p <= '9') { if (v > 6553) return -1; v = v * 10 + (*p++ - '0'); ++digits; }
        if (!digits || v > 65535 || n >= room_) return -1;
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

// A place set to an effect at its first values.
static void set_effect(int p, int type) {
    Want* w = &want[p];
    kept_text[p][0] = 0;                                // a new effect starts with no kept text of its own
    placed_key[p] = 0;                                  // and the base is handed that at its next ready
    if (is_pack(type)) {
        const Op1fRackEntry* e = rack_entry((unsigned)(type - PACK0));
        if (pack_usable(e)) {
            const Op1fEffect* f = e->effect;
            w->a = w->b = 0;
            for (int i = 0; i < WORDS; ++i) w->words[i] = 0;
            for (unsigned i = 0; i < f->count; ++i) w->words[i] = (u32)(f->params[i].start - f->params[i].low) << 16;
            w->words[NAME_WORD] = name_sum(f->head.name) << 16;
            w->type = type;
            return;
        }
        type = 0;
    }
    type = effect_of(type);
    const Effect* fx = &EFFECTS[type];
    w->a = fx->first_a;
    w->b = fx->first_b;
    int st = fx->stock;
    for (int i = 0; i < WORDS; ++i) w->words[i] = st >= 0 ? (u32)STOCK_DEFAULT[st][i] << 16 : 0;
    w->type = type;
}

// A unit's effect's words from a tape, held to what its page can set: words 0 to 3 through the unit's own knob function
// with no turn (as a knob of its page moves them), words 4 to 7 (no knob of the page moves them) its first values. A
// word out of range (a tape edited by hand, or damaged) made the unit's delay stop the unit as play started (emulator,
// 2026-12-05: "bad DssdSize", in version 11 too).
typedef u32 (*KnobMoveFn)(u32 delta, u32 row, u32* word);
static void load_words(int p, const int* kept) {
    int st = EFFECTS[want[p].type].stock;
    int moved = 0;
    for (int i = 0; i < WORDS; ++i) {
        u32 x = i < KNOBS ? (u32)kept[i] << 16 : (u32)STOCK_DEFAULT[st][i] << 16;
        if (i < KNOBS) ((KnobMoveFn)0x8d511d24u)(0u, 0x840afe60u + (u32)st * 48u + (u32)i * 6u, &x);
        if (x != (u32)kept[i] << 16) moved = 1;
        want[p].words[i] = x;
    }
    if (moved)
        op1f_log(2, LOG_FILE, 6, "insert: track %d slot %c: the tape's words %d %d %d %d %d %d %d %d held to %d %d %d %d %d %d %d %d", (p >> 1) + 1, 'A' + (p & 1),
                 kept[0], kept[1], kept[2], kept[3], kept[4], kept[5], kept[6], kept[7],
                 (int)(want[p].words[0] >> 16), (int)(want[p].words[1] >> 16), (int)(want[p].words[2] >> 16), (int)(want[p].words[3] >> 16),
                 (int)(want[p].words[4] >> 16), (int)(want[p].words[5] >> 16), (int)(want[p].words[6] >> 16), (int)(want[p].words[7] >> 16));
}

static void all_off() {
    for (int p = 0; p < PLACES; ++p) { set_effect(p, 0); want[p].amount = AMOUNT_MOST; want[p].bypass = 0; }
    for (int t = 0; t < TRACKS; ++t) { chain[t].amount = AMOUNT_MOST; chain[t].on = 1; }
}

// The kept texts of a tape: {"p<place>": an object, ...}. Each member whose value is an object of at most
// OP1F_HOSTED_KEPT_MOST bytes goes to its place's text; anything else is passed over.
static char kept_all[PLACES * (OP1F_HOSTED_KEPT_MOST + 8) + 8];

static const char* json_end(const char* c) {           // past one JSON value at c (an object, a list, a text or a word)
    int depth = 0, in_text = 0;
    for (; *c; ++c) {
        char ch = *c;
        if (in_text) { if (ch == '\\' && c[1]) ++c; else if (ch == '"') { in_text = 0; if (!depth) return c + 1; } continue; }
        if (ch == '"') { in_text = 1; continue; }
        if (ch == '{' || ch == '[') ++depth;
        else if (ch == '}' || ch == ']') { if (--depth <= 0) return c + 1; }
        else if (!depth && (ch == ',' || ch == ' ')) return c;
    }
    return c;
}

static void read_kept_texts(const char* c) {
    while (*c && *c != '{') ++c;
    if (!*c) return;
    ++c;
    for (;;) {
        while (*c == ' ' || *c == ',' || *c == '\n') ++c;
        if (*c != '"') return;
        ++c;
        int place = -1;
        if (*c == 'p') {
            place = 0;
            const char* d = c + 1;
            if (*d < '0' || *d > '9') place = -1;
            for (; *d >= '0' && *d <= '9'; ++d) place = place * 10 + (*d - '0');
            if (*d != '"') place = -1;
        }
        while (*c && *c != '"') ++c;
        if (!*c) return;
        ++c;
        while (*c == ' ' || *c == ':') ++c;
        const char* e = json_end(c);
        int n = (int)(e - c);
        if (place >= 0 && place < PLACES && *c == '{' && n <= (int)OP1F_HOSTED_KEPT_MOST) {
            for (int i = 0; i < n; ++i) kept_text[place][i] = c[i];
            kept_text[place][n] = 0;
        }
        if (!*e || e == c) return;
        c = e;
    }
}

static void tape_load() {
    u32 told = load_told;
    if (!told) return;
    int got = op1f_value_get(&op1f_card_insert, OP1F_KEEP_TAPE, 0, KEPT, text, sizeof text);
    if (got == OP1F_NOT_NOW) return;                    // asked again at the next frame
    if (load_told == told) load_told = 0;
    int* v = numbers;
    int n = got >= 0 ? read_numbers(text, v, KEPT_WORDS) : -1;
    all_off();
    have_tape = got >= 0 || got == OP1F_NO_FILE;
    dirty = 0;
    if (n == KEPT_V1_WORDS && v[0] == 1)
        for (int t = 0; t < STOCK_TRACKS; ++t) {
            const int* w = v + 1 + 4 * t;
            int p = t * SLOTS;
            set_effect(p, w[0] < (int)EFFECT_COUNT ? w[0] : 0);         // an effect of a later version: off
            want[p].a = held_to(w[1], EFFECTS[want[p].type].most_a);
            want[p].b = held_to(w[2], EFFECTS[want[p].type].most_b);
            want[p].amount = held_to(w[3], AMOUNT_MOST);
        }
    int tracks = n == KEPT_WORDS && v[0] == KEPT_VERSION ? TRACKS : n == KEPT_V2_WORDS && v[0] == 2 ? STOCK_TRACKS : 0;
    if (tracks) {
        for (int t = 0; t < tracks; ++t) {
            chain[t].amount = held_to(v[1 + 2 * t], AMOUNT_MOST);
            chain[t].on = v[2 + 2 * t] != 0;
        }
        for (int p = 0; p < tracks * SLOTS; ++p) {
            const int* w = v + 1 + 2 * tracks + KEPT_PLACE * p;
            if (is_pack(w[0])) {                        // a pack's effect: by number while its name matches, else by name
                u32 sum = (u32)w[5 + NAME_WORD];
                const Op1fRackEntry* e = rack_entry((unsigned)(w[0] - PACK0));
                int type = 0;
                if (pack_usable(e) && name_sum(e->effect->head.name) == sum) type = w[0];
                else {
                    unsigned count = 0;
                    const Op1fRackEntry* f = rack_list(&count);
                    for (unsigned i = 0; f && i < count; ++i, f = (const Op1fRackEntry*)((const char*)f + f->bytes))
                        if (pack_usable(f) && name_sum(f->effect->head.name) == sum) { type = PACK0 + (int)f->id; break; }
                }
                set_effect(p, type);
                if (type) {
                    const Op1fEffect* fe = rack_entry((unsigned)(type - PACK0))->effect;
                    for (unsigned i = 0; i < fe->count; ++i) {
                        int span = fe->params[i].high - fe->params[i].low;
                        want[p].words[i] = (u32)held_to(w[5 + i], span) << 16;
                    }
                }
                want[p].amount = held_to(w[3], AMOUNT_MOST);
                want[p].bypass = w[4] != 0;
                continue;
            }
            set_effect(p, w[0] < (int)EFFECT_COUNT ? w[0] : 0);
            want[p].a = held_to(w[1], EFFECTS[want[p].type].most_a);
            want[p].b = held_to(w[2], EFFECTS[want[p].type].most_b);
            want[p].amount = held_to(w[3], AMOUNT_MOST);
            want[p].bypass = w[4] != 0;
            if (EFFECTS[want[p].type].stock >= 0) load_words(p, w + 5);
        }
    }
    for (int p = 0; p < PLACES; ++p) shed[p] = 0;      // another tape: the valve opens
    tripped = 0;
    for (int p = 0; p < PLACES; ++p) placed_key[p] = 0;   // every instance is handed its text again (set_effect cleared them)
    int kg = op1f_value_get(&op1f_card_insert, OP1F_KEEP_TAPE, 0, KEPT_TEXTS, kept_all, sizeof kept_all);
    if (kg > 0) read_kept_texts(kept_all);
    int texts = 0;
    for (int p = 0; p < PLACES; ++p) {
        if (kept_text[p][0] && !is_pack(want[p].type)) kept_text[p][0] = 0;   // a text with no pack's effect under it
        texts += kept_text[p][0] != 0;
    }
    if (kg > 0 || texts) op1f_log(3, LOG_FILE, 37, "insert: the tape's kept texts (answer %d): %d places", kg, texts);
    op1f_log(3, LOG_FILE, 2, "insert: a tape's chains (answer %d, %d numbers, version %d): A/B %d/%d %d/%d %d/%d %d/%d, 5-8 %d/%d %d/%d %d/%d %d/%d", got, n, n > 0 ? v[0] : -1,
             want[0].type, want[1].type, want[2].type, want[3].type, want[4].type, want[5].type, want[6].type, want[7].type,
             want[8].type, want[9].type, want[10].type, want[11].type, want[12].type, want[13].type, want[14].type, want[15].type);
}

static void tape_keep(u32 ms) {
    if (!dirty || !have_tape || load_told || ms - dirty_ms < (u32)SAVE_MS) return;
    char* p = text;
    *p++ = '[';
    p = put_number(p, KEPT_VERSION);
    for (int t = 0; t < TRACKS; ++t) {
        *p++ = ','; p = put_number(p, (u32)chain[t].amount);
        *p++ = ','; p = put_number(p, chain[t].on ? 1u : 0u);
    }
    for (int q = 0; q < PLACES; ++q) {
        const Want* w = &want[q];
        *p++ = ','; p = put_number(p, (u32)w->type);
        *p++ = ','; p = put_number(p, (u32)w->a);
        *p++ = ','; p = put_number(p, (u32)w->b);
        *p++ = ','; p = put_number(p, (u32)w->amount);
        *p++ = ','; p = put_number(p, w->bypass ? 1u : 0u);
        for (int i = 0; i < WORDS; ++i) { *p++ = ','; p = put_number(p, w->words[i] >> 16); }
    }
    *p++ = ']';
    *p = 0;
    {   // the kept texts first: a NOT_NOW leaves both for the next frame
        char* k = kept_all;
        *k++ = '{';
        for (int q = 0; q < PLACES; ++q) {
            if (!kept_text[q][0] || !is_pack(want[q].type)) continue;
            if (k[-1] != '{') *k++ = ',';
            *k++ = '"'; *k++ = 'p'; k = put_number(k, (u32)q); *k++ = '"'; *k++ = ':';
            for (const char* t = kept_text[q]; *t; ++t) *k++ = *t;
        }
        *k++ = '}';
        *k = 0;
        int ka = op1f_value_set(&op1f_card_insert, OP1F_KEEP_TAPE, 0, KEPT_TEXTS, kept_all);
        if (ka == OP1F_NOT_NOW) return;
        if (ka != 0) op1f_log(2, LOG_FILE, 38, "insert: the kept texts could not be kept with the tape (answer %d): %s", ka, kept_all);
    }
    int answer = op1f_value_set(&op1f_card_insert, OP1F_KEEP_TAPE, 0, KEPT, text);
    if (answer == OP1F_NOT_NOW) return;
    dirty = 0;
    if (answer != 0) op1f_log(2, LOG_FILE, 3, "insert: the chains could not be kept with the tape (answer %d)", answer);
    else op1f_log(3, LOG_FILE, 4, "insert: the chains handed to the base for the tape (%d bytes)", (int)(p - text));
}

static void changed(u32 ms) { dirty = 1; dirty_ms = ms; }

// ---------------------------------------------------------------- the pages insert draws

static const unsigned BLUE = OP1F_COLOUR(0x3c, 0x60, 0x87), OCHRE = OP1F_COLOUR(0x8a, 0x65, 0x3c), GREY = OP1F_COLOUR(0xa2, 0xa4, 0xa6);
static const unsigned RED = OP1F_COLOUR(0xe5, 0x28, 0x17), LIGHT = OP1F_COLOUR(0xcd, 0xd0, 0xc2), DARK = OP1F_COLOUR(0x37, 0x3d, 0x42);
static const unsigned FAINT = OP1F_COLOUR(0x1e, 0x22, 0x26);
static const int COLUMN[KNOBS] = { 60, 180, 300, 420 };
enum { MARK_X = 44, MARK_Y = 8 };
enum { VIEW_CHAIN = 0, VIEW_OWN = 1 };                  // insert's page: the chain, or a place's page for insert's own effect

static int view, view_place;                            // VIEW_OWN: which place
// The list (the owner, 2026-12-05: press and turn was only comfortable for about 3/4 of a turn): a press and turn of
// blue or ochre opens it and it stays open after the knob is let go; turns of that knob, held or not, move one effect a
// detent over the effects that can be picked now (those over the budget or with no rack place are drawn greyed and
// passed over); a click of that knob picks, help or a click of another knob closes it with nothing changed, as does
// another track.
static int list_knob = -1, list_at, list_rest, list_moved, list_track = -1;
static int held[KNOBS], held_shift[KNOBS];

static int width_of(const char* s, int scale) { int n = 0; while (s[n]) ++n; return n ? (6 * n - 1) * scale : 0; }

static void words(void* canvas, int middle, int y, const char* s, unsigned colour, int scale) {
    op1f_paint_text(canvas, middle - (width_of(s, scale) >> 1), y, s, colour, scale);
}

static void frame_box(void* canvas, int x, int y, int w, int h, unsigned colour) {
    op1f_paint_box(canvas, x, y, w, 2, colour);
    op1f_paint_box(canvas, x, y + h - 2, w, 2, colour);
    op1f_paint_box(canvas, x, y, 2, h, colour);
    op1f_paint_box(canvas, x + w - 2, y, 2, h, colour);
}

static void bar_at(void* canvas, int x, int y, int wide, int value, int most_, unsigned colour) {
    int fill = 0;
    op1f_paint_box(canvas, x, y, wide, 6, DARK);
    for (int acc = value * wide; most_ > 0 && acc >= most_; acc -= most_) ++fill;     // value x wide / most, with no division
    if (fill > 0) op1f_paint_box(canvas, x, y, fill, 6, colour);
}

static int track_on(int t) {
    if (!chain[t].on) return 0;
    for (int s = 0; s < SLOTS; ++s) { const Want* w = &want[t * SLOTS + s]; if (w->type && !w->bypass) return 1; }
    return 0;
}

// The tracks: the selected one light, a mark where a chain plays. Four as ever; with 8 tracks eight, smaller, a gap
// between 4 and 5 (the owner agreed the mockup, 2026-12-05).
static void track_numbers(void* canvas, int track) {
    char n[2];
    int here = tracks_here();
    for (int t = 0; t < here; ++t) {
        int x = here > STOCK_TRACKS ? 14 + t * 24 + (t >= STOCK_TRACKS ? 14 : 0) : 20 + t * 34;
        n[0] = (char)('1' + t); n[1] = 0;
        words(canvas, x, here > STOCK_TRACKS ? 12 : 8, n, t == track ? LIGHT : DARK, here > STOCK_TRACKS ? 3 : 4);
        int half = here > STOCK_TRACKS ? 5 : 6;
        op1f_paint_box(canvas, x - half, 40, 2 * half, 3, !track_on(t) ? FAINT : tripped ? DARK : t == track ? RED : OCHRE);
    }
}

static void card(void* canvas, int x, int p, unsigned colour, const char* letter) {
    const Want* w = &want[p];
    int type = slot_type(w->type);
    const Effect* fx = &EFFECTS[is_pack(type) ? 0 : type];
    const char* name = name_of(type);
    int quiet = !w->type || w->bypass || over[p] || shed[p] || (is_pack(type) && !pack_slot[p]);
    frame_box(canvas, x, 54, 212, 104, quiet ? DARK : colour);
    op1f_paint_text(canvas, x + 10, 62, letter, colour, 2);
    const char* kind = !w->type ? "" : is_pack(type) ? (pack_ready[p] ? "PACK" : "PACK: NOT READY") : fx->stock >= 0 ? "UNIT" : "INSERT";
    if (w->bypass && w->type) kind = "BYPASS";
    if (is_pack(type) && !pack_slot[p] && !over[p]) kind = "NO PLACE";
    if (over[p] && w->type) kind = "OVER BUDGET";
    if (shed[p] && w->type) kind = "OVERLOAD";
    op1f_paint_text(canvas, x + 202 - width_of(kind, 1), 64, kind, GREY, 1);
    int scale = width_of(name, 3) <= 192 ? 3 : width_of(name, 2) <= 192 ? 2 : 1;
    op1f_paint_text(canvas, x + 10, 86, name, quiet ? GREY : LIGHT, scale);
    if (!w->type) return;
    char n[8];
    put_number(n, (u32)((w->amount * 100) >> 6));
    op1f_paint_text(canvas, x + 10, 124, "AMOUNT", colour, 1);
    op1f_paint_text(canvas, x + 202 - width_of(n, 1), 124, n, LIGHT, 1);
    bar_at(canvas, x + 10, 138, 192, w->amount, AMOUNT_MOST, quiet ? DARK : colour);
}

static void paint_chain(void* canvas, int track) {
    track_numbers(canvas, track);
    if (track < 0 || track >= tracks_here()) { words(canvas, 240, 100, "TRACKS 1 TO 4 ONLY", GREY, 2); return; }
    char n[8];
    const Chain* c = &chain[track];
    op1f_paint_text(canvas, 468 - width_of("CHAIN", 1), 10, "CHAIN", c->on ? RED : GREY, 1);
    if (c->on) put_number(n, (u32)((c->amount * 100) >> 6));
    else { n[0] = 'O'; n[1] = 'F'; n[2] = 'F'; n[3] = 0; }
    op1f_paint_text(canvas, 468 - width_of(n, 3), 22, n, c->on ? LIGHT : GREY, 3);
    if (tripped) words(canvas, 300, 22, "OVERLOAD: TURN A KNOB", RED, 1);   // some slot faded out by the valve
    {   // the budget: what all tracks' slots cost, in thousands of cycles a block
        char line[32], *q = line;
        const char* head = "COST ";
        while (*head) *q++ = *head++;
        int k_now = 0;
        for (int acc = cost_now(-1); acc >= 1000; acc -= 1000) ++k_now;      // thousands, with no division
        q = put_number(q, (u32)k_now);
        const char* tail = "K / 145K";
        while (*tail) *q++ = *tail++;
        *q = 0;
        op1f_paint_text(canvas, 300, 10, line, cost_now(-1) > BUDGET - 20000 ? RED : GREY, 1);
    }
    card(canvas, 12, track * SLOTS, BLUE, "A");
    card(canvas, 256, track * SLOTS + 1, OCHRE, "B");
    op1f_paint_box(canvas, 230, 104, 20, 2, GREY);      // A then B
    op1f_paint_box(canvas, 244, 100, 2, 10, GREY);
    words(canvas, COLUMN[0], 178, "A AMOUNT", BLUE, 1);
    words(canvas, COLUMN[1], 178, "B AMOUNT", OCHRE, 1);
    words(canvas, COLUMN[2], 178, "CLICK: SWAP", GREY, 1);
    words(canvas, COLUMN[3], 178, "CHAIN AMOUNT", RED, 1);
    words(canvas, 240, 198, "CLICK: ITS PAGE    SHIFT + CLICK: BYPASS    PRESS AND TURN: PICK", DARK, 1);
}

// The list over the page while blue or ochre is held and turned: eight names around the cursor.
static void paint_list(void* canvas, int track) {
    track_numbers(canvas, track);
    unsigned colour = list_knob == BLUE_K ? BLUE : OCHRE;
    op1f_paint_text(canvas, 468 - width_of("SLOT A", 1), 4, list_knob == BLUE_K ? "SLOT A" : "SLOT B", colour, 1);
    int x0 = tracks_here() > STOCK_TRACKS ? 212 : 150;  // eight track numbers end near 205: the list starts right of them (version 14 ran over 6-8's marks)
    for (int row = -3; row <= 4; ++row) {               // from 36 down: clear of the eight track numbers (version 12 drew row -4 under them)
        int i = list_at + row;
        if (i < 0 || i >= list_count) continue;
        int type = list_types[i];
        int y = 96 + row * 20;
        const Effect* fx = &EFFECTS[is_pack(type) ? 0 : type];
        int base = track * SLOTS + (list_knob == BLUE_K ? 0 : 1);
        int room_ = !is_pack(type) || type == want[base].type || pack_room(base);
        int can = offered(type) && fits(base, type) && room_;
        unsigned c = !can ? DARK : row == 0 ? LIGHT : GREY;
        if (row == 0) op1f_paint_box(canvas, x0, y - 4, 180, 20, colour);
        op1f_paint_text(canvas, x0 + 10, y, name_of(type), c, 2);
        const char* group = !type ? "" : !offered(type) ? "NOT HERE" : !fits(base, type) ? "OVER BUDGET" : !room_ ? "NO PLACE" : is_pack(type) ? "PACK" : fx->stock >= 0 ? "UNIT" : "INSERT";
        op1f_paint_text(canvas, x0 + 190, y + 4, group, DARK, 1);
    }
    words(canvas, 240, 198, "CLICK: PICK   HELP: BACK", GREY, 1);
}

// A place's page for insert's own effect: blue and ochre its two values.
static void paint_pack(void* canvas, int p) {
    const Want* w = &want[p];
    const Op1fRackEntry* en = rack_entry((unsigned)(w->type - PACK0));
    const char* name = name_of(w->type);
    op1f_paint_text(canvas, 468 - width_of(name, 3), 10, name, LIGHT, 3);
    op1f_paint_text(canvas, 468 - width_of("SLOT A", 1), 40, (p & 1) ? "SLOT B" : "SLOT A", (p & 1) ? OCHRE : BLUE, 1);
    if (!pack_usable(en)) { words(canvas, 240, 100, "NOT ON THIS UNIT", GREY, 2); return; }
    static const unsigned* const KNOB_COLOUR[KNOBS] = { &BLUE, &OCHRE, &GREY, &RED };
    char n[8];
    for (unsigned i = 0; i < en->effect->count && i < (unsigned)KNOBS; ++i) {
        const Op1fParam* pa = &en->effect->params[i];
        int v = pa->low + (int)(w->words[i] >> 16);
        if (v < 0) { n[0] = '-'; put_number(n + 1, (u32)-v); } else put_number(n, (u32)v);
        unsigned colour = *KNOB_COLOUR[i];
        words(canvas, COLUMN[i], 100, n, colour, 3);
        char label[17];
        int j = 0;
        for (; j < 16 && pa->name[j]; ++j) { char ch = pa->name[j]; label[j] = ch >= 'a' && ch <= 'z' ? (char)(ch - 32) : ch; }
        label[j] = 0;
        words(canvas, COLUMN[i], 160, label, colour, width_of(label, 2) <= 110 ? 2 : 1);
        bar_at(canvas, COLUMN[i] - 48, 138, 96, (int)(w->words[i] >> 16), pa->high - pa->low, colour);
    }
    if (!pack_ready[p]) words(canvas, 240, 60, "NOT READY: PASSES THE SOUND", RED, 1);
}

static void paint_own(void* canvas, int track) {
    track_numbers(canvas, track);
    int p = view_place;
    if (is_pack(want[p].type)) { paint_pack(canvas, p); words(canvas, 240, 198, "HELP: BACK TO THE CHAIN", DARK, 1); return; }
    const Want* w = &want[p];
    const Effect* fx = &EFFECTS[effect_of(w->type)];
    op1f_paint_text(canvas, 468 - width_of(fx->name, 3), 10, fx->name, LIGHT, 3);
    op1f_paint_text(canvas, 468 - width_of("SLOT A", 1), 40, (p & 1) ? "SLOT B" : "SLOT A", (p & 1) ? OCHRE : BLUE, 1);
    char n[8];
    if (fx->label_a) {
        put_number(n, (u32)(fx->show_a ? fx->show_a(w->a) : w->a));
        words(canvas, COLUMN[0], 100, n, BLUE, 3);
        words(canvas, COLUMN[0], 160, fx->label_a, BLUE, 2);
        bar_at(canvas, COLUMN[0] - 48, 138, 96, w->a, fx->most_a, BLUE);
    }
    if (fx->label_b) {
        put_number(n, (u32)w->b);
        words(canvas, COLUMN[1], 100, n, OCHRE, 3);
        words(canvas, COLUMN[1], 160, fx->label_b, OCHRE, 2);
        bar_at(canvas, COLUMN[1] - 48, 138, 96, w->b, fx->most_b, OCHRE);
    }
    words(canvas, 240, 198, "HELP: BACK TO THE CHAIN", DARK, 1);
}


static u32 divided(u32 n, u32 d);

// ---------------------------------------------------------------- the pages in the unit's own look (version 16)
//
// One picture of insert's own, insert.svg, put together on the unit from its own delay.svg (tools/insert_face.py): three
// views (vc the chain, vl the list, vo a slot's page), each a group shown or hidden; every word is the unit's own font, set
// by op1f_text_set on a placeholder of the picture. A word that changes colour has a placeholder for each colour: the code
// sets one and empties the other. Only what changed is set or shown (a cache of each part's last text and shown state),
// so a frame where nothing changed calls nothing of the base. The bars and the tracks' marks are painted, and only from the
// frame after the view they belong to was shown, since a picture's change is drawn at the next frame (os/display.md).
// Without the picture (a unit whose delay.svg is not OS 1.7.3's) the page falls back to version 15's painting.

static void* face_doc;
static int face_asked, face_view = -1, face_view_drawn = -1;
enum { FACE_TEXTS = 112, FACE_NODES = 12, FACE_TEXT_MOST = 47 };
struct FaceText { const char* part; char last[FACE_TEXT_MOST + 1]; int set; };
struct FaceNode { const char* id; void* node; int on; };
static FaceText face_text[FACE_TEXTS];
static FaceNode face_node[FACE_NODES];
static int face_texts, face_nodes;

static int same_id(const char* a, const char* b) {
    if (a == b) return 1;
    for (int i = 0; i < 24; ++i) { if (a[i] != b[i]) return 0; if (!a[i]) return 1; }
    return 1;
}

static int same_text(const char* a, const char* b) {
    for (int i = 0; i < FACE_TEXT_MOST; ++i) { if (a[i] != b[i]) return 0; if (!a[i]) return 1; }
    return 1;
}

// A text set on a placeholder, only when it changed. `part` is a name of the picture, kept by pointer.
static int face_put(const char* part, const char* s, unsigned align, int width = 0) {
    FaceText* t = 0;
    for (int i = 0; i < face_texts; ++i) if (same_id(face_text[i].part, part)) { t = &face_text[i]; break; }
    if (!t) {
        if (face_texts >= FACE_TEXTS) return 0;
        t = &face_text[face_texts++];
        t->part = part; t->set = 0;
    }
    if (t->set && same_text(t->last, s)) return 1;
    if (!op1f_text_set(face_doc, part, s, width, align)) return 0;
    int i = 0;
    for (; i < FACE_TEXT_MOST && s[i]; ++i) t->last[i] = s[i];
    t->last[i] = 0;
    t->set = 1;
    return 1;
}

// One of two colour twins shows `s`, the other nothing.
static void face_twin(const char* on, const char* off, const char* s, unsigned align, int width = 0) {
    face_put(off, "", align, width);
    face_put(on, s, align, width);
}

static void face_show(const char* id, int on) {
    FaceNode* n = 0;
    for (int i = 0; i < face_nodes; ++i) if (same_id(face_node[i].id, id)) { n = &face_node[i]; break; }
    if (!n) {
        if (face_nodes >= FACE_NODES) return;
        n = &face_node[face_nodes++];
        n->id = id; n->node = op1f_node(face_doc, id); n->on = -1;
    }
    if (!n->node || n->on == on) return;
    op1f_show(n->node, on);
    n->on = on;
}

static const char* const T4L[4] = { "t4l0", "t4l1", "t4l2", "t4l3" };
static const char* const T4D[4] = { "t4d0", "t4d1", "t4d2", "t4d3" };
static const char* const T8L[8] = { "t8l0", "t8l1", "t8l2", "t8l3", "t8l4", "t8l5", "t8l6", "t8l7" };
static const char* const T8D[8] = { "t8d0", "t8d1", "t8d2", "t8d3", "t8d4", "t8d5", "t8d6", "t8d7" };
static const char* const ROW_BLUE[IF_ROWS] = { "r0", "r1", "r2", "rc", "r4", "r5", "r6", "r7" };
static const char* const ROW_DARK[IF_ROWS] = { "d0", "d1", "d2", "rc", "d4", "d5", "d6", "d7" };
static const char* const ROW_TAG[IF_ROWS] = { "g0", "g1", "g2", "g3", "g4", "g5", "g6", "g7" };
static const char* const CORNER_NAME[KNOBS] = { "on0", "on1", "on2", "on3" };
static const char* const CORNER_VALUE[KNOBS] = { "ov0", "ov1", "ov2", "ov3" };
static const unsigned CORNER_ALIGN[KNOBS] = { OP1F_LEFT, OP1F_LEFT, OP1F_RIGHT, OP1F_RIGHT };
struct CardParts { const char *frame, *frame_dark, *letter, *kind, *name, *name_grey, *small, *small_grey, *amount, *value; };
static const CardParts CARD_PARTS[SLOTS] = {
    { "fa", "fad", "la", "ka", "na", "nag", "nas", "nasg", "aa", "va" },
    { "fb", "fbd", "lb", "kb", "nb", "nbg", "nbs", "nbsg", "ab", "vb" } };

static void face_lower(char* out, const char* s, int room) {   // the unit's font shows capitals as small letters anyway
    int i = 0;
    for (; i < room - 1 && s[i]; ++i) out[i] = s[i] >= 'A' && s[i] <= 'Z' ? (char)(s[i] + 32) : s[i];
    out[i] = 0;
}

static void face_view_set(int v) {
    face_show("vc", v == 0);
    face_show("vl", v == 1);
    face_show("vo", v == 2);
    face_view = v;
}

static void face_tracks(int track) {
    int here = tracks_here();
    char n[2] = { 0, 0 };
    for (int t = 0; t < TRACKS; ++t) {
        n[0] = (char)('1' + t);
        if (t < STOCK_TRACKS) face_twin(t == track && here == STOCK_TRACKS ? T4L[t] : T4D[t], t == track && here == STOCK_TRACKS ? T4D[t] : T4L[t], here == STOCK_TRACKS ? n : "", OP1F_CENTRE);
        face_twin(t == track && here > STOCK_TRACKS ? T8L[t] : T8D[t], t == track && here > STOCK_TRACKS ? T8D[t] : T8L[t], here > STOCK_TRACKS && t < here ? n : "", OP1F_CENTRE);
    }
}

static void face_track_marks(void* canvas, int track) {
    int here = tracks_here();
    for (int t = 0; t < here; ++t) {
        int x = here > STOCK_TRACKS ? IF_MID8[t] : IF_MID4[t], half = here > STOCK_TRACKS ? 5 : 6;
        op1f_paint_box(canvas, x - half, here > STOCK_TRACKS ? IF_MARK8_Y : IF_MARK4_Y, 2 * half, 2,
                       !track_on(t) ? FAINT : tripped ? DARK : t == track ? RED : OCHRE);
    }
}

static void face_card(int s, int p) {
    const CardParts* c = &CARD_PARTS[s];
    const Want* w = &want[p];
    int type = slot_type(w->type);
    const Effect* fx = &EFFECTS[is_pack(type) ? 0 : type];
    int quiet = !w->type || w->bypass || over[p] || shed[p] || (is_pack(type) && !pack_slot[p]);
    face_show(s ? "fb" : "fa", !quiet);
    face_show(s ? "fbd" : "fad", quiet);
    face_put(c->letter, s ? "b" : "a", OP1F_LEFT);
    const char* kind = !w->type ? "" : is_pack(type) ? (pack_ready[p] ? "pack" : "pack: not ready") : fx->stock >= 0 ? "unit" : "insert";
    if (w->bypass && w->type) kind = "bypass";
    if (is_pack(type) && !pack_slot[p] && !over[p]) kind = "no place";
    if (over[p] && w->type) kind = "over budget";
    if (shed[p] && w->type) kind = "overload";
    face_put(c->kind, kind, OP1F_RIGHT);
    char name[24];
    face_lower(name, name_of(type), sizeof name);
    // the name in 25 px letters, or 15 px when that is wider than the card: measured once each time it changes
    static char measured[SLOTS][24];
    static int small[SLOTS], known[SLOTS];
    if (!known[s] || !same_text(measured[s], name)) {
        face_put(c->name, name, OP1F_LEFT);
        small[s] = op1f_text_width(face_doc, c->name) > IF_NAME_ROOM;
        int i = 0;
        for (; i < 23 && name[i]; ++i) measured[s][i] = name[i];
        measured[s][i] = 0;
        known[s] = 1;
    }
    face_put(c->name, !small[s] && !quiet ? name : "", OP1F_LEFT);
    face_put(c->name_grey, !small[s] && quiet ? name : "", OP1F_LEFT);
    face_put(c->small, small[s] && !quiet ? name : "", OP1F_LEFT, IF_NAME_ROOM);
    face_put(c->small_grey, small[s] && quiet ? name : "", OP1F_LEFT, IF_NAME_ROOM);
    char n[8] = "";
    if (w->type) put_number(n, (u32)((w->amount * 100) >> 6));
    face_put(c->amount, w->type ? "amount" : "", OP1F_LEFT);
    face_put(c->value, n, OP1F_RIGHT);
}

static void face_chain(int track) {
    face_tracks(track);
    int ok = track >= 0 && track < tracks_here();
    face_put("only", ok ? "" : "tracks 1 to 4 only", OP1F_CENTRE);
    face_put("lg60", "a amount", OP1F_CENTRE);
    face_put("lg180", "b amount", OP1F_CENTRE);
    face_put("lg300", "click: swap", OP1F_CENTRE);
    face_put("lg420", "chain", OP1F_CENTRE);
    face_put("hint", "click: its page   shift + click: bypass", OP1F_CENTRE);
    face_put("hint2", "press and turn: pick", OP1F_CENTRE);
    if (!ok) {
        face_show("fa", 0); face_show("fad", 0); face_show("fb", 0); face_show("fbd", 0);
        static const char* const OFF[] = { "la", "ka", "na", "nag", "nas", "nasg", "aa", "va", "lb", "kb", "nb", "nbg", "nbs", "nbsg", "ab", "vb",
                                           "chn", "chng", "chv", "chvg", "cost", "costr", "over" };
        for (unsigned i = 0; i < sizeof OFF / sizeof OFF[0]; ++i) face_put(OFF[i], "", OP1F_LEFT);
        return;
    }
    const Chain* c = &chain[track];
    char n[8];
    if (c->on) put_number(n, (u32)((c->amount * 100) >> 6));
    face_twin(c->on ? "chn" : "chng", c->on ? "chng" : "chn", "chain", OP1F_RIGHT);
    face_twin(c->on ? "chv" : "chvg", c->on ? "chvg" : "chv", c->on ? n : "off", OP1F_RIGHT);
    {   // the budget: what all tracks' slots cost, in thousands of cycles a block
        char line[32], *q = line;
        const char* head = "cost ";
        while (*head) *q++ = *head++;
        int k_now = 0;
        for (int acc = cost_now(-1); acc >= 1000; acc -= 1000) ++k_now;      // thousands, with no division
        q = put_number(q, (u32)k_now);
        const char* tail = "k / 145k";
        while (*tail) *q++ = *tail++;
        *q = 0;
        int hot = cost_now(-1) > BUDGET - 20000;
        face_twin(hot ? "costr" : "cost", hot ? "cost" : "costr", line, OP1F_LEFT);
    }
    face_put("over", tripped ? "overload: turn a knob" : "", OP1F_LEFT);
    face_card(0, track * SLOTS);
    face_card(1, track * SLOTS + 1);
}

static void face_chain_paint(void* canvas, int track) {
    face_track_marks(canvas, track);
    if (track < 0 || track >= tracks_here()) return;
    for (int s = 0; s < SLOTS; ++s) {
        int p = track * SLOTS + s;
        const Want* w = &want[p];
        if (!w->type) continue;
        int type = slot_type(w->type);
        int quiet = w->bypass || over[p] || shed[p] || (is_pack(type) && !pack_slot[p]);
        bar_at(canvas, IF_BAR[s][0], IF_BAR[s][1], IF_BAR[s][2], w->amount, AMOUNT_MOST, quiet ? DARK : s ? OCHRE : BLUE);
    }
}

static void face_list(int track) {
    char n[2] = { (char)('1' + (track < 0 ? 0 : track)), 0 };
    face_put("Lt", "track", OP1F_LEFT);
    face_put("Lh1", "click: pick", OP1F_LEFT);
    face_put("Lh2", "help: back", OP1F_LEFT);
    face_put("Ln", n, OP1F_LEFT);
    face_twin(list_knob == BLUE_K ? "Lsa" : "Lsb", list_knob == BLUE_K ? "Lsb" : "Lsa", list_knob == BLUE_K ? "slot a" : "slot b", OP1F_LEFT);
    int base = track * SLOTS + (list_knob == BLUE_K ? 0 : 1);
    for (int r = 0; r < IF_ROWS; ++r) {
        int i = list_at + r - IF_CUR_ROW;
        const char* name = "";
        const char* tag = "";
        int can = 1;
        char low[24];
        if (i >= 0 && i < list_count) {
            int type = list_types[i];
            int room_ = !is_pack(type) || type == want[base].type || pack_room(base);
            can = offered(type) && fits(base, type) && room_;
            face_lower(low, name_of(type), sizeof low);
            name = low;
            tag = !type || can ? "" : !offered(type) ? "not here" : !fits(base, type) ? "over budget" : "no place";
        }
        if (r == IF_CUR_ROW) face_put(ROW_BLUE[r], name, OP1F_LEFT);
        else face_twin(can ? ROW_BLUE[r] : ROW_DARK[r], can ? ROW_DARK[r] : ROW_BLUE[r], name, OP1F_LEFT);
        face_put(ROW_TAG[r], tag, OP1F_LEFT);
    }
    // the slider: the bar's share of the list is the rows' share, placed by the cursor's place in the list
    static int last_at = -1, last_count = -1;
    if (list_at != last_at || list_count != last_count) {
        last_at = list_at; last_count = list_count;
        static const char LBAR[] = "Lbar";
        face_show(LBAR, 1);
        void* bar = 0;
        for (int i = 0; i < face_nodes; ++i) if (same_id(face_node[i].id, LBAR)) bar = face_node[i].node;
        const int top0 = IF_SLIDE_TOP >> 10, span = (IF_SLIDE_BOT - IF_SLIDE_TOP) >> 10;     // pixels
        if (bar && list_count > 0) {
            int len = list_count <= IF_ROWS ? span : (int)divided((u32)(span * IF_ROWS), (u32)list_count);
            if (len < 8) len = 8;
            int top = list_count > 1 ? (int)divided((u32)((span - len) * list_at), (u32)(list_count - 1)) : 0;
            int sy = (int)divided((u32)len << 10, (u32)span);           // y' = sy y + ty, in 1024ths
            int ty = (top0 + top) * 1024 - sy * top0;
            const int m[9] = { 1024, 0, 0, 0, sy, 0, 0, ty, 1024 };
            op1f_move(bar, m);
        }
    }
}

static void face_own(int track) {
    int p = view_place;
    const Want* w = &want[p];
    char cap[24], *q = cap;
    const char* a = "track ";
    while (*a) *q++ = *a++;
    *q++ = (char)('1' + (p >> 1));
    a = (p & 1) ? " slot b" : " slot a";
    while (*a) *q++ = *a++;
    *q = 0;
    face_put("ocap", cap, OP1F_CENTRE);
    char name[24], label[17];
    const char* names[KNOBS] = { "", "", "", "" };
    const char* values[KNOBS] = { "", "", "", "" };
    char vals[KNOBS][8];
    const char* msg = "";
    if (is_pack(w->type)) {
        const Op1fRackEntry* en = rack_entry((unsigned)(w->type - PACK0));
        face_lower(name, name_of(w->type), sizeof name);
        if (!pack_usable(en)) msg = "not on this unit";
        else {
            static char labels[KNOBS][17];
            for (unsigned i = 0; i < en->effect->count && i < (unsigned)KNOBS; ++i) {
                const Op1fParam* pa = &en->effect->params[i];
                int v = pa->low + (int)(w->words[i] >> 16);
                if (v < 0) { vals[i][0] = '-'; put_number(vals[i] + 1, (u32)-v); } else put_number(vals[i], (u32)v);
                values[i] = vals[i];
                face_lower(labels[i], pa->name, 17);
                names[i] = labels[i];
            }
            if (!pack_ready[p]) msg = "not ready: passes the sound";
        }
    } else {
        const Effect* fx = &EFFECTS[effect_of(w->type)];
        face_lower(name, fx->name, sizeof name);
        if (fx->label_a) {
            face_lower(label, fx->label_a, sizeof label);
            static char la[17]; for (int i = 0; i < 17; ++i) la[i] = label[i];
            names[0] = la;
            put_number(vals[0], (u32)(fx->show_a ? fx->show_a(w->a) : w->a));
            values[0] = vals[0];
        }
        if (fx->label_b) {
            static char lb[17];
            face_lower(lb, fx->label_b, sizeof lb);
            names[1] = lb;
            put_number(vals[1], (u32)w->b);
            values[1] = vals[1];
        }
    }
    face_put("oname", name, OP1F_CENTRE);
    face_put("omsg", msg, OP1F_CENTRE);
    face_put("ohint", msg[0] ? "" : "help: back to the chain", OP1F_CENTRE);     // one bottom line: the message in the hint's place
    for (int k = 0; k < KNOBS; ++k) {
        face_put(CORNER_NAME[k], names[k], CORNER_ALIGN[k]);
        face_put(CORNER_VALUE[k], values[k], CORNER_ALIGN[k]);
    }
}

// insert's picture, made at the first ask (0: none; the base's blank page and version 15's painting then). Made with
// the chain's view set, so a page that comes up shows no other view's parts in its first frame.
static void* face_get() {
    if (!face_asked) {
        face_asked = 1;
        face_doc = op1f_picture(&op1f_card_insert, "insert.svg");
        if (face_doc) face_view_set(0);
    }
    return face_doc;
}

// The picture set for the view to show: before the page is asked for (so its first frame is whole) and every frame it shows.
static void face_update(int track) {
    int v = view == VIEW_OWN ? 2 : list_knob >= 0 ? 1 : 0;
    if (v != face_view) face_view_set(v);
    if (v == 0) face_chain(track); else if (v == 1) face_list(track); else face_own(track);
}

// The page for this frame: the picture's view, and what is painted over it from the frame after that view was shown.
static void face_frame(const Op1fFrame* now, int track) {
    face_update(track);
    if (now->canvas && face_view_drawn == face_view && face_view == 0) face_chain_paint(now->canvas, track);
    face_view_drawn = face_view;
}

// The tape screen's mark (version 15's place and boxes): 'fx' in strokes of ours beside the tracks' boxes.
static void face_mark(void* canvas, int track) {
    int on = 0, here = tracks_here();
    for (int t = 0; t < here; ++t) on |= track_on(t);
    if (!on) return;
    op1f_paint_mask(canvas, MARK_X - 2, MARK_Y - 2, IF_FX_W, IF_FX_H, IF_FX, IF_FX_W, tripped ? RED : GREY);
    for (int t = 0; t < here; ++t) {
        unsigned c = !track_on(t) ? DARK : tripped ? DARK : t == track ? RED : OCHRE;
        op1f_paint_box(canvas, MARK_X + 16 + (t & 3) * 10, MARK_Y + (t >> 2) * 9, 7, 7, c);
    }
}

// ---------------------------------------------------------------- the frame function, on the display thread

static int started, said_taps, reopen;
static u32 said, said_ms, said_total, said_timed, said_exact, said_trips;

// The list the owner picks from: off, the unit's own effects, the packs' effects (the base's list, layers left out),
// insert's own. Made again each frame: the base's list never changes, the fazer byte and fx train's words may.
static void make_list() {
    int n = 0;
    for (int i = 0; i < (int)LIST_COUNT; ++i) if (EFFECTS[LIST[i]].stock >= 0 || LIST[i] == 0) list_types[n++] = LIST[i];
    unsigned count = 0;
    const Op1fRackEntry* e = rack_list(&count);
    for (unsigned i = 0; e && i < count && n < (int)(LIST_COUNT + OP1F_EFFECTS_MOST); ++i, e = (const Op1fRackEntry*)((const char*)e + e->bytes))
        if (pack_usable(e) && e->id < (unsigned)PACK_IDS) list_types[n++] = PACK0 + (int)e->id;
    for (int i = 0; i < (int)LIST_COUNT; ++i) if (EFFECTS[LIST[i]].stock < 0 && LIST[i] != 0) list_types[n++] = LIST[i];
    list_count = n;
}
static int list_index(int type) { for (int i = 0; i < list_count; ++i) if (list_types[i] == type) return i; return 0; }
static inline int has_own_page(int type) { return type && (is_pack(type) || EFFECTS[effect_of(type)].stock < 0); }

// Opens place p's own page: the unit's for its effects, insert's for its own. Answers 0 when it has none.
static int open_place(int p) {
    int type = slot_type(want[p].type);
    if (!type) return 0;
    if (!has_own_page(type)) {
        if (!fxpage_open(p)) return 0;
        op1f_page_close(&op1f_card_insert);
        view = VIEW_CHAIN;
        return 1;
    }
    view = VIEW_OWN;
    view_place = p;
    return 1;
}

// The valve's work on the display thread: the costliest slot still playing fades out at each ask of the audio thread.
static int none_said;

static void valve_frame() {
    static u32 seen;
    u32 asked = shed_asked;
    if (asked == seen) return;
    seen = asked;
    int best = -1, most_cost = 0;
    for (int p = 0; p < PLACES; ++p) {
        if (shed[p] || !want[p].type || want[p].bypass || over[p] || !place_here(p) || !chain[p >> 1].on) continue;
        if (is_pack(want[p].type) && !pack_slot[p]) continue;
        int c = cost_of(want[p].type);
        if (c > most_cost) { most_cost = c; best = p; }
    }
    ++trips;
    if (best < 0) {                                     // said once until a slot fades or the valve opens: overloads that are not insert's last
        if (!none_said) op1f_log(2, LOG_FILE, 7, "insert valve: the blocks come late, and no slot of insert's is left playing");
        none_said = 1;
        return;
    }
    none_said = 0;
    shed[best] = 1;
    tripped = 1;
    op1f_log(2, LOG_FILE, 7, "insert valve: the blocks come late: track %d slot %c %s faded out (%d cycles; insert most of late %u)", (best >> 1) + 1, 'A' + (best & 1),
             name_of(want[best].type), most_cost, recent_most);
}

static void valve_open(u32 ms) {
    (void)ms;
    none_said = 0;
    if (!tripped) return;
    int n = 0;
    for (int p = 0; p < PLACES; ++p) { n += shed[p] != 0; shed[p] = 0; }
    tripped = 0;
    op1f_log(3, LOG_FILE, 8, "insert valve: open again, %d slot(s) back", n);
}

static int pickable(int p, int type) {
    if (!type || type == want[p].type) return 1;
    return offered(type) && fits(p, type) && (!is_pack(type) || pack_room(p));
}

static void list_move(int p, int detents) {
    for (; detents > 0; --detents) {
        int i = list_at + 1;
        while (i < list_count && !pickable(p, list_types[i])) ++i;
        if (i < list_count) list_at = i; else break;
    }
    for (; detents < 0; ++detents) {
        int i = list_at - 1;
        while (i >= 0 && !pickable(p, list_types[i])) --i;
        if (i >= 0) list_at = i; else break;
    }
}

static void list_pick(int base, int k, int track, u32 ms) {
    int type = list_types[list_at];
    Want* w = &want[base + k];
    list_knob = -1;
    if (type == w->type) return;
    if (offered(type) && is_pack(type) && !pack_room(base + k))
        op1f_log(3, LOG_FILE, 27, "insert packs: %s refused for track %d slot %c: the base's %d rack places are taken", name_of(type), track + 1, 'A' + k, (int)OP1F_RACK_PLACES);
    else if (offered(type) && !fits(base + k, type))
        op1f_log(3, LOG_FILE, 27, "insert budget: %s refused for track %d slot %c (%d + %d over %d)", name_of(type), track + 1, 'A' + k, cost_now(base + k), cost_of(type), (int)BUDGET);
    else if (offered(type) || !type) {
        set_effect(base + k, type);
        w->bypass = 0;
        changed(ms);
        op1f_log(3, LOG_FILE, 10, "insert: track %d slot %c now %s", track + 1, 'A' + k, name_of(type));
    }
}

// One knob event of insert's page, in order.
static void knob_event(const KnobEvent* e, int track, u32 ms) {
    if (track < 0 || track >= tracks_here()) return;
    valve_open(ms);                                     // a knob opens the valve again
    int base = track * SLOTS;
    if (e->what == (u32)OP1F_TURN && e->key < (u32)KNOBS) {
        int k = (int)e->key, steps = e->turn / STEP;
        if (!steps) steps = e->turn > 0 ? 1 : e->turn < 0 ? -1 : 0;
        if (view == VIEW_OWN && is_pack(want[view_place].type)) {     // a pack's effect: the four knobs its values
            Want* w = &want[view_place];
            const Op1fRackEntry* en = rack_entry((unsigned)(w->type - PACK0));
            if (!pack_usable(en) || k >= (int)en->effect->count) return;
            const Op1fParam* pa = &en->effect->params[k];
            int span = pa->high - pa->low, step = span >> 6;
            if (step < 1 || e->shift) step = 1;
            int v = (int)(w->words[k] >> 16) + steps * step;
            w->words[k] = (u32)held_to(v, span) << 16;
            changed(ms);
            return;
        }
        if (view == VIEW_OWN) {
            Want* w = &want[view_place];
            const Effect* fx = &EFFECTS[effect_of(w->type)];
            if (k == BLUE_K && fx->label_a) w->a = held_to(w->a + steps, fx->most_a);
            if (k == OCHRE_K && fx->label_b) w->b = held_to(w->b + steps, fx->most_b);
            changed(ms);
            return;
        }
        if (list_knob >= 0 && view == VIEW_CHAIN) {    // the list is open: its knob moves it, the others do nothing
            if (k != list_knob) return;
            list_rest += steps;
            int d = 0;
            while (list_rest >= LIST_DETENTS) { list_rest -= LIST_DETENTS; ++d; }
            while (list_rest <= -LIST_DETENTS) { list_rest += LIST_DETENTS; --d; }
            list_move(base + k, d);
            list_moved = 1;
            return;
        }
        if (held[k] && view == VIEW_CHAIN) {            // press and turn opens the list (blue, ochre); shift + press + turn: free
            if (held_shift[k] || (k != BLUE_K && k != OCHRE_K)) return;
            list_knob = k; list_track = track; list_at = list_index(slot_type(want[base + k].type)); list_rest = 0;
            list_move(base + k, steps > 0 ? 1 : -1);
            list_moved = 1;
            return;
        }
        int by = e->shift ? steps : steps * AMOUNT_COARSE;
        if (k == BLUE_K || k == OCHRE_K) { Want* w = &want[base + k]; if (w->type) { w->amount = held_to(w->amount + by, AMOUNT_MOST); changed(ms); } }
        if (k == RED_K) { chain[track].amount = held_to(chain[track].amount + by, AMOUNT_MOST); changed(ms); }
        return;
    }
    if (e->key >= (u32)PRESS0 && e->key < (u32)(PRESS0 + KNOBS)) {
        int k = (int)e->key - PRESS0;
        if (e->what == (u32)OP1F_DOWN || e->what == (u32)OP1F_DOWN_SHIFT) {
            held[k] = 1;
            held_shift[k] = e->what == (u32)OP1F_DOWN_SHIFT || e->shift;
            list_moved = 0;
        } else if (e->what == (u32)OP1F_UP) {
            held[k] = 0;                                // let go: the list stays open
        }
        return;
    }
    if (e->key >= (u32)CLICK0 && e->key < (u32)(CLICK0 + KNOBS) && (e->what == (u32)OP1F_DOWN || e->what == (u32)OP1F_DOWN_SHIFT)) {
        int k = (int)e->key - CLICK0;
        int shifted = e->what == (u32)OP1F_DOWN_SHIFT || e->shift;
        if (view == VIEW_OWN) return;
        if (list_knob >= 0) {                           // the list open: its knob's click picks, another's closes it
            if (k == list_knob && !shifted) list_pick(base, k, track, ms);
            else list_knob = -1;
            return;
        }
        if (k == BLUE_K || k == OCHRE_K) {
            Want* w = &want[base + k];
            if (!shifted) { open_place(base + k); return; }      // the owner, 2026-12-04: a click opens, shift + click bypasses
            if (w->type) {
                w->bypass = !w->bypass;
                changed(ms);
                op1f_log(3, LOG_FILE, 12, "insert: track %d slot %c %s", track + 1, 'A' + k, w->bypass ? "bypassed" : "back in");
            }
        } else if (k == GREY_K) {
            if (shifted) return;
            int ta = want[base].type, aa = want[base].a, ba = want[base].b, ma = want[base].amount, ya = want[base].bypass;
            u32 wa[WORDS];                              // A and B change places, words and all
            for (int i = 0; i < WORDS; ++i) wa[i] = want[base].words[i];
            Want* A = &want[base];
            Want* B = &want[base + 1];
            A->type = B->type; A->a = B->a; A->b = B->b; A->amount = B->amount; A->bypass = B->bypass;
            for (int i = 0; i < WORDS; ++i) A->words[i] = B->words[i];
            B->type = ta; B->a = aa; B->b = ba; B->amount = ma; B->bypass = ya;
            for (int i = 0; i < WORDS; ++i) B->words[i] = wa[i];
            int ka = pack_slot[base];                   // a pack's instance goes with its effect, and its kept text
            pack_slot[base] = pack_slot[base + 1];
            pack_slot[base + 1] = ka;
            int pk = placed_key[base]; placed_key[base] = placed_key[base + 1]; placed_key[base + 1] = pk;
            char kt[sizeof kept_text[0]];
            for (unsigned i = 0; i < sizeof kt; ++i) { kt[i] = kept_text[base][i]; kept_text[base][i] = kept_text[base + 1][i]; kept_text[base + 1][i] = kt[i]; }
            for (int s = 0; s < SLOTS; ++s)              // an instance of the same type stays: it takes the words it now has
                if (stock[base + s].type >= 0 && stock[base + s].type == stock_of(want[base + s].type))
                    for (int i = 0; i < WORDS; ++i) stock[base + s].words[i] = want[base + s].words[i];
            changed(ms);
            op1f_log(3, LOG_FILE, 11, "insert: track %d slots swapped: A %s, B %s", track + 1, name_of(A->type), name_of(B->type));
        } else if (k == RED_K) {
            if (shifted) {
                want[base].amount = want[base + 1].amount = AMOUNT_MOST;
                chain[track].amount = AMOUNT_MOST;
            } else {
                chain[track].on = !chain[track].on;
            }
            op1f_log(3, LOG_FILE, 13, "insert: track %d chain %s, amounts %d/%d, chain %d", track + 1, chain[track].on ? "on" : "off", want[base].amount, want[base + 1].amount, chain[track].amount);
            changed(ms);
        }
    }
}

static void say(u32 ms) {
    u32 count = blocks, shut = trips;
    if (shut == said_trips && taps == said_taps && (ms - said_ms < (u32)PERIOD_MS || count == said)) return;
    said_ms = ms;
    {   // the blocks' gaps, a short line (the long one is cut in the unit's log)
        static u32 had[5];
        u32 g[5];
        for (int i = 0; i < 5; ++i) { u32 v = gaps_over[i]; g[i] = v - had[i]; had[i] = v; }
        i32 lm = late_most;
        late_most = 0;
        op1f_log(3, LOG_FILE, 9, "insert gaps: 590K %u 610K %u 640K %u 700K %u 800K %u widest %u net late most %d", g[0], g[1], g[2], g[3], g[4], worst_gap, (int)lm);
    }
    said_trips = shut;
    said_taps = taps;
    u32 m = most, all = total, n = timed, e = exact;    // only the audio thread writes these: the line says what was added
    clear = 1;
    op1f_log(3, LOG_FILE, 1, "insert: A/B %d/%d %d/%d %d/%d %d/%d, amounts %d/%d %d/%d %d/%d %d/%d, bypass %d%d %d%d %d%d %d%d, chains %d/%d %d/%d %d/%d %d/%d, valve %s, closed %u times; %d taps; hook %u, %u since; %u blocks worked, %u the long way, %u cycles at most, %u in all; widest gap %u; packs ran %u, refused %u",
             want[0].type, want[1].type, want[2].type, want[3].type, want[4].type, want[5].type, want[6].type, want[7].type,
             want[0].amount, want[1].amount, want[2].amount, want[3].amount, want[4].amount, want[5].amount, want[6].amount, want[7].amount,
             want[0].bypass, want[1].bypass, want[2].bypass, want[3].bypass, want[4].bypass, want[5].bypass, want[6].bypass, want[7].bypass,
             chain[0].amount, chain[0].on, chain[1].amount, chain[1].on, chain[2].amount, chain[2].on, chain[3].amount, chain[3].on,
             tripped ? "closed" : "open", shut, said_taps, count, count - said, n - said_timed, e - said_exact, m, all - said_total, worst_gap, pack_runs, pack_refused);
    if (tracks_here() > STOCK_TRACKS)
        op1f_log(3, LOG_FILE, 5, "insert: tracks 5-8 A/B %d/%d %d/%d %d/%d %d/%d, amounts %d/%d %d/%d %d/%d %d/%d, bypass %d%d %d%d %d%d %d%d, chains %d/%d %d/%d %d/%d %d/%d; 8 tracks' block %u",
                 want[8].type, want[9].type, want[10].type, want[11].type, want[12].type, want[13].type, want[14].type, want[15].type,
                 want[8].amount, want[9].amount, want[10].amount, want[11].amount, want[12].amount, want[13].amount, want[14].amount, want[15].amount,
                 want[8].bypass, want[9].bypass, want[10].bypass, want[11].bypass, want[12].bypass, want[13].bypass, want[14].bypass, want[15].bypass,
                 chain[4].amount, chain[4].on, chain[5].amount, chain[5].on, chain[6].amount, chain[6].on, chain[7].amount, chain[7].on, op1f_ext_share_blocks);
    said_total = all;
    said_timed = n;
    said_exact = e;
    said = count;
    worst_gap = 0;
}

// ---------------------------------------------------------------- a pack's effect's own page (base 57)
//
// Base 57's op1f_rack_page_show puts the page of the instance at a rack place over insert's page, in any mode, with the
// four knobs routed to the effect's pack, for an effect that declares wagons (else OP1F_NOT_HERE: insert draws its four
// values itself). Called once a frame while a slot's page shows a pack's effect; it ends at a frame without the call
// (help: insert's page takes the tap and goes back to the chain). Both names are weak: a base before 57 offers neither,
// and insert keeps its own page. The words in and out are the unit's knob words of the effect it stands on; insert
// keeps values as (value - low) << 16, so they are carried each way as the base carries them (value_of / word_of in
// open-field's build_r6d_effects.cpp, with the knob rows of the unit's effect at STOCK_KNOB_ROWS).
extern "C" int op1f_rack_page_show(const Op1fCard* card, unsigned which, int* words) __attribute__((weak));
extern "C" const unsigned op1f_hosted_2 __attribute__((weak));
enum { STOCK_TYPES = 11 };

static u32 divided(u32 n, u32 d) {                      // no division on the core: the base's own way
    u32 q = 0, r = 0;
    for (int bit = 31; bit >= 0; --bit) {
        r = (r << 1) | ((n >> bit) & 1u);
        if (r >= d) { r -= d; q |= 1u << bit; }
    }
    return q;
}
static void ratio(u32 to, u32 from, u32* q, u32* f) {
    *q = divided(to, from);
    u32 rest = to - *q * from;
    *f = divided((rest << 16) + from - 1u, from);
}

// The knob row of value i of a pack's effect: answers 0 when its value has no span there (the base holds it fixed).
static int knob_row(const Op1fRackEntry* en, unsigned i, int* lo, int* hi) {
    if (en->rides >= (unsigned)STOCK_TYPES || i >= 4u) return 0;
    u32 row = STOCK_KNOB_ROWS + 48u * en->rides + 6u * i;
    *lo = (int)*(volatile short*)row;
    *hi = (int)*(volatile unsigned short*)(row + 2u);
    return *hi > *lo;
}

// A value (in the effect's numbers) as the knob's word, and back: as the base maps them.
static int word_of_value(const Op1fRackEntry* en, unsigned i, int value) {
    const Op1fParam* pa = &en->effect->params[i];
    int lo = 0, hi = 0;
    if (value < pa->low) value = pa->low;
    if (value > pa->high) value = pa->high;
    if (!knob_row(en, i, &lo, &hi)) return (int)((u32)lo << 16);
    u32 q, f;
    ratio((u32)(hi - lo), (u32)(pa->high - pa->low), &q, &f);
    u32 d = (u32)(value - pa->low);
    int v = lo + (int)(d * q + ((d * f) >> 16));
    if (v > hi) v = hi;
    return (int)((u32)v << 16);
}
static int value_of_word(const Op1fRackEntry* en, unsigned i, u32 word) {
    const Op1fParam* pa = &en->effect->params[i];
    int lo = 0, hi = 0;
    if (!knob_row(en, i, &lo, &hi)) return -1;          // fixed: the caller keeps the value it has
    int v = lo < 0 ? ((int)word >> 16) : (int)(word >> 16);
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    u32 q, f;
    ratio((u32)(pa->high - pa->low), (u32)(hi - lo), &q, &f);
    u32 d = (u32)(v - lo);
    int out = pa->low + (int)(d * q + ((d * f) >> 16));
    return out > pa->high ? pa->high : out;
}

static int hosted_up;                                   // the effect's own page is on the screen (insert's knobs do not come)
static int hosted_place = -1;                           // the place whose effect's page was asked last frame
static int hosted_said;

// Once a frame from the frame function: the effect's own page for place p while its slot's page is wanted, or -1.
static void hosted_page(int p, u32 ms) {
    if (p < 0 || !op1f_rack_page_show || !&op1f_hosted_2 || !is_pack(want[p].type) || !pack_slot[p] || !pack_ready[p]) {
        hosted_said = 1;
        if (hosted_place >= 0) op1f_log(3, LOG_FILE, 34, "insert hosted: the page of track %d slot %c ends", (hosted_place >> 1) + 1, 'A' + (hosted_place & 1));
        hosted_up = 0; hosted_place = -1;
        return;
    }
    const Op1fRackEntry* en = rack_entry((unsigned)(want[p].type - PACK0));
    if (!pack_usable(en)) { hosted_up = 0; hosted_place = -1; return; }
    int words[4];
    unsigned count = en->effect->count < 4u ? en->effect->count : 4u;
    for (unsigned i = 0; i < 4u; ++i)
        words[i] = i < count ? word_of_value(en, i, en->effect->params[i].low + (int)(want[p].words[i] >> 16)) : 0;
    int answer = op1f_rack_page_show(&op1f_card_insert, (unsigned)(pack_slot[p] - 1), words);
    if (answer >= 0) {
        for (unsigned i = 0; i < count; ++i) {
            if (!(answer & (1 << i))) continue;
            int v = value_of_word(en, i, (u32)words[i]);
            if (v < 0) continue;
            want[p].words[i] = (u32)(v - en->effect->params[i].low) << 16;
            changed(ms);
        }
    }
    int up = answer >= 0 && (answer & OP1F_HOSTED_PAGE_UP);
    static int last_p = -1;
    int state = answer < 0 ? answer : (answer & (OP1F_HOSTED_PAGE_UP | OP1F_HOSTED_PAGE_READY));   // words changed: not logged
    if (p != last_p || state != hosted_said) {
        last_p = p;
        op1f_log(3, LOG_FILE, 33, "insert hosted: track %d slot %c %s (rack place %d): page_show answers %d", (p >> 1) + 1, 'A' + (p & 1),
                 en->effect->head.name, pack_slot[p] - 1, answer);
        hosted_said = state;
    }
    hosted_place = answer >= 0 ? p : -1;
    hosted_up = up;
}

extern "C" void insert_frame(const Op1fFrame* now) {
    if (now->bytes < 40u) return;
    if (!started) { started = 1; all_off(); }
    // A short press opens the chain page. While the help key's overlay goes, the mode is the overlay's, and the base
    // drops an open whose mode changes before its next frame: so it is asked again every OPEN_MS until the page is up.
    // A tap over insert's page goes from a place's page back to the chain, and closes the chain page.
    static int seen_taps, seen_reopen, wish;
    static u32 wish_ms, asked_ms;
    int t_now = taps, r_now = reopen;
    if (t_now != seen_taps || r_now != seen_reopen) {
        int by_tap = t_now != seen_taps;
        seen_taps = t_now;
        seen_reopen = r_now;
        if (by_tap && now->page == &op1f_card_insert) {
            if (list_knob >= 0) list_knob = -1;         // help over the list: back to the chain, nothing changed
            else if (view == VIEW_OWN) view = VIEW_CHAIN;
            else op1f_page_close(&op1f_card_insert);
        } else if (now->page != &op1f_card_insert) {
            if (by_tap) view = VIEW_CHAIN;              // a reopen by the frame function keeps the view it set
            wish = 1; wish_ms = now->ms; asked_ms = now->ms;
        }
    }
    if (wish && (now->page == &op1f_card_insert || now->ms - wish_ms > (u32)OPEN_MOST_MS)) wish = 0;
    if (wish && now->mode == (u32)MODE_TAPE && now->ms - asked_ms >= (u32)OPEN_MS) {
        asked_ms = now->ms;
        if (face_get()) face_update(SELECTED_TRACK);    // the view set before the page comes up
        op1f_page_show(&op1f_card_insert, face_get(), 0);   // insert's picture; without one the base's blank page, painted each frame
    }
    if (now->page != &op1f_card_insert) {               // the page is away: nothing is held, no list
        for (int k = 0; k < KNOBS; ++k) held[k] = 0;
        list_knob = -1;
    }
    tape_load();
    budget_frame();
    valve_frame();
    pack_places_frame();
    stock_frame();
    make_list();
    {   // the packs' effects: each place's instance ready, its values in its own numbers
        static int said_list, last_answer[PLACES];
        if (!said_list) {
            said_list = 1;
            unsigned count = 0;
            const Op1fRackEntry* e = rack_list(&count);
            int usable = 0;
            char paged[96];
            int n = 0, wagons = 0;
            paged[0] = 0;
            for (unsigned i = 0; e && i < count; ++i, e = (const Op1fRackEntry*)((const char*)e + e->bytes)) {
                usable += pack_usable(e);
                if (!pack_usable(e) || !has_wagons(e->effect)) continue;
                ++wagons;
                for (int c = 0; e->effect->head.name[c] && c < 16 && n < (int)sizeof paged - 2; ++c) paged[n++] = e->effect->head.name[c];
                if (n < (int)sizeof paged - 2) paged[n++] = ' ';
                paged[n] = 0;
            }
            op1f_log(3, LOG_FILE, 24, "insert packs: the base lists %u effects, %d offered (layers left out); %d with a page of their own: %s", count, usable, wagons, paged);
        }
        for (int p = 0; p < PLACES; ++p) {
            int type = want[p].type;
            if (!is_pack(type) || over[p] || !pack_slot[p]) { pack_ready[p] = 0; last_answer[p] = 1; continue; }
            const Op1fRackEntry* en = rack_entry((unsigned)(type - PACK0));
            if (!pack_usable(en)) { pack_ready[p] = 0; continue; }
            for (unsigned i = 0; i < (unsigned)PACK_VALUES; ++i) {
                const Op1fParam* pa = &en->effect->params[i < en->effect->count ? i : 0];
                pack_values[p][i] = i < en->effect->count ? pa->low + held_to((int)(want[p].words[i] >> 16), pa->high - pa->low) : 0;
            }
            unsigned which = (unsigned)(pack_slot[p] - 1);
            int key = ((type - PACK0) << 3 | (int)which) + 1;
            int hosted = has_wagons(en->effect) && op1f_rack_place && op1f_rack_kept && &op1f_hosted_1;
            if (hosted && placed_key[p] != key) {
                int pa = op1f_rack_place(&op1f_card_insert, which, (unsigned)OP1F_PLACE_NONE, kept_text[p][0] ? kept_text[p] : 0);
                op1f_log(3, LOG_FILE, 35, "insert packs: track %d slot %c %s at rack place %u handed its kept text '%s': answers %d", (p >> 1) + 1, 'A' + (p & 1),
                         en->effect->head.name, which, kept_text[p], pa);
                if (pa != OP1F_NOT_NOW) placed_key[p] = key;
            }
#if INSERT_PACKS
            int answer = op1f_rack_ready(&op1f_card_insert, which, (unsigned)(type - PACK0));
#else
            int answer = OP1F_NOT_HERE;
#endif
            pack_ready[p] = answer == 0;
            if (hosted && answer == 0 && placed_key[p] == key) {
                char got[sizeof kept_text[0]];
                int n = op1f_rack_kept(&op1f_card_insert, which, got, sizeof got);
                if (n > 0) {
                    int same = 1;
                    for (int i = 0; i <= n && i < (int)sizeof got; ++i) if (kept_text[p][i] != got[i]) { same = 0; break; }
                    if (!same) {
                        for (unsigned i = 0; i < sizeof got; ++i) kept_text[p][i] = got[i];
                        changed(now->ms);
                        op1f_log(3, LOG_FILE, 36, "insert packs: track %d slot %c %s kept text now '%s'", (p >> 1) + 1, 'A' + (p & 1), en->effect->head.name, got);
                    }
                }
            }
            if (answer != last_answer[p]) {
                last_answer[p] = answer;
                op1f_log(3, LOG_FILE, 25, "insert packs: track %d slot %c %s (id %d, %u cycles declared): ready answers %d", (p >> 1) + 1, 'A' + (p & 1),
                         en->effect->head.name, type - PACK0, en->effect->cycles, answer);
            }
        }
    }
    int track = SELECTED_TRACK;
    {   // the unit's page of a place
        static int seen_ends;
        int ends = page_ends;
        if (ends != seen_ends) { seen_ends = ends; if (fxpage_screen) { fxpage_end(); view = VIEW_CHAIN; ++reopen; } }   // help: back to the chain
        if (fxpage_screen && now->mode != (u32)MODE_TAPE) fxpage_end();   // another mode: the page ends there
        static int seen_turn[2][KNOBS];
        int p = fxpage_place;
        for (int f = 0; f < 2; ++f)
            for (int k = 0; k < KNOBS; ++k) {
                int v = fx_turn[f][k], d = v - seen_turn[f][k];
                seen_turn[f][k] = v;
                if (!d || !fxpage_screen || p < 0 || stock[p].type < 0) continue;
                short d16 = (short)d;
                if (f) d16 = (short)(d16 >> 4);                 // shift: the fine turn, as the sound's controller makes it
                u32* w = &stock[p].words[k];
                STOCK_KNOB_MOVE((u32)(unsigned short)d16, STOCK_KNOB_ROWS + (u32)stock[p].type * 48u + (u32)k * 6u, w);
                want[p].words[k] = *w;
                changed(now->ms);
            }
        // T1 to T4 still reach the tape's controller over a place's page: the page follows the selected track, to the
        // same slot's page of that track (the unit's or insert's), else to the chain page.
        if (fxpage_screen && track != (fxpage_place >> 1)) {
            int s = fxpage_place & 1;
            int q = track >= 0 && track < tracks_here() ? track * SLOTS + s : -1;
            if (!(q >= 0 && fxpage_open(q))) {
                fxpage_end();
                int type = q >= 0 ? slot_type(want[q].type) : 0;
                if (has_own_page(type)) { view = VIEW_OWN; view_place = q; }
                else view = VIEW_CHAIN;
                ++reopen;
            }
        }
    }
    // A pack's effect's own page over insert's (base 57) counts as insert's page: the frame names the effect's card then.
    int ours = now->page == &op1f_card_insert || (view == VIEW_OWN && hosted_place >= 0 && hosted_place == view_place && now->mode == (u32)MODE_TAPE);
    if (ours && view == VIEW_OWN && track != (view_place >> 1)) {    // insert's own page follows too
        int s = view_place & 1;
        int q = track >= 0 && track < tracks_here() ? track * SLOTS + s : -1;
        int type = q >= 0 ? slot_type(want[q].type) : 0;
        if (has_own_page(type)) view_place = q;
        else if (type && fxpage_open(q)) { op1f_page_close(&op1f_card_insert); view = VIEW_CHAIN; }
        else view = VIEW_CHAIN;
    }
    if (list_knob >= 0 && track != list_track) list_knob = -1;   // another track: the list closes, nothing changed
    {   // the knob events of insert's page, in order
        static u32 read;
        u32 n = written;
        if (n - read > (u32)EVENTS) read = n - EVENTS;
        for (; read != n; ++read) knob_event(&ring[read % EVENTS], track, now->ms);
    }
    if (view == VIEW_OWN && now->page == &op1f_card_insert && !slot_type(want[view_place].type)) view = VIEW_CHAIN;
    hosted_page(view == VIEW_OWN && ours && now->mode == (u32)MODE_TAPE ? view_place : -1, now->ms);
    tape_keep(now->ms);
    if (now->page == &op1f_card_insert && face_get()) {
        face_frame(now, track);
    } else if (now->page == &op1f_card_insert && now->canvas) {
        if (view == VIEW_OWN) paint_own(now->canvas, track);
        else if (list_knob >= 0) paint_list(now->canvas, track);
        else paint_chain(now->canvas, track);
    } else if (!now->page && now->canvas && now->mode == (u32)MODE_TAPE && now->screen == (u32)SCREEN_TAPE) face_mark(now->canvas, track);
    say(now->ms);
}
