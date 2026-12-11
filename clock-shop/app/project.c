/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CLOCK SHOP: ashtonwallen, 2026 */
/* CLOCK SHOP's project: one flash object (OBJ_PROJ): each shop's settings as it was left, Touch, Start and the mix, the
 * lights, the keys' octave, the shop's time, and each shop's world (its clocks' winding, the weather). A project of another format or another
 * firmware, or none, gives the defaults. Part of the unity build, after app.h. */
project_t proj;

static void take(int i)                          /* a shop's settings into play (Touch, Start and the mix are the player's) */
{
    int p;
    for (p = 0; p < P_NSTYLE; p++)
        proj.par[p] = proj.slot[i][p];
}
static void keep(void)                           /* the shop playing, into its slot; its world and the time as they are now */
{
    int p;
    en_world_t w;
    for (p = 0; p < P_NSTYLE; p++)
        proj.slot[proj.style][p] = proj.par[p];
    if (en_world_get(&w) == 0 && en_world_valid(&w, proj.style))
        proj.world[proj.style] = w;
    proj.tod = en_tod;
    proj.tsec = en_tod_sec;
}

void project_defaults(void)
{
    int i;
    memset(&proj, 0, sizeof proj);
    proj.magic = PROJ_MAGIC;
    proj.format = PROJ_FORMAT;
    for (i = 0; i < NSTYLES; i++)
        en_style_recipe(i, proj.slot[i]);
    for (i = 0; i < P_NPARAMS; i++)
        proj.par[i] = en_param_info(i)->def;
    take(0);
    proj.leds = 1;
    proj.tod = 21 * 60;
    proj.oct = 2;                                /* the worlds: none yet (each shop is found fresh) */
}

static int pars_ok(const int16_t *par, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        const en_param_t *p = en_param_info(i);
        if (par[i] < p->lo || par[i] > p->hi)
            return 0;
    }
    return 1;
}

static int project_valid(void)
{
    int i;
    if (proj.magic != PROJ_MAGIC || proj.format != PROJ_FORMAT || proj.style >= NSTYLES || proj.leds > 2 ||
        proj.oct > 4 || proj.tod >= 1440 || proj.tsec >= 60 || !pars_ok(proj.par, P_NPARAMS))
        return 0;
    for (i = 0; i < NSTYLES; i++)
        if (!pars_ok(proj.slot[i], P_NSTYLE))
            return 0;
    for (i = 0; i < NSTYLES; i++)                /* a world that does not hold together: set fresh again */
        if (proj.world[i].magic && !en_world_valid(&proj.world[i], i))
            memset(&proj.world[i], 0, sizeof proj.world[i]);
    return 1;
}

int project_load(void)
{
    int n;
    memset(&proj, 0, sizeof proj);
    n = plat_store_load(OBJ_PROJ, &proj, sizeof proj);
    if (n == (int)sizeof proj && project_valid())
        return 0;
    project_defaults();
    return -1;
}

int project_save(void)
{
    keep();
    return plat_store_save(OBJ_PROJ, &proj, sizeof proj);
}

void project_style(int i)
{
    keep();
    proj.style = (uint8_t)((i % NSTYLES + NSTYLES) % NSTYLES);
    take(proj.style);
}

void project_style_reset(void)
{
    en_style_recipe(proj.style, proj.slot[proj.style]);
    take(proj.style);
}

void project_apply(void)
{
    int i;
    en_style(proj.style);                        /* a fresh world for it, then the kept one if there is one */
    if (proj.world[proj.style].magic)
        en_world_put(&proj.world[proj.style]);
    for (i = 0; i < P_NPARAMS; i++)
        en_set(i, proj.par[i]);
}

void project_time(void)
{
    int st = proj.par[P_START];
    if (st == EN_START_LEFT)
        en_time(proj.tod, proj.tsec);
    else                                         /* half a minute before the Start hour: its strike comes soon */
        en_time(((st - 1) * 60 + 1439) % 1440, 30);
}
