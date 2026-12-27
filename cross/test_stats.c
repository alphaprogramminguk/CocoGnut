#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "stats-types.h"

typedef int window_handle, icon_handle;
typedef struct { int x, y; } wimp_point;
typedef struct {
  struct { wimp_point min, max; } workarearect;
  union { unsigned value; } flags;
  struct { struct { char *buffer, *validstring; int bufflen; } indirecttext; } data;
} icon_block;
typedef struct { int window; icon_block icondata; } icon_createblock;
enum { FALSE, TRUE, DOWNLOADS, UPLOADS, icon_HCENTRE = 8, SWI_Wimp_ResizeIcon = 77 };
#define E(x) ((void)(x))
#define BOUNDS 100
#include "bandwidth.h"
static struct meter meters[2];
unsigned bandwidthRate(const struct meter *m) { return m->current; }
const struct meter *bandwidthTotal(int way) { return &meters[way]; }
static struct {
  struct { int viewing, stats; } win;
  struct {
    struct stats stats;
    int connected, searches, utries, downloads, uploads;
    struct { int ultrapeers_aim; } settings;
    struct { int entries; unsigned shared_kbytes; } filestore;
    struct { int results; } search[2];
  } gnet;
} state, *ref = &state;
static char icons[53][32];
static int writes, created, redrawn;
static int box[BOUNDS][4];
static char *label[BOUNDS];
static unsigned clock_ = 500;
static unsigned Time_Monotonic(void) { return clock_; }
static void Icon_SetText(int win, int icon, const char *text)
{
  assert(win == 42 && strlen(text) < sizeof(icons[0]));
  strcpy(icons[icon], text);
  writes++;
}
#include "size-code.h"
static void *Wimp_CreateIcon(icon_createblock *b, int *icon)
{
  assert(b->window == 42 && created < BOUNDS);
  assert((int)strlen(b->icondata.data.indirecttext.buffer) < b->icondata.data.indirecttext.bufflen);
  label[created] = b->icondata.data.indirecttext.buffer;
  *icon = created++;
  return NULL;
}
static void Wimp_GetIconState(int win, int icon, icon_block *b)
{
  static const int template[53][4] = {
#include "stats-icons.h"
  };
  assert(win == 42);
  b->workarearect.min.x = template[icon][0];
  b->workarearect.min.y = template[icon][1];
  b->workarearect.max.x = template[icon][2];
  b->workarearect.max.y = template[icon][3];
}
static void Wimp_SetIconState(int win, int icon, int eor, int clear)
{
  (void)icon; (void)eor;
  assert(win == 42);
  redrawn += !clear;
}
static int SWI(int in, int out, int swi, int win, int icon, int x0, int y0, int x1, int y1)
{
  assert(in == 6 && !out && swi == SWI_Wimp_ResizeIcon && win == 42);
  box[icon][0] = x0; box[icon][1] = y0; box[icon][2] = x1; box[icon][3] = y1;
  return 0;
}
#include "stats-code.h"

/* Nothing may leave the page or cover anything else, at any width. */
static void checkLayout(int width)
{
  int i, j, height = statsLayout(width), across = width < 972 ? 972 : width, right = 0;
  for (i = 0; i < created; i++)
  {
    if (box[i][0] == -0xFFFF)
      continue;
    assert(box[i][0] >= 0 && box[i][2] <= across && box[i][1] >= -height && box[i][3] <= 0);
    assert(box[i][2] - box[i][0] > 60 && box[i][3] > box[i][1]);
    if (box[i][2] > right)
      right = box[i][2];
    for (j = 0; j < i; j++)
      assert(box[j][0] == -0xFFFF || box[i][0] >= box[j][2] || box[j][0] >= box[i][2] ||
             box[i][1] >= box[j][3] || box[j][1] >= box[i][3]);
  }
  assert(right >= across - 2);
}

int main(void)
{
  char size[16];
  sizeText(0, size);
  assert(!strcmp(size, "0 B"));
  sizeText(1023.96 * 1024, size);
  assert(!strcmp(size, "1024.0 KB"));
  sizeText(14.5 * 1048576, size);
  assert(!strcmp(size, "14.5 MB"));
  int i;
  created = 53;
  statsIncrement(OUT, DESCRIPTOR_PONG);
  statsIncrement(OUT, NONDESCRIPTOR_PONGFAIL);
  statsIncrement(IN, DESCRIPTOR_BYE);
  statsTick();
  assert(!writes);
  state.win.viewing = ICON_STATISTICS;
  state.win.stats = 42;
  redisplayStats();
  assert(writes == 22 && !strcmp(icons[30], "1 (50.0%)"));
  assert(!strcmp(icons[33], "1 (50.0%)") && !strcmp(icons[20], "0 (0.0%)"));
  writes = 0;
  for (i = 0; i < 500; i++) {
    statsIncrement(IN, DESCRIPTOR_QUERY);
    statsCoreIncrement();
  }
  assert(!writes);
  statsTick();
  statsTick();
  assert(writes == 7 && !strcmp(icons[14], "500 (100.0%)"));
  assert(!strcmp(icons[ICON_STATS_RENTRIES], "500"));
  state.gnet.stats.outgoing.total = 30000000;
  statsIncrement(OUT, NONDESCRIPTOR_QUERYHITFAIL);
  statsTick();
  assert(writes == 17 && !strcmp(icons[31], "1 (100.0%)"));
  assert(!strcmp(icons[21], "30.0M (100.0%)"));
  statsCreate();
  assert(created == ICONS && ICONS <= BOUNDS);
  for (i = 600; i < 6000; i += 4)
    checkLayout(i);
  assert(statsLayout(972) > statsLayout(2400));
  for (i = TEMPLATE + 2; i < ICONS; i++)
    assert(statsHelp(i) && strlen(statsHelp(i)) < 225);
  assert(!statsHelp(-1) && !statsHelp(ICONS) && !statsHelp(0));
  statsFinished(DOWNLOADS);
  clock_ += 100 * (2 * 3600 + 3 * 60 + 4);
  state.gnet.connected = 2; state.gnet.settings.ultrapeers_aim = 3;
  state.gnet.searches = 2; state.gnet.search[0].results = 7; state.gnet.search[1].results = 8;
  redrawn = 0;
  statsTick();
  assert(redrawn > 0 && !strcmp(label[VALUE_ICON(0)], "2:03:04"));
  assert(!strcmp(label[VALUE_ICON(1)], "2 of 3") && !strcmp(label[VALUE_ICON(13)], "15"));
  assert(!strcmp(label[VALUE_ICON(8)], "1") && !strcmp(label[VALUE_ICON(9)], "0"));
  redrawn = 0;
  statsTick();
  assert(!redrawn);
  return 0;
}
