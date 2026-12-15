// sscanf for the DOOM blob.
// The blob avoids newlib's scanf (locale machinery; same reason printf is replaced in doom_printf.c). The old stub here returned 0 for every
// call, which silently broke everything that parses text with sscanf: above all DEHACKED patches ("Thing %i", "Frame %i", "Ammo %i",
// "%19s" for the section name ...) - the patch was "loaded" and nothing in it was applied - and numeric config values.
// Supported: whitespace and literal matching, %% , %d %i %u %x %X %o (hh h l ll), %s %c, field width, assignment suppression (*).
#include <stdarg.h>
#include <stddef.h>
#include <limits.h>

static int sc_space(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
static int sc_digit(int c) { if (c >= '0' && c <= '9') return c - '0'; if (c >= 'a' && c <= 'f') return c - 'a' + 10; if (c >= 'A' && c <= 'F') return c - 'A' + 10; return 99; }

int vsscanf(const char *s, const char *f, va_list ap) {
    const char *p = s;
    int assigned = 0;
    while (*f) {
        int suppress = 0, width = 0, size = 0, k;
        char conv;
        if (sc_space((unsigned char)*f)) { while (sc_space((unsigned char)*p)) p++; f++; continue; }
        if (*f != '%') {                                            // literal character
            if (*p != *f) return (*p == 0 && assigned == 0) ? -1 : assigned;
            p++; f++; continue;
        }
        f++;
        if (*f == '%') { while (sc_space((unsigned char)*p)) p++; if (*p != '%') return (*p == 0 && assigned == 0) ? -1 : assigned; p++; f++; continue; }
        if (*f == '*') { suppress = 1; f++; }
        while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
        if (*f == 'h') { f++; size = -1; if (*f == 'h') { f++; size = -2; } }
        else if (*f == 'l') { f++; size = 1; if (*f == 'l') { f++; size = 2; } }
        conv = *f++;
        if (!conv) break;
        if (conv != 'c') while (sc_space((unsigned char)*p)) p++;
        if (*p == 0) return assigned ? assigned : -1;               // input ended before this conversion
        switch (conv) {
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': {
            int base = (conv == 'd' || conv == 'u') ? 10 : (conv == 'o') ? 8 : (conv == 'i') ? 0 : 16;
            int maxw = width ? width : INT_MAX, neg = 0, n = 0;
            unsigned long long v = 0;
            if ((*p == '-' || *p == '+') && maxw > 1) { neg = (*p == '-'); p++; maxw--; }
            if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && sc_digit((unsigned char)p[2]) < 16 && maxw >= 3) { p += 2; maxw -= 2; base = 16; }
            else if (base == 0) base = (p[0] == '0') ? 8 : 10;
            while (maxw > 0 && sc_digit((unsigned char)*p) < base) { v = v * (unsigned)base + (unsigned)sc_digit((unsigned char)*p); p++; n++; maxw--; }
            if (!n) return assigned;                                // matching failure
            if (neg) v = (unsigned long long)(-(long long)v);
            if (!suppress) {
                if (size == -2) *va_arg(ap, signed char *) = (signed char)v;
                else if (size == -1) *va_arg(ap, short *) = (short)v;
                else if (size == 2) *va_arg(ap, long long *) = (long long)v;
                else if (size == 1) *va_arg(ap, long *) = (long)v;
                else *va_arg(ap, int *) = (int)v;
                assigned++;
            }
            break;
        }
        case 's': {
            char *d = suppress ? NULL : va_arg(ap, char *);
            k = 0;
            while (*p && !sc_space((unsigned char)*p) && (width == 0 || k < width)) { if (d) d[k] = *p; p++; k++; }
            if (d) { d[k] = 0; assigned++; }
            break;
        }
        case 'c': {
            char *d = suppress ? NULL : va_arg(ap, char *);
            int w = width ? width : 1;
            for (k = 0; k < w; k++) { if (!*p) return assigned ? assigned : -1; if (d) d[k] = *p; p++; }
            if (d) assigned++;
            break;
        }
        default:
            return assigned;                                        // unsupported conversion
        }
    }
    return assigned;
}

int sscanf(const char *s, const char *f, ...) { va_list ap; int r; va_start(ap, f); r = vsscanf(s, f, ap); va_end(ap); return r; }
