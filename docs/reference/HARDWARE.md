# What the firmware says about the hardware (IXUS145 / ELPH135, fw 100c)

Source: `PRIMARY_ixus145_100c.BIN` (8 MB ROM dump, base 0xFF810000) and its Ghidra C export. Method: (1) every 32-bit word that points into the register window
0xC0000000..0xC0FFFFFF, grouped by 64 KB block; (2) all printable strings (32 725 of them): source-file names, task names, error messages. A name in the firmware proves
that the *firmware has code for it*, not that this camera model *has* that part: the same firmware family code is shared between models (see "Probably not present").

## CPU and address map (certain: it is in the boot code)
* ONE ARM946E-S core (CP15 MPU + TCM set up at FF820030..). DIGIC 4+ (`DIGIC = 41` in CHDK's makefile.inc).
* MPU map: `0x00000000` RAM window 128 MB (cached) - `0x40000000` the same RAM, uncached alias - `0x80000000` 4 KB TCM - `0xC0000000` 16 MB hardware registers - `0xFF800000` ROM 8 MB.
  Region 6 (8 KB at 0xF8000) is set only by the RomStarter; region 7 is never touched (the MPU guard uses it, docs/reference/MPU-GUARD.md).
* **No GPU, no programmable DSP, no shader/3D code anywhere**: no driver, no string. The only "DSP" string is `CDSPARAMETER` (colour-processing parameters of the fixed-function image pipeline).

## Dedicated blocks inside the DIGIC (evidence = driver / handler / source names)
| block | evidence in the firmware |
|---|---|
| JPEG codec (two cores) | `JpCore.c`, `JpCoreIntrHandler`, `JpCore2IntrHandler`, `JpegAddress`, `JPEGBufferFull` |
| H.264 video codec | `H264EncPass.c`, `H264EncPassForCrctDistHd.c`, `H264DecResizePass.c`, `H264ThumbnailDecPass.c` |
| image / colour pipeline | `CDSPARAMETER`, `Imager.c`, `LiveImage.c`, `ADCScn.c` / `ADCPARAMETER` (front end), `ICAP` / `ICAPCHx` |
| sensor timing generator (CCD) | `TgDrvCCD.c`, `ResetSensor.c`, `CurrCcdTemperature`, `DCCDCRAW` |
| DMA | `HDMAC_INT`, `DaUSB20HDMACHal.c` |
| USB 2.0 device controller | `DaUSB20Hal.c`, `DaUSB20DM.c` |
| SD card host | `SdDrv.c`, `SDHC_OVER32G` |
| serial buses | `I2CDrv.c` (channels 1 and 2, bit-bang), `SioDrv.c`, `RedirectUART.c` |
| audio interface | `ASIF.c` |
| RTC, watchdog, timers | `GetTimeFromRTC`, `WatchDog.c`, `TimerUtility.c` |

## Other chips and processors (outside the DIGIC)
* **A second processor for the mechanics - "Mecha CPU".** `MechaCpuDriver.c`, `MechaCPUFirmTransfer.c`, errors `ExMechaCpuFirmTransStartError`, `ExMechaCpuFirmTransCompleteError`,
  `MechaCpuI2cBusBusyError`, `MechaCpuI2cLastBitError`, `MechaCpuComIDError`. It has its own firmware that the main CPU **downloads to it** and talks to it over I2C: it drives the lens
  (zoom / focus DC motors: `MoveDCMotorCW/CCW`, `AFMotorTimeOut`), the mechanical shutter (`MechaShutterDriver.c`) and the iris.
* **A "sub CPU" on a serial line**: `SUBCPU SIO FAILED`, `SioDrv.c` (what it controls is not visible from the strings).
* **Audio codec chip**: `AudioIC_BU26132.c` (the part name is in the file name), `SoundDevice_CODEC.c`.
* **LCD driver chip** programmed register by register (`Set LCD Driver: Address 0x%04x <-- Data 0x%04x`), `LcdBIn/LcdBOut`, backlight.
* **Digital gyro** for the image stabiliser: `GyroObserver.c`, `ISInitDigitalGyro`, `ISComDigitalGyro`.
* Thermometer (`Thermometer.c`), battery management (`BatteryMan.c`), flash / strobe circuit (`SsStrobeCtrl.c`, `StrobeLB`).
* Face / blink / smile detection exists (`BrtFace.c`, `DetectBlink.c`, `CountenanceBlink.c`): the strings do not say whether it runs on the ARM or on a hardware helper.

## Probably not present in this model (shared code of the camera family)
`EXMEM_WIFI`, `EXMEM_GPS`, `EyeFiComControl.c`, touch-panel gestures, NFC, HDMI strings: the firmware has code for them, this camera model has no Wi-Fi, GPS or touch screen. Do not read them as hardware.

## Register blocks the firmware uses (0xC0xxxxxx)
166 distinct 64 KB blocks, 7 576 references. The busiest (references): `C0FF0000` 1309, `C0F00000` 871, `C0F10000` 757, `C0010000` 557, `C0030000` 490, `C0220000` 448, `C0F20000` 290,
`C0070000` 291, `C00F0000` 231, `C01F0000` 212, `C03F0000` 149, `C07F0000` 138. The names usually given to these ranges on other DIGIC 4 cameras (image-processing engine at C0F0xxxx-C0F2xxxx, GPIO at C0220000, ...)
come from the community's documentation of other models and are NOT verified for this one. A reference count does not prove a register: some words are data that merely look like addresses.
**Never write to this window** from test code: a write can start a DMA or move a motor, and a read can pop a FIFO.

## Why free RAM depends on the camera mode - Canon's EXMEM pools
The firmware allocates mode-specific extra memory pools by name: `EXMEM_EVF`, `_COM`, `_WIDE`, `_NARROW`, `_RAMDISK`, `_CRAW_REC`, `_FACEAUTH`, `_DVLPWORK`, `_MOVIE_REC`, `_MOVIE_PLY`, `_FILESTORE`, `_FORMATTER`, `_SHADING`,
`_SCRIPT`, `_FIRMUP`, `_FIRMUP_VRAM`, `_FIRMUP_INFLATE`, `_HSHQ_MODE`, `_FAMODE`, `_PCEVF`, `_NP_GIS_MODE`, `_AUTO_GIS_MODE`, `_TRIPODHDR_MODE`, `_OHYEARLOG` (+ `_WIFI`, `_GPS`, `_WIFI_RESIZE` of the shared code).
Memory that is idle in PLAY mode (where DOOM runs) can belong to one of these pools in SHOOT or MOVIE mode. That is why the RAM MAP tool arms canaries, lets you use the camera, and checks them afterwards (docs/reference/RAMMAP.md).

## Canon's playback / capture buffers (read from the ROM: `DevelopStillPicture_FW` prints its buffers)
| Buffer | Address (cached) | Size | Note |
|---|---|---|---|
| CRAW_BUFF | `0x02F95130` | `0x01794300` = 23.58 MB (= 4704 x 3504 x 12 bit) | ends at `0x04729430`. CHDK's `hook_raw_image_addr()` is this constant (`0x42F95130` uncached). DOOM's blob (`0x02FA0000`), arena and audio memory live in it |
| (gap) | `0x04729430` - `0x04BF1BFF` | 4.78 MB | owner not identified |
| BJPEG_BUFF | `0x04BF1C00` | `0x0340E400` = 52.06 MB | ends exactly at `0x08000000`, the top of RAM |
| IMG_VRAM_BUFF | `0x01C4BF80` | - | start address only |
| THUM_VRAM_BUFF | `0x00D3FBE0` | - | start address only |

The uncached alias of any RAM address is `address | 0x40000000`. While a photo or a video is being played Canon writes into the CRAW tail (it loads the JPEG files there), see [RAMMAP.md](RAMMAP.md); while nothing is decoded - which is the case while DOOM runs - the memory stays untouched.

## The file table has 84 slots, shared by everything
The firmware's `open()` allocates a slot by scanning a table of **84 entries** (free = -1) and returns -1 when none is left (decoded from the ROM: the loop `cmp r4, #84` in the allocator that `open` calls first). Canon's own code, CHDK's module loader, the photo viewer and DOOM all share it.
A program that leaves files open therefore takes slots away from the firmware: when the table is full DOOM cannot open its background, then photos do not display and CHDK modules do not load, and the power button (which needs to write files) stops responding. See [../TROUBLESHOOTING.md](../TROUBLESHOOTING.md) and [../history/EXIT-CRASH-AND-FILE-HANDLES.md](../history/EXIT-CRASH-AND-FILE-HANDLES.md).

## Tasks, stacks and the exception log
* `CtrlSrv` (priority `0x18`, stack **`0x1C00` = 7 KB**, entry `0xFF89A37C`) is a *callback dispatcher*: its loop receives a message from a queue and calls `(*fn)(a, b)` with `fn`, `a`, `b` taken from the message. A crash there is Canon calling a bad function pointer. It is almost idle (almost no stack in use) while it waits.
* CHDK's own task (`SpyTask`) has a `0x2000` byte stack. The launcher runs in it.
* After a crash the camera writes **`ROMLOG.LOG`** to the card root: `Exception!! Vector 0xNN` (0x04 undefined instruction, 0x0C prefetch abort, 0x10 data abort), the time, the task, 17 words in the order r0-r12, sp, lr, pc, cpsr, a stack dump from sp, then the last UI events (the `UI:` lines).

## Caches (ARM946E-S)
CHDK's `dcache_clean_all()` on this core only **cleans** (writes dirty lines back); it does *not* invalidate ("does *not* flush" in `lib/armutil/cache.c`). Clean *and* invalidate by index is the CP15 operation `MCR p15, 0, Rd, c7, c14, 2`; the launcher has it as `dcache_flush_all()` (same loop as CHDK's, one opcode different). `icache_invalidate_all` is `MCR p15, 0, Rd, c7, c5, 0`.

## What a CHDK module may call
A module can only link against the symbols in CHDK's export list (`modules/exportlist.inc`); anything else fails at `make` with `elf2flt unknown symbol`. `core_get_free_memory()` is **not** exported. `malloc` in a module is CHDK's *private* heap (`exmem_malloc_init`: a pool taken from EXMEM pool 0), not Canon's heap.
To check a module without a toolchain run: compile to an object, `nm -u gui_doom.o`, and compare the names with the second column of `exportlist.inc`.
