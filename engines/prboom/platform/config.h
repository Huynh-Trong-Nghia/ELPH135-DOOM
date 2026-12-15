/* Minimal config.h for the PrBoom 2.5.0 port to the Canon ELPH 135 CHDK blob (software renderer, 8-bit, no network, no GL, no SDL). */
#define PACKAGE "prboom"
#define VERSION "2.5.0"
#define PACKAGE_VERSION "2.5.0"
#define HAVE_SNPRINTF 1
#define HAVE_VSNPRINTF 1
#define HAVE_UNISTD_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDINT_H 1
#define HAVE_STRINGS_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_GETOPT 1
#define DOGS 1
#define PRBOOM_HOME_DIR "."
#define DOOMWADDIR "."
#define SIZEOF_INT 4
#define SIZEOF_LONG 4
#define SIZEOF_LONG_LONG 8
#define SIZEOF_SHORT 2
#define PATH_MAX 128   /* CHDK PORT: newlib's 4096 made ~20 local path buffers 4 KB each on a small task stack; card paths are short (A/WADS/NAME.WAD) */
#define PACKEDATTR __attribute__((packed))
#define STDC_HEADERS 1
#define stricmp strcasecmp
#define strnicmp strncasecmp
/* ZONEIDCHECK / SIMPLECHECKS left off: smaller blocks, less CPU */
