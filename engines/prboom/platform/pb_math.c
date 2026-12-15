// Software sqrt() / atan2() for the camera blob.
//
// WHY: the blob is linked against newlib's libm from ".../lib/arm/v5te/softfp/". In the xPack / Arm toolchain that multilib is built for armv5te WITH a VFP unit
// (-mfloat-abi=softfp = hardware FP instructions, soft-float calling convention). The ELPH135's ARM946E-S has NO VFP, so libm's sqrt() executes "vsqrt.f64"
// and the CPU fault trap reports "undefined instruction" (PC inside sqrt, seen at P_LoadSegs/GetDistance while loading the first level).
// These two are the only libm functions PrBoom calls (p_setup.c GetDistance/GetOffset, r_main.c R_PointToAngle). They are defined here, built with the blob's own flags
// (-march=armv5te, no FPU: plain + - * / go to libgcc's soft-float routines), and since this object comes before libm.a on the link line libm's versions are never pulled in.
// The test on the PC (host) compares them with the real libm.
typedef union { double d; struct { unsigned int lo, hi; } w; } pb_dbl;   // ARM EABI doubles: little-endian, low word first

double sqrt(double x)
{
  pb_dbl u; double y; int i;
  if (!(x > 0.0)) return 0.0;                                   // 0, negative or NaN
  u.d = x;
  if ((u.w.hi & 0x7FF00000u) == 0x7FF00000u) return x;          // infinity
  u.w.hi = (u.w.hi >> 1) + 0x1FF80000u; u.w.lo = 0;             // first guess: halve the exponent (within ~6 %)
  y = u.d;
  for (i = 0; i < 7; i++) y = 0.5 * (y + x / y);                // Newton: error squares each pass -> full double precision
  return y;
}

float sqrtf(float x) { return (float)sqrt((double)x); }

double atan2(double y, double x)
{
  double ax, ay, z, z2, a;
  int swap = 0;
  if (x == 0.0 && y == 0.0) return 0.0;
  ax = x < 0.0 ? -x : x;
  ay = y < 0.0 ? -y : y;
  if (ay <= ax) z = ay / ax; else { z = ax / ay; swap = 1; }
  z2 = z * z;                                                   // atan(z) on [0,1], error ~1e-5 rad (the engine's table lookup is coarser than that)
  a = z * (0.9998660 + z2 * (-0.3302995 + z2 * (0.1801410 + z2 * (-0.0851330 + z2 * 0.0208351))));
  if (swap) a = 1.57079632679489661923 - a;
  if (x < 0.0) a = 3.14159265358979323846 - a;
  return y < 0.0 ? -a : a;
}
