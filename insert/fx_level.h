// The level: 0 to 64 sixty-fourths. The smallest effect there is, and the second one, to show that the slot swaps.
// state: 0 the gain as it glides (a fraction; 1/64 a step), 1 not 0 once it is set.
static int level_percent(int a) { return (a * 100) >> 6; }

static void level_run(i32* state, const i32* dry, i32* wet, int a, int b) {
    i32 to = a >= 64 ? 0x7fffffff : a << 25;
    if (!state[1]) { state[1] = 1; state[0] = to; }
    i32 g = state[0], step = (to >> 6) - (g >> 6);
    for (int i = 0; i < SAMPLES; ++i) {
        g += step;
        wet[i] = mult_t(dry[i], g);
    }
    state[0] = to;
}
