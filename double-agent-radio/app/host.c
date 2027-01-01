/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * DOUBLE AGENT RADIO: ashtonwallen, 2027 */
/* DOUBLE AGENT RADIO in fm1-base's host simulator (host/plat_host.c, which includes app.c and so this): its checks for
 * "expect", its commands, a reboot and the screen reader's dump.
 *
 * Checks: playing view style dirty track tracks notes phase tune section part hold bpm key oct leds trackms tracklen vu
 * force phrase shot hitN seedlo starts parN slotNpM (fm1-base's own: store_writes peak_db_max peak_db_min ...). Commands: seed N
 * (the next start's, 0: its own); battery N (plat_battery as N, "battery off" the simulator's own); shotis N (the picture held on one shot); storeamb (an AMB-1
 * Drift project in the store); storejunk (this firmware's magic, a wrong format). */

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
    else if (!strcmp(what, "tune"))
        g = en_song;
    else if (!strcmp(what, "section"))
        g = en_section;
    else if (!strcmp(what, "part"))
        g = en_sc;
    else if (!strcmp(what, "hold"))
        g = en_hold_on;
    else if (!strcmp(what, "seedlo"))
        g = (int)(en_seed_base & 0xFFFFu);
    else if (!strcmp(what, "starts"))
        g = (int)proj.starts;
    else if (!strcmp(what, "force"))             /* how many are playing, 0..4 */
        g = en_nsc ? en_scforce[en_sc] : 0;
    else if (!strcmp(what, "phrase"))
        g = (int)en_phrase;
    else if (!strcmp(what, "shot"))              /* the picture's shot (ui.c F_*) */
        g = ui.shot;
    else if (!strncmp(what, "hit", 3))           /* hitN: how many hits (agent.h HIT_*), round at 256 */
        g = en_hits[atoi(what + 3) % NHITS];
    else if (!strcmp(what, "bpm"))
        g = en_bpm;
    else if (!strcmp(what, "key"))
        g = en_key;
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
    else if (!strcmp(what, "battery"))
        g = batt();
    else if (!strncmp(what, "slot", 4) && strchr(what, 'p')) {   /* slotNpM: preset N's kept parameter M */
        const char *q = strchr(what, 'p');
        g = proj.slot[atoi(what + 4) % NSTYLES][atoi(q + 1) % P_NSTYLE];
    } else if (!strncmp(what, "par", 3))         /* parN: parameter N (agent.h P_*) */
        g = proj.par[atoi(what + 3) % P_NPARAMS];
    else
        return 0;
    *got = g;
    return 1;
}

int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    (void)b, (void)c, (void)d;
    if (!strcmp(cmd, "seed")) {
        seed_host = (uint32_t)strtoul(a, 0, 0);
        return 1;
    }
    if (!strcmp(cmd, "battery")) {
        batt_host = (int8_t)(strcmp(a, "off") ? atoi(a) : -2);
        return 1;
    }
    if (!strcmp(cmd, "shotis")) {                 /* the picture held on one shot, or let go ("off") */
        shot_host = strcmp(a, "off") ? atoi(a) : -1;
        return 1;
    }
    if (!strcmp(cmd, "storeamb")) {               /* AMB-1 Drift's project as it saves it: magic "ENO1", format 6 */
        static uint8_t o[2400];
        uint32_t m = 0x314F4E45u, f = 6u;
        unsigned i;
        for (i = 0; i < sizeof o; i++)
            o[i] = (uint8_t)(i * 7u);
        memcpy(o, &m, 4);
        memcpy(o + 4, &f, 4);
        plat_store_save(OBJ_PROJ, o, sizeof o);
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
