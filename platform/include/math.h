/* Minimal math.h: only what Embench's integer/sqrt programs use, mapped to RV64G instructions. */
#ifndef PLATFORM_MATH_H
#define PLATFORM_MATH_H
static inline double sqrt(double x) { double r; __asm__("fsqrt.d %0, %1" : "=f"(r) : "f"(x)); return r; }
static inline double fabs(double x) { double r; __asm__("fabs.d %0, %1" : "=f"(r) : "f"(x)); return r; }
static inline float sqrtf(float x) { float r; __asm__("fsqrt.s %0, %1" : "=f"(r) : "f"(x)); return r; }
static inline float fabsf(float x) { float r; __asm__("fabs.s %0, %1" : "=f"(r) : "f"(x)); return r; }
#endif
