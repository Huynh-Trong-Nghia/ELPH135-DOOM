// Differential test: the blob's sscanf (src/doom_scanf.c) against the C library's, on the formats the engine and DEHACKED really use
// plus edge cases. gcc engines/vanilla/tests/scanf_test.c -o st && ./st
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#define sscanf  blob_sscanf
#define vsscanf blob_vsscanf
#include "../src/doom_scanf.c"
#undef sscanf
#undef vsscanf
static int fails, total;
#define CHK(cond, ...) do { total++; if (!(cond)) { fails++; printf("  [FAIL] " __VA_ARGS__); printf("\n"); } } while (0)

// one int
static void t_i(const char *fmt, const char *in) {
    int a = -77, b = -77, ra, rb; ra = sscanf(in, fmt, &a); rb = blob_sscanf(in, fmt, &b);
    CHK(ra == rb && (ra < 1 || a == b), "'%s' on '%s': libc %d/%d  blob %d/%d", fmt, in, ra, a, rb, b);
}
// two ints
static void t_ii(const char *fmt, const char *in) {
    int a = -77, b = -77, c = -77, d = -77, ra, rb; ra = sscanf(in, fmt, &a, &b); rb = blob_sscanf(in, fmt, &c, &d);
    CHK(ra == rb && (ra < 1 || a == c) && (ra < 2 || b == d), "'%s' on '%s': libc %d/%d,%d  blob %d/%d,%d", fmt, in, ra, a, b, rb, c, d);
}
// one string
static void t_s(const char *fmt, const char *in) {
    char a[96] = "UNSET", b[96] = "UNSET"; int ra = sscanf(in, fmt, a), rb = blob_sscanf(in, fmt, b);
    CHK(ra == rb && (ra < 1 || !strcmp(a, b)), "'%s' on '%s': libc %d/'%s'  blob %d/'%s'", fmt, in, ra, a, rb, b);
}
// "Pointer %*i (%*s %i)"
static void t_ptr(const char *fmt, const char *in) {
    int a = -77, b = -77, ra = sscanf(in, fmt, &a), rb = blob_sscanf(in, fmt, &b);
    CHK(ra == rb && (ra < 1 || a == b), "'%s' on '%s': libc %d/%d  blob %d/%d", fmt, in, ra, a, rb, b);
}
int main(void) {
    static const char *ints[] = { "0", "5", "-42", "+7", "  17", "\t8", "0x1F", "0X1f", "077", "08", "12abc", "abc", "", " ", "1 2", "99999", "-0", "0x", "0xg", "2147483647", "-2147483647", "1,2", "3)" };
    static const char *ifmts[] = { "%i", "%d", "%x", "%o", "%u", " %d", " 0x%x", " 0X%x", " 0%o", "%3d", "%2i", "Thing %i", "Frame %i", "Ammo %i", "Weapon %i", "Sound %i", "Frame %d" };
    static const char *deh[] = { "Thing 3 (Sargeant)", "Thing 0", "Thing", "Thing x", "Frame 12", "Frame 0x10", "Ammo 2", "Weapon 4 (Chaingun)", "Sound 100", "Frame   7", "Thing\t5", "thing 5" };
    static const char *strs[] = { "[STRINGS]", "Thing", "Thing 3", "   Misc 0", "", "  ", "averyveryverylongsectionnamethatexceedsthewidth", "x", "a\tb" };
    static const char *sfmts[] = { "%s", "%9s", "%19s", "%79s", "%1s" };
    unsigned i, j;
    for (i = 0; i < sizeof ifmts / sizeof *ifmts; i++) for (j = 0; j < sizeof ints / sizeof *ints; j++) t_i(ifmts[i], ints[j]);
    for (i = 0; i < sizeof ifmts / sizeof *ifmts; i++) for (j = 0; j < sizeof deh / sizeof *deh; j++) t_i(ifmts[i], deh[j]);
    for (i = 0; i < sizeof sfmts / sizeof *sfmts; i++) for (j = 0; j < sizeof strs / sizeof *strs; j++) t_s(sfmts[i], strs[j]);
    t_ii("Text %i %i", "Text 12 7"); t_ii("Text %i %i", "Text 12"); t_ii("Text %i %i", "Text"); t_ii("%d,%d", "3,4"); t_ii("%d %d", " 3   4"); t_ii("%d:%d", "3;4"); t_ii("%i %i", "0x10 010");
    t_ptr("Pointer %*i (%*s %i)", "Pointer 0 (Frame 4)"); t_ptr("Pointer %*i (%*s %i)", "Pointer 12 (Frame 345)"); t_ptr("Pointer %*i (%*s %i)", "Pointer 3 (Frame x)");
    t_ptr("Pointer %*i (%*s %i)", "Pointer 3"); t_ptr("Pointer %*i (%*s %i)", "Pointer 3 (Frame"); t_ptr("%*s %i", "skip 5"); t_ptr("%*d%d", "12 9");
    { char a[8] = "", b[8] = ""; int ra = sscanf("abc", "%c%c", a, a + 1), rb = blob_sscanf("abc", "%c%c", b, b + 1); CHK(ra == rb && a[0] == b[0] && a[1] == b[1], "%%c %%c"); }
    { long la = 0, lb = 0; short sa = 0, sb = 0; sscanf("-123456 -7", "%ld %hd", &la, &sa); blob_sscanf("-123456 -7", "%ld %hd", &lb, &sb); CHK(la == lb && sa == sb, "%%ld %%hd"); }
    { int a = 0, b = 0; int ra = sscanf("50%", "%d%%", &a), rb = blob_sscanf("50%", "%d%%", &b); CHK(ra == rb && a == b, "percent literal"); }
    printf("%s: %d checks, %d failing\n", fails ? "SSCANF TEST FAILED" : "ALL SSCANF TESTS PASSED", total, fails);
    return fails != 0;
}
