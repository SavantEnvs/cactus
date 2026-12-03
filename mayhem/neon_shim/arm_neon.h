// x86_64 stand-in for <arm_neon.h>: the engine is written against AArch64 NEON (+fp16/dotprod/i8mm).
// SIMDe (libsimde-dev) implements those intrinsics portably; this header maps the native names onto it
// and fills the few gaps the engine's sources hit. Upstream sources are compiled unchanged.
#pragma once
#define SIMDE_ENABLE_NATIVE_ALIASES
#define SIMDE_FLOAT16_API SIMDE_FLOAT16_API_FP16
#include <simde/arm/neon.h>

// SIMDe has no native alias for the f16 x2 tuple type.
typedef simde_float16x8x2_t float16x8x2_t;
typedef simde_float16x4x2_t float16x4x2_t;

// SIMDe's aliases are function-like macros: they break on compound-literal arguments (commas inside
// braces) and cannot be taken as function pointers. Replace the ones the engine uses that way.
#undef vfmaq_f32
static inline simde_float32x4_t vfmaq_f32(simde_float32x4_t a, simde_float32x4_t b, simde_float32x4_t c) { return simde_vfmaq_f32(a, b, c); }
#undef vcombine_s8
static inline simde_int8x16_t vcombine_s8(simde_int8x8_t lo, simde_int8x8_t hi) { return simde_vcombine_s8(lo, hi); }
#undef vsqrtq_f32
static inline simde_float32x4_t vsqrtq_f32(simde_float32x4_t a) { return simde_vsqrtq_f32(a); }
