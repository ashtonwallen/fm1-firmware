/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOW FUZZ: ashtonwallen, 2026 */
/* the thirteen presets (included by fuzz.c). Their slots are saved: new ones go at the end, and that changes the
 * project's format */
static const style_t STYLES[EN_NSTYLES] = {
    {"Peach Static", {84, 58, 45, 60, 52, 50, 48, 50, 70},
     {SG_WINDOW, SG_WOOL, SG_LEAN, SG_PINS, XX}, {PL_POP, PL_WALL, PL_FALL, XX}, KT_BIG, 5, 0, 0},
    {"Cardigan Sleeve", {76, 18, 28, 65, 48, 40, 52, 60, 65},
     {SG_COATS, SG_ALMOST, SG_SCISSORS, XX, XX}, {PL_DREAM, PL_VOICE, XX, XX}, KT_SOFT, 3, 1, 25},
    {"Wet Cement", {70, 88, 68, 50, 38, 60, 55, 45, 70},
     {SG_POOL, SG_AIR, SG_LEAN, XX, XX}, {PL_WALL, PL_BURN, PL_FALL, XX}, KT_BIG, 2, 2, 0},
    {"Stalled Waltzer", {62, 55, 55, 60, 54, 55, 58, 55, 75},
     {SG_STAY, SG_BLINDS, SG_BALCONY, XX, XX}, {PL_POP, PL_WALL, PL_FALL, XX}, KT_BIG, 6, 3, 0},
    {"Lemon Bleach", {102, 42, 25, 60, 68, 35, 38, 45, 65},
     {SG_JUMPER, SG_HAIR, SG_PINS, XX, XX}, {PL_POP, PL_BASS, XX, XX}, KT_BIG, 7, 4, 0},
    {"Blanket Fort", {72, 25, 40, 55, 42, 70, 70, 65, 80},
     {SG_ALMOST, SG_COATS, SG_CAR, SG_SCISSORS, XX}, {PL_STILL, PL_BARE, XX, XX}, KT_SOFT, 2, 5, 20},
    {"Inside-Out Coat", {74, 52, 60, 50, 46, 95, 62, 55, 85},
     {SG_CAR, SG_AIR, SG_WINDOW, XX, XX}, {PL_BURN, PL_BUILD, XX, XX}, KT_BIG, 4, 6, 0},
    {"Pool Chemicals", {94, 38, 30, 55, 56, 30, 45, 70, 65},
     {SG_RHYMES, SG_HAIR, SG_POOL, XX, XX}, {PL_BASS, PL_POP, XX, XX}, KT_BOX, 3, 7, 3},
    {"Tangled Leads", {88, 65, 42, 65, 50, 50, 50, 50, 75},
     {SG_WOOL, SG_CAR, SG_PINS, SG_LEAN, XX}, {PL_BUILD, PL_FALL, XX, XX}, KT_BIG, 4, 8, 0},
    {"Pink Insulation", {78, 72, 62, 50, 40, 65, 55, 60, 80},
     {SG_WOOL, SG_WINDOW, SG_ALMOST, XX, XX}, {PL_WALL, PL_FALL, XX, XX}, KT_SOFT, 5, 9, 0},
    {"Hairdryer", {104, 80, 38, 50, 58, 35, 35, 35, 65},
     {SG_BLEACH, SG_JUMPER, SG_HAIR, XX, XX}, {PL_WALL, PL_POP, XX, XX}, KT_BIG, 6, 10, 0},
    {"Slept In", {56, 20, 35, 60, 46, 50, 62, 65, 75},
     {SG_BALCONY, SG_STAY, SG_BLINDS, XX, XX}, {PL_DREAM, PL_STILL, PL_VOICE, XX}, KT_SOFT, 3, 11, 15},
    {"Mohair", {80, 45, 50, 65, 50, 55, 45, 60, 70},
     {SG_SCISSORS, SG_AIR, SG_COATS, SG_RHYMES, XX}, {PL_POP, PL_BURN, PL_VOICE, XX}, KT_BOX, 4, 12, 0},
};
