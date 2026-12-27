#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "monitor-types.h"

enum { FALSE, TRUE };
static struct {
  struct { int viewing, smon; } win;
  struct monitor monitor;
} state, *ref = &state;
static int errors, deleted, views, paints, lowMemory;
static void *allocate(size_t n, size_t size)
{
  return lowMemory ? NULL : calloc(n, size);
}
#define calloc allocate
#define errorReportFatal(n,s) abort()
#define errorReport(n,s) errors++
#define charsetToLocal(s,p) strdup(s)
#define copyText(dest,n,src) strcpy(dest,src)
static void monitorView(void) { views++; }
static void Window_ForceWholeRedraw(int win) { assert(win == 7); paints++; }
static void Wimp_DeleteIcon(int win, int i)
{
  assert(win == 7 && i > 0 && i <= state.monitor.entries);
  assert(strlen(state.monitor.indir + (i - 1) * MONITOR_INDIRSIZE) < MONITOR_INDIRSIZE);
  deleted++;
}
#include "monitor-code.h"

int main(void)
{
  int i;
  state.win.smon = 7;
  monitorInit();
  monitorNewEntry("hidden");
  monitorTick();
  monitorResize("3");
  assert(!paints && !views && !deleted && state.monitor.entries == MONITOR_ENTRIES);
  state.win.viewing = ICON_MONITOR;
  for (i = 0; i < 100; i++)
    monitorNewEntry("old");
  monitorNewEntry("new");
  monitorTick();
  monitorTick();
  assert(paints == 1);
  state.monitor.active = FALSE;
  monitorResize("0");
  monitorResize("-1");
  monitorResize("1000");
  monitorResize("5x");
  lowMemory = 1;
  monitorResize("2");
  assert(errors == 5 && !views && !deleted && state.monitor.entries == MONITOR_ENTRIES);
  lowMemory = 0;
  monitorResize("2");
  monitorResize("2");
  assert(deleted == MONITOR_ENTRIES && views == 1 && paints == 2);
  assert(!strcmp(state.monitor.indir, "old"));
  monitorResize("3");
  monitorNewEntry("disabled");
  assert(!state.monitor.active && !state.monitor.indir[0]);
  assert(!strcmp(state.monitor.indir + 2 * MONITOR_INDIRSIZE, "new"));
  free(state.monitor.indir);
  return 0;
}
