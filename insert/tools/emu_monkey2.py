"""A random input script for the emulator, with every gesture of insert's pages (version 14 on).

  python3.12 -I emu_monkey2.py SEED SECONDS > input.txt

As emu_monkey.py (help taps and holds, turns, play/stop/record, T1-T4, the mode keys, shift chords, notes), and: knob
clicks (54-57: a slot's page, a swap, the chain), shift + click (bypass), press-turn-release on blue and ochre (61, 62:
picking from the list, the packs' effects among them), hold tape + T1-T4 (tracks 5-8), and shift-turns (a pack page's
shift layer, a fine turn).
"""
import random, sys
r = random.Random(int(sys.argv[1])); end = int(sys.argv[2]) * 1000
print('6000 press 4\n6400 press 34'); t = 7000
while t < end:
    c = r.random()
    if c < .14: print(t, 'down 0'); t += r.choice([60, 120, 300, 600]); print(t, 'up 0')
    elif c < .34: print(t, 'turn', r.randrange(4), r.choice([-30, -8, -4, -1, 1, 4, 8, 30]))
    elif c < .42: print(t, 'press', r.choice([54, 55, 56, 57, 54, 55]))
    elif c < .48:
        k = r.choice([61, 62]); print(t, 'down', k); t += 150
        print(t, 'turn', k - 61, r.choice([-40, -12, -4, 2, 6, 14, 26, 40, 60])); t += r.randrange(200, 700); print(t, 'up', k)
    elif c < .52: print(t, 'down 38'); t += 40; print(t, 'press', r.choice([54, 55])); t += 60; print(t, 'up 38')
    elif c < .57: print(t, 'down 38'); t += 40; print(t, 'turn', r.randrange(4), r.choice([-6, -2, 2, 6])); t += 60; print(t, 'up 38')
    elif c < .62: print(t, 'down 4'); t += 60; print(t, 'press', r.choice([6, 7, 8, 9])); t += 80; print(t, 'up 4')
    elif c < .68: print(t, 'press', r.choice([34, 35, 34, 33]))
    elif c < .78: print(t, 'press', r.choice([6, 7, 8, 9]))
    elif c < .88: print(t, 'press', r.choice([4, 4, 4, 2, 3, 5]))
    elif c < .91: print(t, 'down 38'); t += 40; print(t, 'press', r.choice([4, 5, 6, 34])); t += 60; print(t, 'up 38')
    else: k = r.randrange(10, 33); print(t, 'down', k); t += r.randrange(30, 300); print(t, 'up', k)
    t += r.randrange(40, 500)
