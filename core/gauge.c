/* gauge.c - Chinese DIM car-front range & trip screen shown behind the wheel when no iPhone map is active.
 * Adapted from Lysview 2.0.2 by Zephyre195 (GPL-2.0) with UTF-8 Chinese glyph atlas support. */
#include "internal.h"
#include "gauge_font.h"

#define abs(x) __builtin_abs(x)
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_FAILURE_STRINGS
#define STBI_ASSERT(x) ((void)0)
#define STBI_MALLOC(n) ihu_alloc(n)
#define STBI_FREE(p) let_go(p)
#define STBI_REALLOC_SIZED(p, old, new) more(p, old, new)
static void let_go(void *p) { if (p) ihu_free(p); }
static inline void *more(void *p, size_t old, size_t new) {
  void *q = ihu_alloc(new);
  if (q && p) { memcpy(q, p, old < new ? old : new); ihu_free(p); }
  return q;
}
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wsign-compare"
#pragma clang diagnostic ignored "-Wframe-larger-than"
#include "../third_party/stb/stb_image.h"
#pragma clang diagnostic pop

enum { W = GAUGE_W, H = GAUGE_H, LEFT = 96, RIGHT = 544, CAR_W = 240, CAR_X = (W - CAR_W) / 2, CAR_Y = 34 };
enum { NUMBER, NUMBER_SMALL, LARGE, SMALL };
enum { WHITE = 0xFFFFFFu, GREY = 0xB4BBC5u, AMBER = 0xFFB454u };

volatile int gauge_on;
static volatile int paused;
static u32 *base, *canvas;
static u8 *letters;

/* ---- PNG asset loader ---- */
static u8 *load_png(const wchar_t *name, int *w, int *h, int kinds)
{
  HANDLE f = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  if (f == INVALID_HANDLE_VALUE) return 0;
  DWORD n = GetFileSize(f, 0), got = 0;
  u8 *file = n > 64 && n <= 4 << 20 ? ihu_alloc(n) : 0, *dots = 0;
  int any = 0;
  if (file && ReadFile(f, file, n, &got, 0) && got == n &&
      stbi_info_from_memory(file, (int)n, w, h, &any) && *w > 0 && *h > 0 && *w <= (2 << 20) / *h)
    dots = stbi_load_from_memory(file, (int)n, w, h, &any, kinds);
  let_go(file);
  CloseHandle(f);
  if (!dots) LOG("[gauge] %S cannot be read", name);
  return dots;
}

static void put_car(const u8 *s, int w, int h)
{
  int high = CAR_W * h / w;
  for (int y = 0; y < high && CAR_Y + y < H; y++) for (int x = 0; x < CAR_W; x++) {
    int x0 = x * w / CAR_W, x1 = (x + 1) * w / CAR_W, y0 = y * h / high, y1 = (y + 1) * h / high, count = 0;
    u32 sum[4] = { 0 };
    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;
    if (x1 - x0 > 8) x1 = x0 + 8;
    if (y1 - y0 > 8) y1 = y0 + 8;
    for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++, count++) {
      const u8 *d = s + (j * w + i) * 4;
      for (int k = 0; k < 3; k++) sum[k] += (u32)d[k] * d[3];
      sum[3] += d[3];
    }
    u32 *to = &base[(CAR_Y + y) * W + CAR_X + x], was = *to, out = 0, all = 255u * (u32)count;
    for (int k = 0; k < 3; k++) out = out << 8 | (sum[k] + (was >> (16 - 8 * k) & 255) * (all - sum[3])) / all;
    *to = 0xFF000000u | out;
  }
}

static int begin(void)
{
  static int failed;
  static wchar_t name[340];
  int w = 0, h = 0;
  if (base) return 1;
  if (failed || !core || !core->base) return 0;
  failed = 1;
  u32 t = GetTickCount();
  wsprintfW(name, L"%sapp\\gauge.png", core->base);
  letters = load_png(name, &w, &h, 1);
  if (!letters || w != FONT_WIDE || h != FONT_HIGH) { LOGE("[gauge] gauge.png not found or size mismatch"); return 0; }
  canvas = ihu_alloc(W * H * 4);
  u32 *room = ihu_alloc(W * H * 4);
  if (!canvas || !room) { LOGE("[gauge] no memory"); return 0; }
  base = room;
  for (int i = 0; i < W * H; i++) base[i] = 0xFF000000u;
  wsprintfW(name, L"%sapp\\qml\\wall.png", core->base);
  u8 *wall = load_png(name, &w, &h, 3);
  if (wall && w >= 220 + W && h >= 150 + H)
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
      const u8 *d = wall + ((150 + y) * w + 220 + x) * 3;
      base[y * W + x] = 0xFF000000u | (u32)(d[0] << 16 | d[1] << 8 | d[2]);
    }
  let_go(wall);
  u8 *car = 0;
  for (int own = 1; own >= 0 && !car; own--) {
    if (own && !own_picture) continue;
    if (own) wsprintfW(name, L"%scar.png", core->data);
    else wsprintfW(name, L"%sapp\\qml\\car.png", core->base);
    car = load_png(name, &w, &h, 4);
  }
  if (car && h <= w) put_car(car, w, h);
  let_go(car);
  LOG("[gauge] initialized in %u ms", GetTickCount() - t);
  return 1;
}

/* ---- UTF-8 glyph lookup and blitting ---- */
static u32 next_cp(const char **ps)
{
  const u8 *p = (const u8 *)*ps;
  u32 c = *p++;
  if (c < 0x80) { *ps = (const char *)p; return c; }
  if ((c & 0xE0) == 0xC0 && p[0]) {
    u32 v = ((c & 0x1F) << 6) | (p[0] & 0x3F);
    *ps = (const char *)(p + 1);
    return v;
  }
  if ((c & 0xF0) == 0xE0 && p[0] && p[1]) {
    u32 v = ((c & 0x0F) << 12) | ((u32)(p[0] & 0x3F) << 6) | (p[1] & 0x3F);
    *ps = (const char *)(p + 2);
    return v;
  }
  *ps = (const char *)p;
  return 32;
}

static const gauge_glyph *find_glyph(int size, u32 cp)
{
  const gauge_glyph *g = FONT[size].glyphs;
  int lo = 0, hi = FONT[size].count - 1;
  if (cp > 0xFFFFu) return 0;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (g[mid].cp == cp) return &g[mid];
    if (g[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
  }
  return 0;
}

static int wide(int size, const char *s)
{
  int w = 0;
  while (*s) {
    const gauge_glyph *g = find_glyph(size, next_cp(&s));
    if (g) w += g->step;
  }
  return w;
}

static void write_text(int size, int x, int y, const char *s, u32 colour)
{
  int high = FONT[size].high;
  while (*s) {
    const gauge_glyph *g = find_glyph(size, next_cp(&s));
    if (!g) continue;
    for (int j = 0; j < high; j++) for (int i = -2; i < g->step + 2; i++) {
      int px = x + i, py = y + j;
      if (px < 0 || px >= W || py < 0 || py >= H || !g->step) continue;
      int sx = g->x + 2 + i, sy = g->y + j;
      if (sx < 0 || sx >= FONT_WIDE || sy < 0 || sy >= FONT_HIGH) continue;
      u32 a = letters[sy * FONT_WIDE + sx];
      if (!a) continue;
      u32 was = canvas[py * W + px], out = 0xFF000000u;
      for (int k = 16; k >= 0; k -= 8)
        out |= (((colour >> k & 255) * a + (was >> k & 255) * (255 - a)) / 255) << k;
      canvas[py * W + px] = out;
    }
    x += g->step;
  }
}

static void dot(int x, int y, int r, u32 colour)
{
  for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) {
    int px = x + i, py = y + j;
    if (px >= 0 && px < W && py >= 0 && py < H && i * i + j * j <= r * r)
      canvas[py * W + px] = 0xFF000000u | colour;
  }
}

typedef struct { char far[12], far_unit[24], now[12], now_unit[24], mean[84], warn[64]; int whole; } words;

static int fits(int v) { return v > 0 && v < 10000; }

static void format_words(words *o)
{
  static const char *const FUEL[4] = { "L/100km", "km/L", "mpg", "mpg(US)" };
  static const char *const SPEED[2] = { "km/h", "mph" };
  static const char *const OPEN[5] = {
    "主驾车门已打开", "副驾车门已打开", "左后车门已打开", "右后车门已打开", "后备箱已打开"
  };
  static const char *const TYRE[4] = {
    "请检查左前轮胎压", "请检查右前轮胎压", "请检查左后轮胎压", "请检查右后轮胎压"
  };
  static u32 tyre_since;
  static int tyre_was = -1;
  car_facts c = car_is;
  int tenth = (c.unit[0] == 0 || c.value[0] > (c.unit[0] > 1 ? 100 : 30)) ? 10 : 1;
  int liquid = c.unit[0] >= 0 && c.unit[0] < 4;
  int open = -1, count = 0, tyre = -1, miles = c.unit[2] == 1;
  memset(o, 0, sizeof *o);
  if (fits(c.value[3])) fmt(o->far, sizeof o->far, "%d", c.value[3]); else fmt(o->far, sizeof o->far, "-");
  fmt(o->far_unit, sizeof o->far_unit, miles ? "剩余英里" : "剩余续航 km");
  if (!fits(c.value[2]) || !liquid) fmt(o->now, sizeof o->now, "-");
  else if (!c.unit[0] && tenth > 1) fmt(o->now, sizeof o->now, "%d.%d", c.value[2] / 10, c.value[2] % 10);
  else fmt(o->now, sizeof o->now, "%d", (c.value[2] + tenth / 2) / tenth);
  fmt(o->now_unit, sizeof o->now_unit, "%s", liquid ? FUEL[c.unit[0]] : "");
  if (fits(c.value[0]) && liquid) {
    int n = tenth > 1
      ? fmt(o->mean, sizeof o->mean, "平均油耗 %d.%d %s", c.value[0] / 10, c.value[0] % 10, FUEL[c.unit[0]])
      : fmt(o->mean, sizeof o->mean, "平均油耗 %d %s", c.value[0], FUEL[c.unit[0]]);
    if (fits(c.value[1]) && c.unit[1] >= 0 && c.unit[1] < 2)
      fmt(o->mean + n, (int)sizeof o->mean - n, " · 均速 %d %s", c.value[1], SPEED[c.unit[1]]);
  }
  int heard = 0;
  for (int i = 0; i < 10; i++) heard |= c.now[i];
  int tpms_bar = 0;
  for (int i = 0; i < 4; i++) if (c.now[10 + i] >= 20) tpms_bar = 1;
  if (c.known && heard) {
    for (int i = 4; i >= 0; i--) if (c.now[i] != c.normal[i]) { open = i; count++; }
    if (!tpms_bar) {
      for (int i = 3; i >= 0; i--) if (c.now[10 + i] != c.normal[10 + i]) tyre = i;
    }
  }
  if (tpms_bar) {                                      /* 2.5 kPa/unit: warn below 1.95 bar (78) or above 3.10 bar (124) */
    for (int i = 3; i >= 0; i--) {
      int p = c.now[10 + i];
      if (p > 0 && (p < 78 || p > 124)) tyre = i;
    }
  }
  if (tyre != tyre_was) { tyre_was = tyre; tyre_since = GetTickCount(); }
  if (open >= 0) {
    if (count == 1) fmt(o->warn, sizeof o->warn, "%s", OPEN[open]);
    else fmt(o->warn, sizeof o->warn, "%d 扇车门已打开", count);
    o->whole = 1;
  } else if (tyre >= 0) {
    fmt(o->warn, sizeof o->warn, "%s", TYRE[tyre]);
    o->whole = GetTickCount() - tyre_since < 10000;
  } else if (fits(c.value[3]) && c.value[3] < (miles ? 62 : 100)) {
    fmt(o->warn, sizeof o->warn, "燃油不足");
  }
}

const u32 *gauge_look(unsigned *number)
{
  static words was;
  static unsigned count;
  static u32 looked;
  u32 t = GetTickCount();
  words o;
  if (!count) touch_stack(6);
  if (!begin()) return 0;
  if (count && t - looked < 200) { *number = count; return canvas; }
  looked = t;
  format_words(&o);
  if (!count || memcmp(&o, &was, sizeof o)) {
    was = o; count++;
    copy_fast(canvas, base, W * H * 4);
    if (o.whole) {
      int w = wide(LARGE, o.warn), size = w + 32 > RIGHT - LEFT ? SMALL : LARGE;
      w = wide(size, o.warn);
      dot((W - w) / 2 - 10, 254 + FONT[size].high / 2, 7, AMBER);
      write_text(size, (W - w) / 2 + 12, 254, o.warn, WHITE);
      if (fits(car_is.value[3])) {
        char s[40];
        fmt(s, sizeof s, "剩余续航 %s %s", o.far, car_is.unit[2] == 1 ? "mi" : "km");
        write_text(SMALL, (W - wide(SMALL, s)) / 2, 312, s, GREY);
      }
    } else {
      int size = strlen(o.far) > 3 || strlen(o.now) > 3 ? NUMBER_SMALL : NUMBER;
      int y = size == NUMBER ? 54 : 74;
      write_text(size, LEFT, y, o.far, WHITE);
      write_text(SMALL, LEFT + 4, 166, o.far_unit, GREY);
      write_text(size, RIGHT - wide(size, o.now), y, o.now, WHITE);
      write_text(SMALL, RIGHT - 4 - wide(SMALL, o.now_unit), 166, o.now_unit, GREY);
      write_text(SMALL, (W - wide(SMALL, o.mean)) / 2, 260, o.mean, GREY);
      if (o.warn[0]) {
        int w = wide(SMALL, o.warn);
        dot((W - w) / 2 - 10, 304 + FONT[SMALL].high / 2, 5, AMBER);
        write_text(SMALL, (W - w) / 2 + 8, 304, o.warn, WHITE);
      }
    }
  }
  *number = count;
  return canvas;
}

void gauge_set(int what)
{
  if (what > 1) { paused = what == 2; return; }
  gauge_on = what != 0;
  keep_mark(L"gauge", gauge_on);
}

void gauge_beat(void)
{
  static u32 tried;
  u32 now = GetTickCount();
  if (carplay_plane) return;                           /* IHU 3.0 has no DIM drawing */
  if (!gauge_on || paused || !car_is.any || dim_state == DIM_LIVE) {
    if (display_state == DISPLAY_GAUGE) display_show(0);
    return;
  }
  if (display_state > 0 || (display_state == DISPLAY_NONE && tried && now - tried < 10000)) return;
  tried = now | 1;
  display_show(DISPLAY_GAUGE);
}
