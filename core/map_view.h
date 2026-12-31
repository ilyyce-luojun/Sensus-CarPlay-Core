/* map_view.h - forward framing and optional 440-row full-height crop for the driver display map.
 * Adapted from Shrimpwoo/lysviewv2.1 (2.1.7) for CarPlay Core (KIND_ALL: map + top-aligned turn card). */
#pragma once
#include "util.h"

enum {
  MAP_W = 640,
  MAP_H = 384,
  MAP_SMALL_W = 480,
  MAP_SMALL_H = 288,
  MAP_FULL_H = 440,
  MAP_PADDED = 448,
  MAP_OLD_CARD = 480,
  MAP_GUIDANCE = 704
};
enum { MAP_CARD_MARGIN = 16, MAP_GUIDANCE_END = 520 };
enum { DIM_VIEW_ORIGINAL, DIM_VIEW_AHEAD, DIM_VIEW_MORE, DIM_VIEWS };

typedef struct { int height, high_mm, fps, safe_y, safe_h; } map_size;

static inline int map_guidance_first(int view, int full)
{
  if (full) return view == DIM_VIEW_MORE ? 112 : view == DIM_VIEW_AHEAD ? 134 : 168;
  return view == DIM_VIEW_MORE ? 152 : view == DIM_VIEW_AHEAD ? 176 : 192;
}

static inline int map_guidance_valid(int y)
{
  return y == 208 || y == 192 || y == 168 || y == 150 || y == 128;
}

/* Keep width at 115 mm and nominal pixel density. For standard 384-row view, honor the
 * requested 30/60 fps rate; for taller streams (448/704), cap fps to keep decoded rows/sec
 * within the original 384 * 30 CPU budget. */
static inline map_size map_request(int rate, int view, int full)
{
  int base_fps = rate > 30 ? 60 : 30;
  const map_size normal = { MAP_H, 69, base_fps, 16, 352 };
  const map_size padded = { MAP_PADDED, 81, 25, 48, 352 };
  int card_y = map_guidance_first(view, full) + MAP_CARD_MARGIN;
  const map_size guidance = { MAP_GUIDANCE, 127, 16, card_y, MAP_GUIDANCE_END - card_y };
  if (view == DIM_VIEW_ORIGINAL) return full ? padded : normal;
  if (view != DIM_VIEW_AHEAD && view != DIM_VIEW_MORE) return normal;
  return guidance;
}

static inline int map_extended(int rows)
{
  return rows == MAP_GUIDANCE || rows == MAP_PADDED || rows == MAP_OLD_CARD;
}

static inline int map_layout_matches(int rows)
{
  return rows == MAP_H || rows == MAP_PADDED || rows == MAP_GUIDANCE || rows == MAP_OLD_CARD;
}

static inline int map_output_rows(int rows, int full)
{
  if (!map_layout_matches(rows)) return 0;
  return full && rows >= MAP_FULL_H ? MAP_FULL_H : MAP_H;
}

static inline int map_first_row(int rows, int visible, int view)
{
  if (rows == MAP_GUIDANCE) return map_guidance_first(view, visible == MAP_FULL_H);
  if (rows == MAP_PADDED && view == DIM_VIEW_ORIGINAL) return (rows - visible) / 2;
  return 0;
}

/* Crop packed NV12 by an even row offset so Y and UV planes stay aligned.
 * Returns the first row (>= 0) on success, or -1 if the frame must stay untouched. */
static inline int map_window(const u8 **y, const u8 **uv, int w, int *h, int view, int full, int guidance_y)
{
  if (!*y || !*uv || w != MAP_W || !map_extended(*h)) return -1;
  int visible = map_output_rows(*h, full);
  if (!visible) return -1;
  int top = map_first_row(*h, visible, view);
  if (*h == MAP_GUIDANCE) {
    if (!map_guidance_valid(guidance_y)) return -1;
    if (top > guidance_y - MAP_CARD_MARGIN) top = guidance_y - MAP_CARD_MARGIN;
  }
  if (top < 0 || (top & 1) || top + visible > *h) return -1;
  *y += top * MAP_W;
  *uv += (top / 2) * MAP_W;
  *h = visible;
  return top;
}
