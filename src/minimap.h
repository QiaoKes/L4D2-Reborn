// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdint.h>

#ifdef MINIMAP_BUILD
#define MM_API __declspec(dllexport)
#else
#define MM_API __declspec(dllimport)
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define MM_ABI_VERSION 1u
typedef struct MM_Map MM_Map;
typedef struct MM_Point { float x, y, z; } MM_Point;
typedef struct MM_Mate {
    MM_Point position;
    uint32_t index, down;
} MM_Mate;

enum MM_Flags {
    MM_ROTATE = 1, MM_ROUND = 2, MM_ROUTE = 4, MM_OVERVIEW = 8
};
enum MM_Status {
    MM_INVALID = -1, MM_BAD_NAV = -2, MM_NO_MEMORY = -3,
    MM_LOADING = 0, MM_READY = 1
};
typedef struct MM_View {
    MM_Point player;
    float yaw_degrees; // 0 = +X, 90 = +Y
    float range;       // local radius in world units, 400..4000
    uint32_t flags;
    uint32_t opacity;  // terrain opacity, 0..100
    uint32_t mate_count; // up to 32, pass zero to hide
    const MM_Mate* mates;
} MM_View;

// One thread per handle. Create a new handle on level change.
// Create copies 32 bytes to 64 MiB of NAV data. Step until ready or error.
MM_API uint32_t mm_version(void);
MM_API MM_Map* mm_create(const void* nav, uint32_t bytes);
MM_API int mm_step(MM_Map* map);
// Top-down square RGBA8, straight alpha. Caller owns side*side*4 bytes.
// Render advances navigation once. Supply side in [64, 2048].
MM_API int mm_render(MM_Map* map, const MM_View* view, uint32_t side,
                     void* rgba, uint32_t capacity);
MM_API void mm_destroy(MM_Map* map);

#ifdef __cplusplus
}
#endif
