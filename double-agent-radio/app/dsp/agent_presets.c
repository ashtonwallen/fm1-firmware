/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * DOUBLE AGENT RADIO: ashtonwallen, 2027 */
/* the thirteen presets (included by agent.c). Their slots are saved: new ones go at the end, and that changes the
 * project's format. Tempo Players Tremolo Spring, Tone Echo Hall Age, Width; the themes; the plans; who plays first,
 * second and last; the keyboards behind them; the colours; the trim */
enum { SG_SHOES, SG_PAINT, SG_STAIR, SG_TABLE, SG_BLUFF, SG_TUXEDO, SG_PASSPORT, SG_CHECK, SG_PLATFORM, SG_BACK, SG_EXITS, SG_VAN, SG_PHONE, SG_LIPSTICK,
       SG_MASKS, SG_DANCES };
static const style_t STYLES[EN_NSTYLES] = {
    {"Velvet Trapdoor", {100, 4, 40, 50, 50, 22, 42, 20, 65},
     {SG_SHOES, SG_STAIR, SG_PAINT, XX, XX, XX}, {PL_WINDOW, PL_BONGOS, PL_ONE, XX}, {W_GTR, W_FLUTE, W_BRASS}, {KI_VIB, KI_CIM}, 0, 0},
    {"Bad Vermouth", {100, 4, 50, 30, 52, 12, 34, 20, 65},
     {SG_BLUFF, SG_TABLE, SG_TUXEDO, XX, XX, XX}, {PL_STAKES, PL_ONE, PL_BAND, XX}, {W_TRUMPET, W_VIBES, W_BRASS}, {KI_VIB, KI_HPS}, 1, 0},
    {"Cimbalom Alibi", {100, 4, 30, 35, 50, 20, 56, 25, 70},
     {SG_PASSPORT, SG_CHECK, SG_STAIR, XX, XX, XX}, {PL_FILE, PL_WAIT, PL_BONGOS, XX}, {W_CIMB, W_FLUTE, W_STRINGS}, {KI_HPS, KI_CIM}, 2, 0},
    {"Fast Loafers", {100, 4, 35, 50, 56, 18, 32, 15, 65},
     {SG_BACK, SG_EXITS, SG_VAN, XX, XX, XX}, {PL_ROOFS, PL_BAND, PL_WINDOW, XX}, {W_GTR, W_TRUMPET, W_BRASS}, {KI_CIM, KI_HPS}, 3, 0},
    {"Chandelier Bug", {98, 4, 45, 30, 52, 15, 58, 20, 75},
     {SG_MASKS, SG_DANCES, XX, XX, XX, XX}, {PL_FLOOR, PL_TERRACE, PL_LIGHTS, XX}, {W_HARPSI, W_FLUTE, W_STRINGS}, {KI_VIB, KI_HPS}, 4, 0},
    {"Cold Dossier", {96, 4, 35, 40, 46, 28, 74, 25, 80},
     {SG_PASSPORT, SG_PLATFORM, SG_CHECK, XX, XX, XX}, {PL_FILE, PL_SMOKE, PL_WAIT, PL_LIGHTS}, {W_FLUTE, W_STRINGS, W_STRINGS}, {KI_CIM, KI_VIB}, 5, 0},
    {"Five Left Shoes", {100, 4, 40, 45, 52, 20, 40, 20, 70},
     {SG_PAINT, SG_EXITS, SG_PLATFORM, XX, XX, XX}, {PL_BONGOS, PL_WINDOW, PL_SMOKE, PL_ROOFS}, {W_FLUTE, W_CIMB, W_BRASS}, {KI_CIM, KI_VIB}, 6, 0},
    {"Fake Carnation", {98, 4, 50, 35, 50, 20, 55, 25, 70},
     {SG_PHONE, SG_LIPSTICK, XX, XX, XX, XX}, {PL_TERRACE, PL_LIGHTS, PL_FILE, XX}, {W_TRUMPET, W_FLUTE, W_STRINGS}, {KI_HPS, KI_VIB}, 7, 0},
    {"Polite Locksmith", {94, 2, 45, 45, 46, 26, 46, 30, 65},
     {SG_STAIR, SG_SHOES, SG_BLUFF, SG_CHECK, XX, XX}, {PL_ONE, PL_SMOKE, PL_STAKES, XX}, {W_VIBES, W_GTR, W_FLUTE}, {KI_VIB, KI_HPS}, 8, 0},
    {"Loaded Dice", {104, 4, 40, 35, 56, 12, 36, 15, 65},
     {SG_TUXEDO, SG_TABLE, SG_BACK, XX, XX, XX}, {PL_BAND, PL_ONE, PL_STAKES, XX}, {W_BRASS, W_HARPSI, W_BRASS}, {KI_VIB, KI_CIM}, 9, 0},
    {"Cufflink Camera", {100, 4, 40, 40, 54, 20, 36, 20, 70},
     {SG_VAN, SG_BLUFF, SG_MASKS, SG_SHOES, XX, XX}, {PL_WINDOW, PL_BAND, PL_FLOOR, PL_ONE}, {W_HARPSI, W_GTR, W_TRUMPET}, {KI_HPS, KI_CIM}, 10, 0},
    {"Umbrella Handoff", {96, 3, 55, 55, 46, 35, 60, 30, 75},
     {SG_PHONE, SG_STAIR, SG_PLATFORM, SG_LIPSTICK, XX, XX}, {PL_SMOKE, PL_BONGOS, PL_TERRACE, XX}, {W_GTR, W_VIBES, W_STRINGS}, {KI_CIM, KI_VIB}, 11, 0},
    {"Champagne Decoy", {98, 4, 45, 35, 52, 20, 60, 20, 75},
     {SG_LIPSTICK, SG_DANCES, SG_PASSPORT, SG_TUXEDO, XX, XX}, {PL_LIGHTS, PL_TERRACE, PL_WAIT, PL_BAND}, {W_STRINGS, W_TRUMPET, W_BRASS}, {KI_VIB, KI_HPS}, 12, 0},
};
