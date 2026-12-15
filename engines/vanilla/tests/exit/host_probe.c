#include "doomdef.h"
#include "doomstat.h"
#include "d_player.h"
#include "d_items.h"
#include "info.h"
#include "p_pspr.h"
void A_Light0();
int host_ammo(int i) { return players[consoleplayer].ammo[i]; }
int host_maxammo(int i) { return players[consoleplayer].maxammo[i]; }
int host_weaponowned(int i) { return players[consoleplayer].weaponowned[i]; }
int host_readyweapon(void) { return players[consoleplayer].readyweapon; }
int host_health(void) { return players[consoleplayer].health; }
static unsigned fnv(unsigned h, const void *p, unsigned n) { const unsigned char *b = p; while (n--) { h ^= *b++; h *= 16777619u; } return h; }
unsigned host_deh_hash(void) {          // fingerprint of everything a DEHACKED patch can change
    unsigned h = 2166136261u; int i;
    for (i = 0; i < NUMMOBJTYPES; i++) h = fnv(h, &mobjinfo[i], sizeof(mobjinfo_t));
    for (i = 0; i < NUMSTATES; i++) {                    // field by field; code pointers as offsets (ASLR changes absolute addresses)
        long act = states[i].action.acv ? (long)((char *)states[i].action.acv - (char *)A_Light0) : 0;
        h = fnv(h, &states[i].sprite, sizeof(states[i].sprite)); h = fnv(h, &states[i].frame, sizeof(states[i].frame));
        h = fnv(h, &states[i].tics, sizeof(states[i].tics)); h = fnv(h, &act, sizeof(act));
        h = fnv(h, &states[i].nextstate, sizeof(states[i].nextstate)); h = fnv(h, &states[i].misc1, sizeof(states[i].misc1)); h = fnv(h, &states[i].misc2, sizeof(states[i].misc2));
    }
    for (i = 0; i < NUMWEAPONS; i++) h = fnv(h, &weaponinfo[i], sizeof(weaponinfo_t));
    h = fnv(h, "x", 1);
    return h;
}
