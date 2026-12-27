/* Use the actual event loop with an artificial stream of Wimp events. */
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "ranges.h"
#include "poll-types.h"

enum { FALSE, TRUE, MAX_UPLOADS = 1 };
static struct {
  int quit;
  struct {
    struct download download[MAX_DOWNLOADS];
    struct upload upload[MAX_UPLOADS];
  } gnet;
} state, *ref = &state;
static unsigned int now, wait, eventCost, ioCost;
static int calls, checking, clicks, quit, downloads, uploads, checks, moving;
static struct meter meters[2];
static int monitorTicks;
static void monitorTick(void) { monitorTicks++; }
#define Time_Monotonic() now
const struct meter *bandwidthTotal(int direction) { return meters + direction; }
static void Event_PollIdle(unsigned int delay)
{
  wait = delay;
  now += clicks ? eventCost : delay;
  ref->quit = quit;
}
static int serviceNetwork(void)
{
  calls++;
  now += ioCost;
  if (moving)
    meters[BW_DOWN].bytes += 1024;
  return checking;
}
static void transferProgress(int i, int type, unsigned int done, unsigned int size)
{
  assert(!i && done == 99 && size == 100);
  if (type == ICON_DOWNLOADS)
    downloads++;
  else
    uploads++;
}
static void setDownloadStatusText(int i, char *text)
{
  assert(!i && !strcmp(text, "Checking... 50%"));
  strcpy(ref->gnet.download[i].info, text);
  checks++;
}
#include "desktop-code.h"

int main(void)
{
  int i;
  struct download *d = state.gnet.download;
  struct upload *u = state.gnet.upload;
  now = UINT_MAX - 2;
  pollDesktop();
  assert(!wait && calls == 1);
  clicks = eventCost = 1;
  for (i = 0; i < 50; i++) {
    pollDesktop();
    assert(wait == 5u - i % 5 && calls == 1 + (i + 1) / 5);
  }
  clicks = 0;
  checking = 1;
  ioCost = 17;
  pollDesktop();
  assert(wait == 5 && calls == 12);
  checking = 0;
  pollDesktop();
  assert(wait == 2 && calls == 13);
  ioCost = 0;
  moving = 1;
  pollDesktop();
  assert(wait == 5 && calls == 14);
  moving = 0;
  for (i = 0; i < 13; i++) {
    pollDesktop();
    assert(wait == 2);
  }
  quit = 1;
  pollDesktop();
  assert(wait == 5 && calls == 27);

  d->status = u->status = STATUS_CONNECTED;
  d->binary = u->binary = BINARY_YES;
  d->size = u->rangeTo = 100;
  d->received = u->currPos = 99;
  for (i = 1; i <= 100; i++) {
    d->progressPending = u->progressPending = TRUE;
    desktopProgress(i);
    assert(downloads == i / 25 && uploads == downloads);
  }
  d->progressPending = u->progressPending = TRUE;
  d->status = STATUS_STOPPED;
  assert(monitorTicks == 4);
  u->status = STATUS_COMPLETED;
  desktopProgress(UINT_MAX - 5);
  assert(downloads == 4 && uploads == 4);
  d->status = STATUS_CHECKING;
  d->checked = 50;
  d->progressPending = TRUE;
  desktopProgress(18);
  assert(!checks);
  desktopProgress(19);
  d->progressPending = TRUE;
  desktopProgress(44);
  assert(checks == 1);
  return 0;
}
