/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * MURMURATION: ashtonwallen, 2026 */
/* MURMURATION in fm1-base's host simulator (host/plat_host.c, which includes app.c and so this): its checks for
 * "expect", its commands, a reboot and the screen reader's dump.
 *
 * Checks: playing view style dirty track tracks notes phase repeat key mode root turns up len full voices oct leds
 * trackms tracklen vu seedlo parN slotNpM starts (fm1-base's own: store_writes peak_db_max peak_db_min ...). Commands:
 * battery N (plat_battery as N, "battery off" the simulator's own); storeamb (an AMB-1 Drift project in the store);
 * storekankyo (a KANKYO project); seed N (the next start's); storejunk (this firmware's magic, a wrong format). */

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
    else if (!strcmp(what, "track"))
        g = (int)en_track_no;
    else if (!strcmp(what, "tracks"))
        g = (int)en_tracks_played;
    else if (!strcmp(what, "notes"))
        g = (int)en_notes_played;
    else if (!strcmp(what, "phase"))
        g = en_phase;
    else if (!strcmp(what, "root"))
        g = en_chord_root;
    else if (!strcmp(what, "turns"))
        g = (int)en_turns;
    else if (!strcmp(what, "up"))                /* how many of the birds are in the air, in hundredths */
        g = (int)(en_up * 100.0f);
    else if (!strcmp(what, "len"))               /* the flock's length, in hundredths */
        g = (int)(en_len * 100.0f);
    else if (!strcmp(what, "full"))
        g = ui.full;
    else if (!strcmp(what, "seedlo"))
        g = (int)(en_seed_base & 0xFFFFu);
    else if (!strcmp(what, "voices"))
        g = en_voices;
    else if (!strcmp(what, "repeat"))
        g = en_repeat_on;
    else if (!strcmp(what, "key"))
        g = en_key;
    else if (!strcmp(what, "mode"))
        g = en_mode;
    else if (!strcmp(what, "oct"))
        g = proj.oct;
    else if (!strcmp(what, "leds"))
        g = proj.leds;
    else if (!strcmp(what, "trackms"))
        g = (int)en_track_ms;
    else if (!strcmp(what, "tracklen"))
        g = (int)en_track_len_ms;
    else if (!strcmp(what, "vu"))
        g = (int)(fm_maxf(en_vu_l, en_vu_r) * 100.0f);
    else if (!strcmp(what, "starts"))
        g = (int)proj.starts;
    else if (!strcmp(what, "battery"))
        g = batt();
    else if (!strncmp(what, "slot", 4) && strchr(what, 'p')) {   /* slotNpM: style N's kept parameter M */
        const char *q = strchr(what, 'p');
        g = proj.slot[atoi(what + 4) % NSTYLES][atoi(q + 1) % P_NSTYLE];
    } else if (!strncmp(what, "par", 3))         /* parN: parameter N (flock.h P_*) */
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
