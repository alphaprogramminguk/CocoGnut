/* Exercise the production poll functions without the Wimp or real sockets.
   poll-types.h and poll-code.h are extracted from the app by test.sh. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ranges.h"
#include "options.h"
#include "poll-types.h"

enum { FALSE, TRUE, GNET_GWEBCACHE, GNET_OUTGOING, TIMEOUT_GWEB_CONNECT,
       TIMEOUT_CONNECT, TIMEOUT_BINARY, TIMEOUT_PINGSENT };
struct options options = { .timeout = 5 };
static struct {
  struct {
    struct download download[1];
    struct upload upload[1];
    struct gnet { int status, binary, type, timeout, timeout_ping; } array[1];
  } gnet;
  struct { int viewing; } win;
} state, *ref = &state;
static unsigned int now = 0xfffffc00u;
static int completed, expired, reads, writes, stalled;

#define Time_Monotonic() now
#define debug(...) ((void)0)
#define debugRaw(...) ((void)0)
#define transferProgress(...) ((void)0)
#define socketClosed(...) 0
#define socketReadLine(...) (abort(), -1)
#define processHeader(...) abort()
#define transferLost(...) abort()
#define uploadFillBuffer(...) abort()
#define errorReport(...) abort()
#define clearUpload(...) abort()
#define removeTry(...) abort()
#define closeConnection(...) abort()
#define sendPing(...) abort()
#define GUIlistRemoveRow(...) abort()
#define checkWindowHeight(...) abort()
#define streamFree(...) abort()
#define downloadDecodeBinary(n, buf, len) (ref->gnet.download[n].received += (len))

static void transferCloseConnection(int num, char *reason, int retry, int type)
{
  assert(num == 0);
  if (type == ICON_UPLOADS) {
    assert(!retry && !strcmp(reason, "Completed"));
    completed++;
  } else {
    assert(type == ICON_DOWNLOADS && retry && !strcmp(reason, "Data timeout"));
    expired++;
  }
}

static int socketSendData(int socket, char *buf, int length)
{
  static const int wanted[] = {10, 7, 7, 10}, sent[] = {3, 0, 7, 10};
  static const int offset[] = {0, 3, 3, 10};
  assert(!socket && writes < 4 && length == wanted[writes]);
  assert(buf == ref->gnet.upload->buf + offset[writes]);
  return sent[writes++];
}

static int socketReadData(int socket, char *buf, int length)
{
  assert(!socket && buf && length > 0);
  reads++;
  return stalled ? 0 : length;
}

void uploadPoll(int num);
#include "poll-code.h"

int main(void)
{
  struct upload *u = ref->gnet.upload;
  struct download *d = ref->gnet.download;
  char data[20] = {0};
  int i;
  bandwidthSet(1, 1);
  bandwidthPoll(now, 0, 0);
  u->buf = data;
  u->bufSize = u->rangeTo = sizeof(data);
  now++;
  for (i = 0; i < 4; i++) {
    bandwidthPoll(now, 0, 1);
    uploadPoll(0);
    assert(u->currPos == (i < 2 ? 3u : 10u) && u->meter.bytes == u->currPos);
    assert(!!u->limited == (i >= 2) && !completed);
  }
  bandwidthPoll(++now, 0, 1);
  uploadPoll(0);
  assert(completed == 1 && writes == 4 && u->bufPos == 20);
  assert(u->meter.bytes == 20 && bandwidthTotal(BW_UP)->bytes == 20);

  // Two files sharing 1 KiB/s: the 4 KiB progress window takes eight
  // seconds, longer than the five-second peer timeout. Then stop sending.
  d->binary = BINARY_YES;
  d->status = STATUS_CONNECTED;
  d->sources.count = 1;
  d->peer.ip = d->sources.host[0].ip = 1;
  timeoutReset(ICON_DOWNLOADS, 0);
  for (i = 1; i <= 14; i++) {
    stalled = i > 8;
    bandwidthPoll(now += 100, 2, 0);
    transferConnectionPoll(0, ICON_DOWNLOADS);
    bandwidthUsed(BW_DOWN, NULL, NULL, bandwidthGrant(BW_DOWN, 65536));
    timeoutCheck(ICON_DOWNLOADS, 0);
    assert(expired == (i == 14));
    if (i == 7)
      assert(d->bodyBytes == 3584 && (unsigned int)d->timeout == now + 400);
    if (i == 8) {
      assert(d->received == 4096 && !d->bodyBytes && d->limited);
      assert((unsigned int)d->timeout == now + 500);
      bandwidthPoll(now, 2, 0);
      transferConnectionPoll(0, ICON_DOWNLOADS);
      assert(reads == 8 && d->limited);
    }
  }
  assert(reads == 14 && d->sources.stats[0].bytes == 4096 && d->sources.meter.bytes == 4096);
  puts("Transfer poll tests passed");
  return 0;
}
