/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * STAKEOUT RADIO: ashtonwallen, 2027 */
/* the thirteen presets (included by stake.c). Their slots are saved: new ones go at the end, and that changes the
 * project's format. Tempo Players Wah Swing, Tone Phaser Echo Room, Width; the tunes; the plans; who plays first, second
 * and the solo (W_NONE: as the tune has it); the colours; the trim */
static const style_t STYLES[EN_NSTYLES] = {
    {"Unmarked Sedan", {100, 4, 75, 35, 50, 30, 22, 30, 65},
     {SG_METER, SG_COAT, SG_BOOTH, SG_CARS, XX, XX}, {PL_GUITAR, PL_BASS, PL_CHASE, XX}, {W_NONE, W_NONE, W_NONE}, 0, -5},
    {"Cold Coffee", {100, 3, 70, 55, 46, 45, 25, 34, 65},
     {SG_UPSTAIRS, SG_PHONE, SG_BOOTH, XX, XX, XX}, {PL_BASS, PL_EASE, PL_TAIL, XX}, {W_KEYS, W_FLUTE, W_GTR}, 1, 8},
    {"Wrong Briefcase", {100, 4, 80, 20, 56, 20, 18, 26, 65},
     {SG_CARS, SG_AMBER, SG_ALLEY, XX, XX, XX}, {PL_CHASE, PL_COLD, PL_CONGAS, XX}, {W_BRASS, W_STRINGS, W_KEYS}, 2, -10},
    {"Turtleneck", {100, 3, 55, 40, 48, 35, 35, 45, 72},
     {SG_ROOF, SG_LETTER, SG_BOOTH, XX, XX, XX}, {PL_ROOM, PL_EASE, PL_TAIL, XX}, {W_FLUTE, W_KEYS, W_KEYS}, 3, 8},
    {"Expense Account", {100, 4, 75, 30, 58, 25, 20, 32, 70},
     {SG_LANE, SG_COAT, SG_METER, XX, XX, XX}, {PL_COLD, PL_GUITAR, XX, XX}, {W_BRASS, W_GTR, W_KEYS}, 4, -2},
    {"Laundry Chute", {100, 4, 65, 25, 50, 30, 30, 30, 68},
     {SG_ALLEY, SG_CARS, SG_RAMP, XX, XX, XX}, {PL_TAIL, PL_CHASE, PL_CONGAS, XX}, {W_FLUTE, W_GTR, W_FLUTE}, 5, -2},
    {"Nobody Upstairs", {100, 3, 50, 30, 42, 40, 40, 55, 75},
     {SG_LOBBY, SG_RAMP, SG_PHONE, XX, XX, XX}, {PL_WAIT, PL_TAIL, XX, XX}, {W_FLUTE, W_KEYS, W_KEYS}, 6, 20},
    {"Ketchup Evidence", {100, 4, 90, 50, 52, 30, 15, 22, 60},
     {SG_GREASE, SG_LANE, SG_COAT, XX, XX, XX}, {PL_CONGAS, PL_BASS, PL_TAIL, XX}, {W_GTR, W_BRASS, W_KEYS}, 7, 0},
    {"Slow Informant", {94, 2, 70, 65, 44, 50, 30, 30, 62},
     {SG_GREASE, SG_UPSTAIRS, SG_BOOTH, XX, XX, XX}, {PL_TAIL, PL_BASS, XX, XX}, {W_KEYS, W_GTR, W_GTR}, 8, 5},
    {"Loose Hubcap", {96, 2, 75, 30, 47, 30, 22, 26, 62},
     {SG_ALLEY, SG_METER, SG_CARS, SG_GREASE, XX, XX}, {PL_TAIL, PL_CONGAS, XX, XX}, {W_KEYS, W_FLUTE, W_GTR}, 9, 5},
    {"Velvet Lapels", {100, 4, 60, 45, 50, 40, 32, 48, 74},
     {SG_UPSTAIRS, SG_ROOF, SG_PHONE, SG_LETTER, XX, XX}, {PL_EASE, PL_GUITAR, PL_ROOM, XX}, {W_STRINGS, W_FLUTE, W_KEYS}, 10, 9},
    {"Handbrake Turn", {104, 4, 85, 15, 60, 20, 15, 24, 66},
     {SG_AMBER, SG_CARS, SG_LANE, XX, XX, XX}, {PL_COLD, PL_CHASE, XX, XX}, {W_STRINGS, W_BRASS, W_GTR}, 11, -10},
    {"Long Shift", {98, 4, 70, 40, 50, 35, 26, 36, 68},
     {SG_BOOTH, SG_LOBBY, SG_METER, SG_ROOF, SG_UPSTAIRS, SG_ALLEY}, {PL_GUITAR, PL_CONGAS, PL_TAIL, PL_EASE}, {W_NONE, W_NONE, W_NONE}, 12, -4},
};
