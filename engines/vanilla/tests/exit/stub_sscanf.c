#include <unistd.h>
static int n;
int __isoc99_sscanf(const char *s, const char *f, ...) { (void)s; if (n++ < 3) { write(2, "[STUB sscanf called: ", 21); write(2, f, __builtin_strlen(f)); write(2, "]\n", 2); } return 0; }
