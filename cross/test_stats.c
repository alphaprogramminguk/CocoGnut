#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "stats-types.h"

typedef int window_handle;
enum { FALSE, TRUE };
static struct {
  struct { int viewing, stats; } win;
  struct { struct stats stats; } gnet;
} state, *ref = &state;
static char icons[53][32];
static int writes;
static void Icon_SetText(int win, int icon, const char *text)
{
  assert(win == 42 && strlen(text) < sizeof(icons[0]));
  strcpy(icons[icon], text);
  writes++;
}
static void shortenedStringFromInt(double n, char *text, char shifting)
{
  assert(!shifting);
  sprintf(text, "%.0f", n);
}
#include "stats-code.h"

int main(void)
{
  int i;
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
  assert(!strcmp(icons[21], "30000001 (100.0%)"));
  return 0;
}
