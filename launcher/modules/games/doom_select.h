// doom_select.h - which IWAD / PWAD(s) / DEHACKED patch(es) will the game load? ONE implementation shared by the launcher's front-end menu (to
// show the player exactly what will happen) and by the blob (fallback when the launcher passes nothing). Pure C; the platform supplies
//   SEL_EXISTS(path)            -> non-zero if the file can be opened
//   SEL_READ(path, buf, max)    -> bytes read (>= 0) or -1
//   SEL_LOG(text)               -> optional log line (default: nothing)
// Paths are card paths ("A/WADS/X.WAD") or bare names, which live in the card root; the result always holds "A/..." paths.
//
// Configuration files in the card root (all optional):
//   DOOMWAD.CFG   first line: IWAD file name or full path          (else the first existing of DOOM2.WAD, DOOM.WAD, DOOM1.WAD, ...)
//   DOOMPWAD.CFG  up to SEL_MAX_PWAD lines: PWAD names / paths
//   DOOMDEH.CFG   up to SEL_MAX_DEH lines: DEH/BEX names / paths; "AUTO" = no chosen files (keep pairing), "NONE" = no DEH at all
//   NAME.WAD -> NAME.DEH / NAME.BEX next to each PWAD is added automatically.
#ifndef DOOM_SELECT_H
#define DOOM_SELECT_H

#ifndef SEL_LOG
#define SEL_LOG(t) ((void)0)
#endif
#define SEL_MAX_PWAD 4
#define SEL_MAX_DEH  6
#define SEL_PATH     80

#define SEL_SRC_NONE   0
#define SEL_SRC_AUTO   1      // found by the default search / name pairing
#define SEL_SRC_CHOSEN 2      // written by the player (or by hand) into a .CFG file

typedef struct {
    char iwad[SEL_PATH];       int iwad_src;
    char pwad[SEL_MAX_PWAD][SEL_PATH]; int npwad;
    char deh[SEL_MAX_DEH][SEL_PATH];   int ndeh;  int deh_src;      // deh_src: CHOSEN if DOOMDEH.CFG named files, AUTO if only paired ones
    int  deh_off;                                                    // DOOMDEH.CFG says NONE
    char note[3][72];          int nnote;                            // "not on the card - skipped" messages
} sel_t;

static const char *const sel_iwad_names[] = { "DOOM2.WAD", "DOOM.WAD", "DOOM1.WAD", "PLUTONIA.WAD", "TNT.WAD", "FREEDOOM2.WAD", "FREEDOOM1.WAD", 0 };

static int sel_ieq(const char *a, const char *b) { while (*a && *b) { if ((*a | 32) != (*b | 32)) return 0; a++; b++; } return !*a && !*b; }
static int sel_streq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return !*a && !*b; }
static int sel_is_card_path(const char *t) { return (t[0] == 'A' || t[0] == 'a') && t[1] == '/'; }
static void sel_full(char *d, const char *t) {                     // "NAME" -> "A/NAME", "A/..." unchanged
    int k = 0, q = 0;
    if (!sel_is_card_path(t)) { d[q++] = 'A'; d[q++] = '/'; }
    while (t[k] && q < SEL_PATH - 1) d[q++] = t[k++];
    d[q] = 0;
}
static void sel_note(sel_t *s, const char *a, const char *b) {
    int i = 0, k = 0;
    if (s->nnote >= 3) return;
    while (a[i] && i < 46) { s->note[s->nnote][i] = a[i]; i++; }
    while (b[k] && i < 70) s->note[s->nnote][i++] = b[k++];
    s->note[s->nnote][i] = 0; s->nnote++;
}
// next line of buf[*i..len) into tok (trimmed); returns 1 if a non-empty line was read, 0 at the end
static int sel_line(const char *buf, int len, int *i, char *tok, int max) {
    while (*i < len) {
        int t = 0, lead = 0;
        while (*i < len && (buf[*i] == '\n' || buf[*i] == '\r')) (*i)++;
        while (*i < len && buf[*i] != '\n' && buf[*i] != '\r') { if (t < max - 1) tok[t++] = buf[*i]; (*i)++; }
        while (t > 0 && (unsigned char)tok[t - 1] <= ' ') t--;
        tok[t] = 0;
        while (tok[lead] == ' ' || tok[lead] == '\t') lead++;
        if (lead) { int q = 0; while (tok[lead + q]) { tok[q] = tok[lead + q]; q++; } tok[q] = 0; t = q; }
        if (t) return 1;
    }
    return 0;
}

// Add one file name to a one-name-per-line config (DOOMPWAD.CFG / DOOMDEH.CFG), keeping the entries already there (blank lines and the AUTO / NONE keywords are dropped,
// because an explicit list replaces them). Used by the VIDEO button of the front-end ("add another PWAD / DEH").
// returns the new length of 'out' (> 0), -1 = already listed (case-insensitive), -2 = the list already holds 'max' files, -3 = 'out' too small
static int sel_cfg_add(const char *old, int oldlen, const char *fn, int max, char *out, int outmax) {
    int i = 0, n = 0, count = 0, k; char tok[SEL_PATH];
    while (oldlen > 0 && sel_line(old, oldlen, &i, tok, (int)sizeof tok)) {
        if (sel_ieq(tok, "AUTO") || sel_ieq(tok, "NONE")) continue;
        if (sel_ieq(tok, fn)) return -1;
        for (k = 0; tok[k]; k++) { if (n + 2 >= outmax) return -3; out[n++] = tok[k]; }
        out[n++] = '\n'; count++;
    }
    if (count >= max) return -2;
    for (k = 0; fn[k]; k++) { if (n + 2 >= outmax) return -3; out[n++] = fn[k]; }
    out[n++] = '\n'; out[n] = 0;
    return n;
}

static void sel_resolve(sel_t *s) {
    char buf[330], tok[76], full[SEL_PATH]; int len, i, p, k, none = 0;
    s->iwad[0] = 0; s->iwad_src = SEL_SRC_NONE; s->npwad = 0; s->ndeh = 0; s->deh_src = SEL_SRC_NONE; s->deh_off = 0; s->nnote = 0;
    // ---- IWAD
    len = SEL_READ("DOOMWAD.CFG", buf, 60);
    if (len > 0) {
        int w = 0; i = 0;
        while (i < len && (unsigned char)buf[i] <= ' ') i++;
        while (i < len && (unsigned char)buf[i] > ' ' && w < 70) tok[w++] = buf[i++];          // first word (the old format: names have no blanks)
        tok[w] = 0;
        sel_full(full, tok);
        if (w && SEL_EXISTS(full)) { sel_full(s->iwad, tok); s->iwad_src = SEL_SRC_CHOSEN; SEL_LOG("WAD from DOOMWAD.CFG:"); SEL_LOG(s->iwad); }
        else if (w) sel_note(s, "DOOMWAD.CFG names a missing WAD: ", tok);
    }
    if (!s->iwad[0])
        for (k = 0; sel_iwad_names[k]; k++)
        { sel_full(full, sel_iwad_names[k]); if (SEL_EXISTS(full)) { sel_full(s->iwad, sel_iwad_names[k]); s->iwad_src = SEL_SRC_AUTO; break; } }
    // ---- PWADs
    len = SEL_READ("DOOMPWAD.CFG", buf, (int)sizeof buf - 1);
    i = 0;
    while (len > 0 && s->npwad < SEL_MAX_PWAD && sel_line(buf, len, &i, tok, (int)sizeof tok)) {
        sel_full(full, tok);
        if (!SEL_EXISTS(full)) { sel_note(s, "PWAD not on the card - skipped: ", tok); continue; }
        sel_full(s->pwad[s->npwad], tok); s->npwad++;
    }
    // ---- DEH
    len = SEL_READ("DOOMDEH.CFG", buf, (int)sizeof buf - 1);
    i = 0;
    while (len > 0 && s->ndeh < SEL_MAX_DEH && sel_line(buf, len, &i, tok, (int)sizeof tok)) {
        int dup = 0;
        if (sel_ieq(tok, "AUTO")) continue;
        if (sel_ieq(tok, "NONE")) { none = 1; break; }
        sel_full(full, tok);
        if (!SEL_EXISTS(full)) { sel_note(s, "DEH not on the card - skipped: ", tok); continue; }
        for (k = 0; k < s->ndeh; k++) if (sel_streq(s->deh[k], full)) dup = 1;
        if (!dup) { for (k = 0; full[k]; k++) s->deh[s->ndeh][k] = full[k]; s->deh[s->ndeh][k] = 0; s->ndeh++; }
    }
    if (none) { s->ndeh = 0; s->deh_off = 1; return; }
    if (s->ndeh) s->deh_src = SEL_SRC_CHOSEN;
    for (p = 0; p < s->npwad && s->ndeh < SEL_MAX_DEH; p++) {         // NAME.WAD -> NAME.DEH / NAME.BEX beside it
        static const char *const ext[] = { ".DEH", ".deh", ".BEX", ".bex", 0 };
        char cand[SEL_PATH]; int n = 0, dot = -1, e, q, dup;
        while (s->pwad[p][n] && n < SEL_PATH - 6) { if (s->pwad[p][n] == '.') dot = n; if (s->pwad[p][n] == '/') dot = -1; n++; }
        if (dot < 0) continue;
        for (e = 0; ext[e]; e++) {
            for (q = 0; q < dot; q++) cand[q] = s->pwad[p][q];
            for (q = 0; ext[e][q]; q++) cand[dot + q] = ext[e][q];
            cand[dot + q] = 0;
            if (!SEL_EXISTS(cand)) continue;
            dup = 0; for (k = 0; k < s->ndeh; k++) if (sel_streq(s->deh[k], cand)) dup = 1;
            if (!dup) { for (k = 0; cand[k]; k++) s->deh[s->ndeh][k] = cand[k]; s->deh[s->ndeh][k] = 0; s->ndeh++; if (!s->deh_src) s->deh_src = SEL_SRC_AUTO; }
            break;
        }
    }
}
#endif
