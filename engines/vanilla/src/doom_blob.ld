/* DOOM blob: flat image linked to run from the ELPH135 raw buffer, CACHED alias.
   raw_cached measured (doom_probe.c) at ~0x02F95130 (hook_raw_image_addr() & ~0x40000000).
   Link at 0x02FA0000: ~44KB into the buffer for headroom, same margin pattern as the SD1000
   port (which linked ~62KB into its buffer at 0x00E80000). Must match gui_doom.c's BLOB_ADDR.
   Running CACHED (not the raw uncached alias) is required for playable speed - see the SD1000
   port's PORT-NOTES.md (a separate project, not in this repository) ("THE SPEED WIN = run CACHED"). Launcher cleans D-cache + invalidates I-cache
   before jumping here so the CPU fetches the freshly written code.
   doom_main (.text.entry) sits first = at the load address; launcher reads word0 = entry. */
ENTRY(doom_main)
SECTIONS {
  . = 0x02FA0000;
  .text : {
    LONG(doom_main);     /* word0 = entry address; launcher reads + jumps it */
    LONG(_blob_end);     /* word1 = end of blob (incl bss) = start of the zone arena */
    *(.text.entry)
    *(.text*)
    *(.glue_7) *(.glue_7t)
    *(.rodata*)
  }
  . = ALIGN(8);
  .data : { *(.data*) *(.got) *(.got.plt) }
  . = ALIGN(8);
  __bss_start = .;
  .bss : { *(.bss*) *(COMMON) }
  . = ALIGN(8);
  __bss_end = .;
  _blob_end = .;
  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) *(.comment) }
}
