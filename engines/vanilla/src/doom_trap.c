// CPU FAULT TRAP for the DOOM blob (Canon PowerShot ELPH135 / IXUS 145, firmware 1.00c).
//
// Without this, any wild pointer / bad function pointer / garbage in a savegame or WAD makes the ARM946 raise a DATA ABORT (or PREFETCH ABORT /
// UNDEFINED INSTRUCTION). Canon's handler saves the registers and reboots the camera: "sap nguon", no chance for the launcher to say "DOOM stopped".
//
// WHAT THE FIRMWARE DOES (read in PRIMARY_ixus145_100c.BIN, base 0xFF810000):
//   0xFF82043C  vector table (8 x 'ldr pc,[pc,#0x14]' + 6 handler pointers), copied at boot to RAM address 0 -> it is writable RAM:
//                 0x04 undef   -> ptr at 0x20 = 0xFF82065C
//                 0x0C prefetch-> ptr at 0x28 = 0xFF820670
//                 0x10 data abt-> ptr at 0x2C = 0xFF820688
//   0xFF820688  Canon data-abort handler: saves r0-r12 and the PC to a RAM area (0xF4A0), switches to SVC mode on its own stack, jumps to 0xFF820CC4.
// WHAT WE DO: overwrite those three pointers (RAM[0x20], [0x28], [0x2C]) with our stubs while the game runs, and put them back when DOOM ends.
// A stub only takes over when ALL of these hold, otherwise it jumps to Canon's original handler with every register untouched (same behaviour as before):
//   * the game loop is armed (trap_armed, set by doom_main),
//   * the faulting code was running in SVC mode (that is how DryOS runs its tasks),
//   * the task stack pointer lies within a small window around doom_main's own stack (so the fault is in OUR task, never in another firmware task).
// Then it switches to SVC mode (the task's own stack is intact) and longjmp()s back into doom_main(), which logs
// "DOOM crashed: data abort at PC=..." and returns an error to the launcher -> "DOOM stopped" instead of a power-off.
// Only installed when the vector table has exactly the layout above (checked); Settings -> CPU fault trap: OFF (pause menu) disables it.
#include <stdint.h>
#include "doom_chdk_abi.h"

// private stack for the abort/undef mode (the firmware's own is not valid to use): 384 bytes, defined in the asm block at the end (label trap_stack_top)
volatile unsigned trap_armed = 0;                         // 1 while the game loop runs
unsigned trap_sp_lo = 0, trap_sp_hi = 0;                  // accepted window for the faulting task's SP
volatile unsigned trap_type = 0, trap_pc = 0, trap_spsr = 0, trap_sp = 0;      // what was caught (type: 4 undef, 0xC prefetch, 0x10 data abort)
static volatile int trap_installed = 0;
static unsigned orig_undef, orig_pref, orig_dabt;

#define CANON_UNDEF_H  0xFF82065Cu
#define CANON_PREF_H   0xFF820670u
#define CANON_DABT_H   0xFF820688u
#define VEC_INSN       0xE59FF014u                       // ldr pc,[pc,#0x14]

extern void trap_stub_undef(void), trap_stub_pref(void), trap_stub_dabt(void);
extern void doom_fault_longjmp(void);                     // doomgeneric_chdk.c

// ---- what the faulting instruction was trying to touch (the ARM946E-S has no fault address register) ----
// The stub saves r4-r11 in trap_regs[4..11] and the frame pointer (r0-r3,r12,lr) in trap_frame_ptr. For a DATA ABORT we decode the instruction at PC
// (LDR/STR, LDRH/STRH/LDRSB/LDRSH, LDM/STM) and compute base +/- offset from those registers. r14 of the task is not captured: if it is the base, ADDR is unknown.
volatile unsigned trap_regs[16];
volatile unsigned trap_frame_ptr = 0;
volatile unsigned trap_addr = 0xFFFFFFFFu, trap_insn = 0, trap_guard_hit = 0;
static unsigned g_gplan_base;                    // defined below (MPU guard)
static volatile unsigned g_gactive;

#ifndef DABT_RAM_LIMIT
#define DABT_RAM_LIMIT 0x08000000u                       /* the camera's RAM region (region 2 = 128 MB): PC outside it cannot be read safely */
#endif
static unsigned dabt_effective_addr(unsigned pc, unsigned sp_svc, unsigned *insn_out) {
    unsigned r[16], w, rn, off, a, i;
    const unsigned *fr = (const unsigned *)trap_frame_ptr;
    *insn_out = 0;
    if ((pc & 3u) || pc >= DABT_RAM_LIMIT || !fr) return 0xFFFFFFFFu;
    for (i = 4; i <= 11; i++) r[i] = trap_regs[i];
    for (i = 0; i < 4; i++) r[i] = fr[i];
    r[12] = fr[4]; r[13] = sp_svc; r[14] = 0xFFFFFFFFu; r[15] = pc + 8;
    w = *(const unsigned *)pc;
    *insn_out = w;
    rn = (w >> 16) & 15u;
    if (rn == 14u) return 0xFFFFFFFFu;
    if (((w >> 26) & 3u) == 1u) {                                              // LDR/STR/LDRB/STRB
        if (!((w >> 25) & 1u)) off = w & 0xFFFu;
        else {                                                                 // register offset with immediate shift
            unsigned rm = w & 15u, sh = (w >> 7) & 31u, ty = (w >> 5) & 3u, v = r[rm];
            if (rm == 14u) return 0xFFFFFFFFu;
            if (ty == 0) off = v << sh; else if (ty == 1) off = sh ? v >> sh : 0; else if (ty == 2) off = sh ? (unsigned)((int)v >> sh) : (unsigned)((int)v >> 31); else off = sh ? ((v >> sh) | (v << (32 - sh))) : v;
        }
        a = r[rn];
        if ((w >> 24) & 1u) a = ((w >> 23) & 1u) ? a + off : a - off;          // pre-indexed (P=1); post-indexed accesses r[rn] itself
        return a;
    }
    if ((w & 0x0E000090u) == 0x00000090u && (w & 0x60u)) {                     // LDRH/STRH/LDRSB/LDRSH
        if ((w >> 22) & 1u) off = ((w >> 4) & 0xF0u) | (w & 15u);
        else { if ((w & 15u) == 14u) return 0xFFFFFFFFu; off = r[w & 15u]; }
        a = r[rn];
        if ((w >> 24) & 1u) a = ((w >> 23) & 1u) ? a + off : a - off;
        return a;
    }
    if (((w >> 25) & 7u) == 4u) return r[rn];                                  // LDM/STM: the base register (the block starts at or near it)
    return 0xFFFFFFFFu;
}

// one line for the log: "DOOM crashed: data abort at PC=.. ADDR=.. INSN=.. [MPU GUARD PAGE HIT] (see DOOMLAST.TXT...)". m needs >= 200 bytes.
void trap_describe(char *m, int cap) {
    static const char hx[] = "0123456789ABCDEF";
    const char *w = trap_type == 0x10 ? "DOOM crashed: data abort at PC=" : (trap_type == 0xC ? "DOOM crashed: prefetch abort at PC=" : "DOOM crashed: undefined instruction at PC=");
    int q = 0, k;
    unsigned v;
    #define PUTS(str) do { const char *t_ = (str); while (*t_ && q < cap - 1) m[q++] = *t_++; } while (0)
    #define PUTH(val) do { v = (val); for (k = 28; k >= 0 && q < cap - 1; k -= 4) m[q++] = hx[(v >> k) & 15]; } while (0)
    PUTS(w); PUTH(trap_pc);
    if (trap_type == 0x10) {
        PUTS(" ADDR="); if (trap_addr == 0xFFFFFFFFu) PUTS("????????"); else PUTH(trap_addr);
        PUTS(" INSN="); PUTH(trap_insn);
        if (trap_guard_hit) PUTS(" [MPU GUARD PAGE HIT]");
    }
    PUTS(" (see DOOMLAST.TXT; bad savegame/WAD?)");
    m[q] = 0;
    #undef PUTS
    #undef PUTH
}

// called in ABT/UND mode on trap_stack with IRQs off: 0 = "ours, recover", else = address of Canon's handler to chain to
unsigned trap_decide(unsigned pc, unsigned type, unsigned spsr, unsigned sp_svc) {
    unsigned chain = type == 0x10 ? orig_dabt : (type == 0xC ? orig_pref : orig_undef);
    if (!trap_installed || !chain) return CANON_DABT_H;                      // cannot happen; be safe
    if (trap_armed && (spsr & 0x1Fu) == 0x13u && sp_svc >= trap_sp_lo && sp_svc <= trap_sp_hi) {
        trap_armed = 0; trap_type = type; trap_pc = pc; trap_spsr = spsr; trap_sp = sp_svc;
        trap_addr = 0xFFFFFFFFu; trap_insn = 0; trap_guard_hit = 0;
        if (type == 0x10) {
            unsigned ins;
            trap_addr = dabt_effective_addr(pc, sp_svc, &ins); trap_insn = ins;
            if (g_gactive && trap_addr != 0xFFFFFFFFu && trap_addr >= g_gplan_base && trap_addr < g_gplan_base + 0x1000u) trap_guard_hit = 1;
        }
        return 0;
    }
    return chain;
}
// called in SVC mode on the task's own stack, IRQs off: re-enable interrupts as they were, then unwind into doom_main()
void trap_recover(void) {
    unsigned cpsr = 0x13u | (trap_spsr & 0xC0u);
#ifdef __arm__
    __asm__ volatile("msr cpsr_c, %0" :: "r"(cpsr) : "memory");
#else
    (void)cpsr;
#endif
    doom_fault_longjmp();
    for (;;) {}
}

// install: only on the exact firmware layout this was written for. returns 1 if active.
int trap_install(unsigned sp_now) {
    volatile unsigned *v = (volatile unsigned *)0;
    if (trap_installed) return 1;
    if (v[1] != VEC_INSN || v[3] != VEC_INSN || v[4] != VEC_INSN) return 0;                      // 0x04, 0x0C, 0x10: the expected vector instructions
    if (v[0x20 / 4] != CANON_UNDEF_H || v[0x28 / 4] != CANON_PREF_H || v[0x2C / 4] != CANON_DABT_H) return 0;   // and Canon's handlers
    orig_undef = v[0x20 / 4]; orig_pref = v[0x28 / 4]; orig_dabt = v[0x2C / 4];
    trap_sp_hi = sp_now + 0x80u; trap_sp_lo = sp_now - 0x4000u;                                    // 16 KB below doom_main's frame
    trap_installed = 1;                                                                           // before the pointers change
    v[0x20 / 4] = (unsigned)trap_stub_undef; v[0x28 / 4] = (unsigned)trap_stub_pref; v[0x2C / 4] = (unsigned)trap_stub_dabt;
    if (v[0x20 / 4] != (unsigned)trap_stub_undef || v[0x28 / 4] != (unsigned)trap_stub_pref || v[0x2C / 4] != (unsigned)trap_stub_dabt) {   // read-back: not writable?
        v[0x20 / 4] = orig_undef; v[0x28 / 4] = orig_pref; v[0x2C / 4] = orig_dabt; trap_installed = 0; return 0;
    }
    return 1;
}
static void mpu_guard_disable(void);
void trap_remove(void) {                                  // MUST run before the blob's memory is reused (every exit path of doom_main)
    volatile unsigned *v = (volatile unsigned *)0;
    trap_armed = 0;
    mpu_guard_disable();                                  // the guard page goes back to Canon first (it is inside the raw buffer)
    if (!trap_installed) return;
    v[0x20 / 4] = orig_undef; v[0x28 / 4] = orig_pref; v[0x2C / 4] = orig_dabt;
    trap_installed = 0;
}

// SELF-TEST (A/DOOMTRAP.TEST on the card): executes a deliberately undefined ARM instruction. With the trap working the game stops with
// "DOOM crashed: undefined instruction at PC=..." and returns to the launcher; without it the camera would crash. Undefined instruction = the one fault that is deterministic on any CPU.
void trap_selftest(void) {
#ifdef __arm__
    __asm__ volatile(".word 0xE7F000F0");
#endif
}


// ---------------------------------------------------------------------------------------------------------------------------------------------
// MPU GUARD PAGE (optional: pause menu -> Settings -> MPU guard: TOP of arena / after .bss)
//
// The ARM946E-S has a Memory Protection Unit with 8 regions (CP15 c6). Canon's firmware programs regions 0..5 at boot (FF820030..FF820058: 0 = 2 GB no access
// background, 1 = C0000000/16 MB, 2 = 00000000/128 MB RAM full access, 3 = 40000000/128 MB uncached alias, 4 = 80000000/4 KB TCM, 5 = FF800000/8 MB ROM) and
// permissions c5 ext = 0x3333330. Reading the WHOLE of PRIMARY_ixus145_100c.BIN, the only writes to c6 are those 7 + 6 MCRs (FF810674.. in the RomStarter,
// FF820034.. in the main boot): REGION 7 IS NEVER PROGRAMMED, so it is free. Higher region number wins when regions overlap, so region 7 can carve a hole
// with different permissions out of the RAM region 2.
//
// We use it for ONE 4 KB (minimum size) page with "no access" for data AND instructions (c5 ext nibble 7 = 0), in OUR OWN memory:
//   mode 1 (TOP): the last 4 KB of the DOOM arena. A heap / zone overrun that runs off the end of the arena (it would silently scribble over the audio buffer
//                 or whatever Canon keeps above the raw buffer) now raises a DATA ABORT on the first byte past the end -> existing trap -> "DOOM crashed: data abort at PC=..."
//   mode 2 (LOW): the first 4 KB-aligned page after the blob's .bss. Catches a runaway write that runs off the end of the last .bss array, and a heap underrun
//                 from the first block.
// The arena is shrunk by the guard BEFORE any allocator sees it (mpu_guard_plan), so the guard page is never handed out.
// What it does NOT do: it does not protect the individual blocks inside the heap (use pb_alloc/zone canaries for that), the task stack (the stack belongs to
// DryOS) or the blob's code (one region only). There is no fault address register on the ARM946E-S: the PC in the message is the instruction that overran
// (arm-none-eabi-addr2line -f -e obj/doomboom.elf <PC>  /  the .map file).
// Safety: only enabled when (a) the CPU fault trap is installed, (b) the MPU is on, (c) region 2 still reads back as Canon's 0x35, (d) region 7 is still disabled,
// (e) the guard lies fully inside region 2, (f) region 7 reads back what we wrote (else everything is rolled back). trap_remove() always switches it off first.
// ---------------------------------------------------------------------------------------------------------------------------------------------
#define GUARD_SIZE    0x1000u
#define GUARD_REG     (0x17u)                                    // size field 11 -> 2^12 = 4 KB, enable bit 0 (same encoding as Canon's region 4: 0x80000017)
static unsigned g_gplan_base = 0;                                // planned guard page (0 = none planned)
static unsigned g_gplan_mode = 0;
static volatile unsigned g_gactive = 0;
static unsigned g_gold_dap, g_gold_iap;
static char g_ginfo[64];

#ifdef __arm__
static inline unsigned irq_off(void)       { unsigned o, t; __asm__ volatile("mrs %0, cpsr\n\torr %1, %0, #0x80\n\tmsr cpsr_c, %1" : "=&r"(o), "=&r"(t) :: "memory"); return o; }
static inline void     irq_restore(unsigned o) { __asm__ volatile("msr cpsr_c, %0" :: "r"(o) : "memory"); }
static inline unsigned rd_ctrl(void)       { unsigned v; __asm__ volatile("mrc p15, 0, %0, c1, c0, 0" : "=r"(v)); return v; }
static inline unsigned rd_reg2(void)       { unsigned v; __asm__ volatile("mrc p15, 0, %0, c6, c2, 0" : "=r"(v)); return v; }
static inline unsigned rd_reg7(void)       { unsigned v; __asm__ volatile("mrc p15, 0, %0, c6, c7, 0" : "=r"(v)); return v; }
static inline void     wr_reg7(unsigned v) { __asm__ volatile("mcr p15, 0, %0, c6, c7, 0" :: "r"(v) : "memory"); }
static inline unsigned rd_dap(void)        { unsigned v; __asm__ volatile("mrc p15, 0, %0, c5, c0, 2" : "=r"(v)); return v; }
static inline unsigned rd_iap(void)        { unsigned v; __asm__ volatile("mrc p15, 0, %0, c5, c0, 3" : "=r"(v)); return v; }
static inline void     wr_dap(unsigned v)  { __asm__ volatile("mcr p15, 0, %0, c5, c0, 2" :: "r"(v) : "memory"); }
static inline void     wr_iap(unsigned v)  { __asm__ volatile("mcr p15, 0, %0, c5, c0, 3" :: "r"(v) : "memory"); }
static inline void     drain_wb(void)      { unsigned z = 0; __asm__ volatile("mcr p15, 0, %0, c7, c10, 4" :: "r"(z) : "memory"); }
#endif

static void ginfo_set(const char *a, unsigned addr, int with_addr) {
    static const char hx[] = "0123456789ABCDEF"; int q = 0, k;
    while (*a && q < 40) g_ginfo[q++] = *a++;
    if (with_addr) { g_ginfo[q++] = '0'; g_ginfo[q++] = 'x'; for (k = 28; k >= 0; k -= 4) g_ginfo[q++] = hx[(addr >> k) & 15]; }
    g_ginfo[q] = 0;
}
const char *mpu_guard_info(void) { return g_ginfo; }

// mode: 0 = off, 1 = TOP of the arena, 2 = LOW (after the blob). Carves the guard page out of cb->arena / cb->arena_size. Call BEFORE the allocator is initialised.
// Pure arithmetic, touches no hardware; safe even if the guard is never enabled (it just costs 4..8 KB of arena).
void mpu_guard_plan(doom_cb_t *cb, int mode) {
    unsigned a = (unsigned)cb->arena, sz = cb->arena_size, gb;
    g_gplan_base = 0; g_gplan_mode = 0;
    if (mode != 1 && mode != 2) return;
    if (sz < 0x100000u) return;                                              // never on a tiny arena
    if (mode == 1) {
        gb = (a + sz - GUARD_SIZE) & ~(GUARD_SIZE - 1u);
        cb->arena_size = gb - a;                                              // allocator sees [a, gb)
    } else {
        gb = (a + GUARD_SIZE - 1u) & ~(GUARD_SIZE - 1u);
        cb->arena      = (char *)(gb + GUARD_SIZE);                           // allocator sees [gb+4K, old end)
        cb->arena_size = (a + sz) - (gb + GUARD_SIZE);
    }
    g_gplan_base = gb; g_gplan_mode = (unsigned)mode;
}

// returns 1 = guard active. Needs the CPU fault trap (otherwise a hit would be Canon's reboot, not a clean "DOOM stopped"). Message in mpu_guard_info().
int mpu_guard_enable(void) {
#ifdef __arm__
    unsigned o, dap, iap, want;
    if (!g_gplan_base)                      { ginfo_set("MPU guard: off", 0, 0); return 0; }
    if (g_gactive)                          return 1;
    if (!trap_installed)                    { ginfo_set("MPU guard: not enabled (needs the CPU fault trap)", 0, 0); return 0; }
    if (!(rd_ctrl() & 1u))                  { ginfo_set("MPU guard: not enabled (MPU is off)", 0, 0); return 0; }
    if (rd_reg2() != 0x35u)                 { ginfo_set("MPU guard: not enabled (region 2 is not Canon's 0x35)", 0, 0); return 0; }
    if (rd_reg7() & 1u)                     { ginfo_set("MPU guard: not enabled (region 7 already in use)", 0, 0); return 0; }
    if (g_gplan_base + GUARD_SIZE > 0x08000000u) { ginfo_set("MPU guard: not enabled (outside RAM region)", 0, 0); return 0; }
    want = g_gplan_base | GUARD_REG;
    o = irq_off();
    drain_wb();
    dap = rd_dap(); iap = rd_iap();
    g_gold_dap = dap; g_gold_iap = iap;
    wr_dap(dap & 0x0FFFFFFFu);                                               // region 7: no access (data)
    wr_iap(iap & 0x0FFFFFFFu);                                               //            no access (instruction fetch)
    wr_reg7(want);                                                           // base | 4 KB | enable
    if (rd_reg7() != want) { wr_reg7(0); wr_dap(dap); wr_iap(iap); irq_restore(o); ginfo_set("MPU guard: not enabled (region 7 did not stick)", 0, 0); return 0; }
    g_gactive = 1;
    irq_restore(o);
    ginfo_set(g_gplan_mode == 1 ? "MPU guard: ON (top of arena) 4 KB at " : "MPU guard: ON (after .bss) 4 KB at ", g_gplan_base, 1);
    return 1;
#else
    ginfo_set("MPU guard: not available (not an ARM build)", 0, 0);
    return 0;
#endif
}

static void mpu_guard_disable(void) {
#ifdef __arm__
    unsigned o, cd, ci;
    if (!g_gactive) return;
    o = irq_off();
    wr_reg7(0);                                                              // region 7 off first
    cd = rd_dap(); ci = rd_iap();
    wr_dap((cd & 0x0FFFFFFFu) | (g_gold_dap & 0xF0000000u));                 // give nibble 7 its old value back (leave the rest as it is now)
    wr_iap((ci & 0x0FFFFFFFu) | (g_gold_iap & 0xF0000000u));
    drain_wb();
    g_gactive = 0;
    irq_restore(o);
#endif
}

// SELF-TEST (A/DOOMGUARD.TEST): one word written into the guard page. Active guard => "DOOM crashed: data abort at PC=..." and back to the launcher.
// Inactive guard => the write goes to the planned page (which the allocator does not own), harmless.
void mpu_guard_selftest(void) {
    if (g_gplan_base) *(volatile unsigned *)g_gplan_base = 0xDEADBEEFu;
}

#ifdef __arm__
__asm__(
    ".arm\n"
    ".text\n"
    ".align 2\n"
    ".global trap_stub_dabt\n"
    "trap_stub_dabt:\n"
    "    ldr   sp, =trap_stack_top\n"
    "    stmfd sp!, {r0-r3, r12, lr}\n"
    "    sub   r0, lr, #8\n"               // data abort: lr = faulting instruction + 8
    "    mov   r1, #0x10\n"
    "    b     trap_common\n"
    ".global trap_stub_pref\n"
    "trap_stub_pref:\n"
    "    ldr   sp, =trap_stack_top\n"
    "    stmfd sp!, {r0-r3, r12, lr}\n"
    "    sub   r0, lr, #4\n"               // prefetch abort: lr = aborted instruction + 4
    "    mov   r1, #0xC\n"
    "    b     trap_common\n"
    ".global trap_stub_undef\n"
    "trap_stub_undef:\n"
    "    ldr   sp, =trap_stack_top\n"
    "    stmfd sp!, {r0-r3, r12, lr}\n"
    "    sub   r0, lr, #4\n"               // undefined instruction: lr = instruction + 4
    "    mov   r1, #0x4\n"
    "trap_common:\n"
    "    ldr   r12, =trap_regs+16\n"       // keep r4-r11 of the faulting context (r0-r3,r12 are in the frame on the stack)
    "    stmia r12, {r4-r11}\n"
    "    ldr   r12, =trap_frame_ptr\n"
    "    str   sp, [r12]\n"
    "    mrs   r2, spsr\n"
    "    mrs   r12, cpsr\n"                // remember our mode (abort or undef) with its I bit
    "    msr   cpsr_c, #0xD3\n"            // peek at SVC mode (IRQ+FIQ off) ...
    "    mov   r3, sp\n"                   // ... the interrupted task's stack pointer
    "    msr   cpsr_c, r12\n"              // and come back
    "    bl    trap_decide\n"              // r0 = 0: recover, else Canon's handler address
    "    cmp   r0, #0\n"
    "    beq   trap_go\n"
    "    str   r0, [sp, #-4]\n"            // chain: restore everything, then jump to Canon's handler
    "    ldmfd sp!, {r0-r3, r12, lr}\n"
    "    ldr   pc, [sp, #-28]\n"           // (the address we just parked 7 words below the restored sp)
    "trap_go:\n"
    "    msr   cpsr_c, #0xD3\n"            // SVC mode, interrupts still off
    "    ldr   pc, =trap_recover\n"
    ".ltorg\n"
    ".bss\n"
    ".align 3\n"
    "trap_stack_area:\n"
    "    .space 384\n"
    "trap_stack_top:\n"
    ".text\n"
);
#endif
