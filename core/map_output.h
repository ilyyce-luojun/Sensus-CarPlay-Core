/* map_output.h - output-plane vertical placement for 440-row maps and the parked 10-second edge check.
 * Adapted from Shrimpwoo/lysviewv2.1 (2.1.7). */
#pragma once
#include "map_view.h"

/* On a standard 480-row plane at dest_y = 0, top = 40 fits rows 40..479 (440 rows).
 * When the plane starts lower on the active output, reduce only the top margin needed
 * to fit 440 rows without pushing the bottom off-screen. */
static inline int map_output_top(int plane_h, int out_h, int dest_y, int rows)
{
  int top = plane_h / 12;
  if (rows != MAP_FULL_H || dest_y < 0 || out_h <= dest_y) return top;
  int room = out_h - dest_y;
  if (room > plane_h) room = plane_h;
  return room >= rows && room - rows < top ? room - rows : top;
}

enum { MAP_CHECK_MS = 10000 };
#define MAP_EDGE_TOP 0xFFFFAD20u
#define MAP_EDGE_384 0xFF00E8FFu
#define MAP_EDGE_440 0xFF40FF60u

static inline int map_check_active(u32 start, u32 now)
{
  return start && now - start < MAP_CHECK_MS;
}

/* Draw one labeled horizontal marker line into a single output row buffer (width >= MAP_W)
 * so aside_show can keep streaming row-by-row without allocating a full-plane staging buffer. */
static inline void map_mark_row(u32 *row, int plane_w, int plane_h, int top, int j)
{
  if (plane_w < MAP_W || j < top || j >= plane_h || j >= top + MAP_FULL_H) return;
  int rel = j - top;
  int cx = (plane_w - MAP_W) / 2 + MAP_W / 2;
  if (rel < 4) {
    for (int x = -96; x < 96; x++) row[cx + x] = MAP_EDGE_TOP;
  }
  if (rel > MAP_H + 6 && rel < MAP_FULL_H - 1 && ((rel + 1) % 8 == 0 || (rel + 2) % 8 == 0)) {
    for (int x = 70; x < 96; x++) row[cx + x] = row[cx - x] = 0xFFFFFFFFu;
  }
  static const u16 digits[10] = { [0] = 075557, [3] = 071717, [4] = 055711, [8] = 075757 };
  for (int which = 0; which < 2; which++) {
    int end = which ? top + MAP_FULL_H : top + MAP_H;
    int value = which ? MAP_FULL_H : MAP_H;
    u32 ink = which ? MAP_EDGE_440 : MAP_EDGE_384;
    if (end > plane_h || end < 24 || j < end - 23 || j >= end) continue;
    int off = j - (end - 23);
    if (off >= 19) {
      for (int x = -96; x < 96; x++) row[cx + x] = ink;
    } else {
      for (int x = -22; x <= 22; x++) row[cx + x] = 0xFF101820u;
      if (off < 2 || off >= 17) continue;
      for (int d = 0, n = value; d < 3; d++, n /= 10) {
        int bits = digits[n % 10] >> (3 * (4 - (off - 2) / 3));
        for (int x = 0; x < 9; x++)
          if (bits & (4 >> (x / 3))) row[cx + 8 - 12 * d + x] = ink;
      }
    }
  }
}
