/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LONG ORBIT: ashtonwallen, 2027 */
/* LONG ORBIT in fm1-base's host simulator (host/plat_host.c, which includes app.c and so this): its checks for
 * "expect", its commands, a reboot and the screen reader's dump.
 *
 * Checks: playing view style dirty lap notes stage out near place hold fading wind key mode lifts met full voices oct
 * leds vu seedlo parN slotNpM starts (fm1-base's own: store_writes peak_db_max peak_db_min ...). Commands: battery N
 * (plat_battery as N, "battery off" the simulator's own); storeamb (an AMB-1 Drift project in the store); storekankyo
 * (a KANKYO project); seed N (the next start's); place N (the comet, in thousandths of a lap); storejunk (this
 * firmware's magic, a wrong format). */

int app_expect(const char *what, int *got)
{
    int g;
    if (!strcmp(what, "playing"))
        g = en_playing;
    else if (!strcmp(what, "view"))
        g = ui.view;
    else if (!strcmp(what, "style"))
        g = proj.style;
    else if (!strcmp(what, "dirty"))
        g = ui.dirty;
    else if (!strcmp(what, "lap"))
        g = (int)en_lap_no;
    else if (!strcmp(what, "notes"))
        g = (int)en_notes_played;
    else if (!strcmp(what, "stage"))
        g = en_stage;
    else if (!strcmp(what, "out"))
        g = en_out;
    else if (!strcmp(what, "near"))              /* hundredths */
        g = (int)(en_near * 100.0f);
    else if (!strcmp(what, "place"))             /* thousandths of a lap */
        g = (int)((float)(en_u >> 8) * (1000.0f / 16777216.0f));
    else if (!strcmp(what, "hold"))
        g = en_holding;
    else if (!strcmp(what, "fading"))
        g = en_fading;
    else if (!strcmp(what, "wind"))
        g = ui.wind;
    else if (!strcmp(what, "lifts"))
        g = (int)en_lifts;
    else if (!strcmp(what, "met"))
        g = (int)en_met;
    else if (!strcmp(what, "full"))
        g = ui.full;
    else if (!strcmp(what, "seedlo"))
        g = (int)(en_seed_base & 0xFFFFu);
    else if (!strcmp(what, "voices"))
        g = en_voices;
    else if (!strcmp(what, "key"))
        g = en_key;
    else if (!strcmp(what, "mode"))
        g = en_mode;
    else if (!strcmp(what, "oct"))
        g = proj.oct;
    else if (!strcmp(what, "leds"))
        g = proj.leds;
    else if (!strcmp(what, "vu"))
        g = (int)(fm_maxf(en_vu_l, en_vu_r) * 100.0f);
    else if (!strcmp(what, "starts"))
        g = (int)proj.starts;
    else if (!strcmp(what, "battery"))
        g = batt();
    else if (!strncmp(what, "slot", 4) && strchr(what, 'p')) {   /* slotNpM: style N's kept parameter M */
        const char *q = strchr(what, 'p');
        g = proj.slot[atoi(what + 4) % NSTYLES][atoi(q + 1) % P_NSTYLE];
    } else if (!strncmp(what, "par", 3))         /* parN: parameter N (orbit.h P_*) */
        g = proj.par[atoi(what + 3) % P_NPARAMS];
    else
        return 0;
    *got = g;
    return 1;
}

static void store_other(uint32_t m, uint32_t f, unsigned n)   /* another firmware's project: its magic, its format */
{
    static uint8_t o[3000];
    unsigned i;
    for (i = 0; i < n; i++)
        o[i] = (uint8_t)(i * 7u);
    memcpy(o, &m, 4);
    memcpy(o + 4, &f, 4);
    plat_store_save(OBJ_PROJ, o, n);
}

int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    (void)b, (void)c, (void)d;
    if (!strcmp(cmd, "battery")) {
        batt_host = (int8_t)(strcmp(a, "off") ? atoi(a) : -2);
        return 1;
    }
    if (!strcmp(cmd, "storeamb")) {               /* AMB-1 Drift's project: magic "ENO1", format 6 */
        store_other(0x314F4E45u, 6u, 2400u);
        return 1;
    }
    if (!strcmp(cmd, "seed")) {
        seed_host = (uint32_t)strtoul(a, 0, 0);
        return 1;
    }
    if (!strcmp(cmd, "place")) {
        en_goto((uint32_t)atoi(a) * 4294967u);
        return 1;
    }
    if (!strcmp(cmd, "storekankyo")) {            /* KANKYO's: magic "KNK1", format 1, this one's size */
        store_other(0x314B4E4Bu, 1u, (unsigned)sizeof(project_t));
        return 1;
    }
    if (!strcmp(cmd, "storejunk")) {              /* this firmware's magic, the size right, a format it never wrote */
        static project_t o;
        o = proj;
        o.format = 99u;
        plat_store_save(OBJ_PROJ, &o, sizeof o);
        return 1;
    }
    return 0;
}

void app_host_reboot(void) { memset(&proj, 0, sizeof proj); }

void app_speak_dump(void) { speak_dump(); }
