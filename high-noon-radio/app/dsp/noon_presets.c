/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * HIGH NOON RADIO: ashtonwallen, 2026 */
/* the thirteen presets (included by noon.c). Their slots are saved: new ones go at the end, and that changes the
 * project's format. Tempo Players Tremolo Spring, Tone Echo Hall Age, Width; the themes; the plans; who plays first,
 * second and last; the colours; the trim */
static const style_t STYLES[EN_NSTYLES] = {
    {"Borrowed Horse", {100, 4, 50, 55, 52, 35, 48, 25, 65},
     {SG_WATER, SG_FENCE, SG_TUESDAY, SG_RIVER, XX, XX}, {PL_RIDER, PL_CREST, PL_TWOUP, XX}, {W_GTR, W_WHISTLE, W_TRUMPET}, 0, -4},
    {"Squint", {100, 4, 65, 65, 48, 45, 62, 30, 70},
     {SG_BLINKS, SG_CLOCK, SG_FLIES, SG_ROAD, XX, XX}, {PL_STARE, PL_TOLL, XX, XX}, {W_GTR, W_HARP, W_TRUMPET}, 1, 0},
    {"Widow's Lace", {100, 3, 35, 40, 50, 30, 72, 20, 75},
     {SG_SHAWL, SG_CHAIR, SG_BELL, XX, XX, XX}, {PL_LAMENT, PL_HYMN, XX, XX}, {W_VOICE, W_NYLON, W_VOICE}, 2, -5},
    {"Nobody's Mule", {100, 4, 20, 35, 54, 18, 30, 35, 60},
     {SG_MULE, SG_BEANS, SG_FLOUR, XX, XX, XX}, {PL_TROT, PL_LATE, XX, XX}, {W_WHISTLE, W_HARP, W_NYLON}, 3, 12},
    {"Sunday Boots", {96, 4, 25, 40, 50, 25, 50, 25, 70},
     {SG_SUPPER, SG_LANTERNS, SG_TOWN, XX, XX, XX}, {PL_TABLE, PL_DANCE, XX, XX}, {W_NYLON, W_HARP, W_STRINGS}, 4, -2},
    {"Tin Bugle", {100, 4, 40, 50, 56, 30, 55, 20, 65},
     {SG_FLAGS, SG_WATER, SG_SALUTE, SG_ROAD, XX, XX}, {PL_ROLLCALL, PL_CREST, PL_STARE, XX}, {W_TRUMPET, W_GTR, W_TRUMPET}, 5, -10},
    {"Telegraph Hum", {92, 1, 70, 85, 46, 60, 66, 40, 80},
     {SG_RIVER, SG_CLOCK, SG_CHAIR, SG_BELL, XX, XX}, {PL_CAMP, PL_LAMENT, XX, XX}, {W_WHISTLE, W_GTR, W_HARP}, 6, 14},
    {"Goat at Vespers", {94, 4, 30, 45, 46, 30, 85, 20, 80},
     {SG_BELL, SG_FLIES, SG_SHAWL, SG_BLINKS, XX, XX}, {PL_TOLL, PL_HYMN, XX, XX}, {W_CHOIR, W_VOICE, W_CHOIR}, 7, -10},
    {"Poncho Weather", {90, 3, 45, 50, 50, 40, 52, 35, 65},
     {SG_TUESDAY, SG_BREAKFAST, SG_RIVER, XX, XX, XX}, {PL_TWOUP, PL_ROLLCALL, PL_CAMP, XX}, {W_HARP, W_NYLON, W_GTR}, 8, 0},
    {"Dynamite Picnic", {108, 4, 45, 45, 60, 25, 38, 15, 65},
     {SG_FENCE, SG_BREAKFAST, SG_FLOUR, SG_FLAGS, XX, XX}, {PL_CREST, PL_RIDER, XX, XX}, {W_GTR, W_TRUMPET, W_CHOIR}, 9, -12},
    {"Boxcar Sermon", {96, 4, 35, 50, 50, 30, 56, 30, 70},
     {SG_SALUTE, SG_FLOUR, SG_BELL, SG_WATER, XX, XX}, {PL_ROLLCALL, PL_TWOUP, PL_HYMN, XX}, {W_WHISTLE, W_CHOIR, W_CHOIR}, 10, -12},
    {"Buzzard Manners", {94, 2, 55, 60, 44, 30, 36, 45, 60},
     {SG_BEANS, SG_FLIES, SG_ROAD, SG_MULE, XX, XX}, {PL_LATE, PL_STARE, PL_CAMP, PL_TROT}, {W_NYLON, W_GTR, W_HARP}, 11, 18},
    {"Long Credits", {96, 4, 35, 45, 52, 30, 70, 20, 75},
     {SG_FLAGS, SG_LANTERNS, SG_SHAWL, SG_ROAD, SG_WATER, XX}, {PL_CREST, PL_HYMN, PL_TABLE, PL_STARE}, {W_TRUMPET, W_STRINGS, W_VOICE}, 12, -14},
};
