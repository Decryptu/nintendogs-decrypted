#ifndef NINTENDOGS_NITRO_TYPES_H
#define NINTENDOGS_NITRO_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;

typedef volatile u8  vu8;
typedef volatile u16 vu16;
typedef volatile u32 vu32;
typedef volatile u64 vu64;

typedef volatile s8  vs8;
typedef volatile s16 vs16;
typedef volatile s32 vs32;
typedef volatile s64 vs64;

typedef float  f32;
typedef double f64;

#ifndef BOOL
typedef int BOOL;
#endif
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

/* DS 1.19.12 fixed-point types */
typedef s16 fx16;
typedef s32 fx32;
typedef s64 fx64;
typedef s64 fx64c;

#define FX32_SHIFT 12
#define FX32_ONE   ((fx32)(1 << FX32_SHIFT))
#define FX32_HALF  ((fx32)(1 << (FX32_SHIFT - 1)))
#define FX32_CONST(x) ((fx32)((x) > 0.0 ? ((x) * 4096.0 + 0.5) : ((x) * 4096.0 - 0.5)))

#define FX16_SHIFT 12
#define FX16_ONE   ((fx16)(1 << FX16_SHIFT))

typedef struct VecFx32 {
    fx32 x;
    fx32 y;
    fx32 z;
} VecFx32;

typedef struct VecFx16 {
    fx16 x;
    fx16 y;
    fx16 z;
} VecFx16;

typedef struct MtxFx22 {
    fx32 m[2][2];
} MtxFx22;

typedef struct MtxFx33 {
    fx32 m[3][3];
} MtxFx33;

typedef struct MtxFx43 {
    fx32 m[4][3];
} MtxFx43;

typedef struct MtxFx44 {
    fx32 m[4][4];
} MtxFx44;

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_NITRO_TYPES_H */
