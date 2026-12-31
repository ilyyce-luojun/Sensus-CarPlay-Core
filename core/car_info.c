/* car_info.c - read-only vehicle signals via QtVictoriaIF.dll (QVICIFCarSignal):
 * doors, tailgate, windows, sunroof, tyres, trip computer, and day/night mode.
 * Adapted from Lysview by Zephyre195 (GPL-2.0). Never writes to vehicle buses. */
#include "internal.h"

typedef struct { int light; char night; u8 tyre[4]; int unit[3], value[4]; } car_info;
typedef struct { u8 part[10], climate[2], air, spare; } car_more;
typedef char car_info_sizes[sizeof(car_info) == 0x28 && __builtin_offsetof(car_info, unit) == 0xC && sizeof(car_more) == 0xE ? 1 : -1];
enum { PARTS = 14 };

char car_says[220];
car_facts car_is;
static u8 now_parts[PARTS], normal_parts[PARTS];
static int is_normal;
static wchar_t normal_file[320];

void car_normal(void)
{
  DWORD n = 0;
  if (!core) return;
  if (!normal_file[0]) wsprintfW(normal_file, L"%scar-normal", core->data);
  memcpy(normal_parts, now_parts, PARTS);
  is_normal = 1;
  HANDLE f = CreateFileW(normal_file, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  if (f != INVALID_HANDLE_VALUE) { WriteFile(f, normal_parts, PARTS, &n, 0); CloseHandle(f); }
  char t[60];
  LOG("[car] all shut: %s, %s", hex_text(t, sizeof t, normal_parts, PARTS, PARTS), n == PARTS ? "kept" : "not kept");
}

void car_beat(void)
{
  static void *(*instance)(void), *(*get)(void *, car_info *), *(*get_more)(void *, car_more *);
  static int begun;
  static u32 trip_told, lines;
  static car_info told = { .unit = { 4, 2, 2 } };
  car_info i;
  car_more m;
  if (!core) return;
  if (!begun) {
    begun = 1;
    HANDLE lib = dll_load("QtVictoriaIF.dll");
    void (*init)(void *) = dll_function(lib, "?Initialize@QVICIFCarSignal@@QAAXXZ");
    instance = dll_function(lib, "?GetInstance@QVICIFCarSignal@@SAPAV1@XZ");
    get = dll_function(lib, "?GetInfo@QVICIFCarSignal@@QBA?AUQVICIF_CarSignal_Info@@XZ");
    get_more = dll_function(lib, "?GetInfoExtension@QVICIFCarSignal@@QBA?AUQVICIF_CarSignal_Info_Extension@@XZ");
    if (instance && init) init(instance());
    wsprintfW(normal_file, L"%scar-normal", core->data);
    HANDLE f = CreateFileW(normal_file, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    DWORD n = 0;
    if (f != INVALID_HANDLE_VALUE) { is_normal = ReadFile(f, normal_parts, PARTS, &n, 0) && n == PARTS; CloseHandle(f); }
  }
  if (!instance || !get || !get_more) return;
  memset(&i, 0, sizeof i); memset(&m, 0, sizeof m);
  get(instance(), &i); get_more(instance(), &m);
  int raw_speed = i.value[1];
  if (i.value[1] >= 256 && i.value[1] < 512) i.value[1] &= 0xFF;      /* strip 0x100 status flag seen on IHU 3.2 */
  u8 was[PARTS];
  memcpy(was, now_parts, PARTS);
  memcpy(now_parts, m.part, 10); memcpy(now_parts + 10, i.tyre, 4);
  if (!is_normal) {                                    /* auto-seed Sensus IHU 3.2 shut defaults (doors=0x02, windows=0x01) */
    int looks_sensus = 1;
    for (int k = 0; k < 5; k++) if (now_parts[k] != 1 && now_parts[k] != 2) looks_sensus = 0;
    for (int k = 5; k < 10; k++) if (now_parts[k] != 1 && now_parts[k] != 2) looks_sensus = 0;
    if (looks_sensus) {
      static const u8 def_shut[PARTS] = { 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 0, 0, 0, 0 };
      memcpy(normal_parts, def_shut, PARTS);
      is_normal = 1;
      LOG("[car] auto baseline applied (doors=02 windows=01)");
    }
  }
  char t[60];
  if (memcmp(was, now_parts, PARTS) && lines < 300) {
    lines++;
    LOG("[car] doors, windows, roof, tyres: %s", hex_text(t, sizeof t, now_parts, PARTS, PARTS));
  }
  if (memcmp(&told.unit, &i.unit, sizeof i.unit + sizeof i.value) && (!trip_told || GetTickCount() - trip_told >= 60000)) {
    trip_told = GetTickCount() | 1; told = i;
    LOG("[car] units %d %d %d, avg fuel %d, avg speed %d (raw %d), fuel now %d, to empty %d",
        i.unit[0], i.unit[1], i.unit[2], i.value[0], i.value[1], raw_speed, i.value[2], i.value[3]);
  }
  int any = i.unit[0] != 4 || i.unit[1] != 2 || i.unit[2] != 2;
  for (int k = 0; k < PARTS; k++) any |= now_parts[k] != 0;
  int is_night = (i.night == 0 || i.night == 1) ? (i.night != 0) : (i.light == 1);      /* S90 IHU 3.2 reports night=14 and toggles light 2(day)/1(night) */
  memcpy(car_is.unit, i.unit, sizeof i.unit);
  memcpy(car_is.value, i.value, sizeof i.value);
  memcpy(car_is.now, now_parts, PARTS);
  memcpy(car_is.normal, normal_parts, PARTS);
  car_is.known = is_normal;
  car_is.any = any;
  car_is.night = is_night;
  int n = fmt(car_says, sizeof car_says, "%d %d", any, is_normal);
  for (int k = 0; k < PARTS; k++) n += fmt(car_says + n, (int)sizeof car_says - n, " %d", now_parts[k]);
  for (int k = 0; k < PARTS; k++) n += fmt(car_says + n, (int)sizeof car_says - n, " %d", normal_parts[k]);
  for (int k = 0; k < 3; k++) n += fmt(car_says + n, (int)sizeof car_says - n, " %d", i.unit[k]);
  for (int k = 0; k < 4; k++) n += fmt(car_says + n, (int)sizeof car_says - n, " %d", i.value[k]);
  fmt(car_says + n, (int)sizeof car_says - n, " %d", is_night);
  static int night = -1, light = -1;
  if (any && (night != i.night || light != i.light) && lines < 300) {
    lines++; night = i.night; light = i.light;
    LOG("[car] night %d, light %d -> %s", night, light, is_night ? "night" : "day");
  }
}
