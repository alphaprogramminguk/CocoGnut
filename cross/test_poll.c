/* Exercise the production poll functions without the Wimp or real sockets.
   poll-types.h and poll-code.h are extracted from the app by test.sh. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ranges.h"
#include "options.h"
#include "poll-types.h"
#include "connection_lib.h"
#include "bigfile.h"
#include "pieces.h"
#include "resultview.h"

enum { FALSE, TRUE, GNET_GWEBCACHE, GNET_OUTGOING, TIMEOUT_GWEB_CONNECT,
       TIMEOUT_CONNECT, TIMEOUT_BINARY, TIMEOUT_PINGSENT };
struct options options = { .timeout = 5 };
static struct {
  struct {
    struct download download[MAX_DOWNLOADS];
    struct { int dl_max, dl_maxsingle, dl_sources; } settings;
    struct { char dir_download[16]; } config;
    struct { int results; struct result *array; } search[1];
    int searches;
    int dl_trying;
    struct upload upload[1];
    struct gnet { int status, binary, type, timeout, timeout_ping; } array[1];
  } gnet;
  struct { int viewing; } win;
} state, *ref = &state;
static unsigned int now = 0xfffffc00u;
static int completed, expired, reads, writes, stalled, closed, requestWrites;

static unsigned int Time_Monotonic(void) { return now; }
#define debug(...) ((void)0)
#define debugRaw(...) ((void)0)
#define transferProgress(...) ((void)0)
#define processHeader(...) abort()
#define uploadFillBuffer(...) abort()
#define errorReport(...) abort()
#define clearUpload(...) abort()
#define removeTry(...) abort()
#define closeConnection(...) abort()
#define sendPing(...) abort()
#define GUIlistRemoveRow(...) abort()
#define checkWindowHeight(...) abort()
#define streamFree(...) abort()
static int ignored;
static int transferPartLost(int num) { assert(!num); return ignored; }
#define downloadNextPart(...) (abort(), 0) /* See test_partial.c */
static int chunk, stopAfter, failure, ticks, retry, lost, decodes, input, decoded;
static void downloadDecodeBinary(int n, char *buf, int len)
{
  struct download *d = &ref->gnet.download[n];
  unsigned int skip = d->skip < (unsigned int)len ? d->skip : (unsigned int)len;
  int i;
  assert(!n && len > 0 && len <= 16384);
  for (i = 0; i < len; i++)
    assert((unsigned char)buf[i] == (unsigned char)decoded++);
  decodes++;
  d->skip -= skip;
  d->received += len - skip;
  assert(d->received <= d->size);
  if (retry)
    d->status = STATUS_RESERVED;
  else if (d->received == d->size)
    d->status = STATUS_STOPPED;
}
static void transferLost(int n, int type)
{
  assert(!n && type == ICON_DOWNLOADS && failure && decoded == input);
  lost++;
}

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

int socketSendData(int socket, void *buf, int length)
{
  static const int wanted[] = {10, 7, 7, 10}, sent[] = {3, 0, 7, 10};
  static const int offset[] = {0, 3, 3, 10};
  if (socket == 9) {
    assert(length == (requestWrites ? 4 : 7));
    assert(!memcmp(buf, requestWrites ? "1234" : "GET1234", length));
    return requestWrites++ == 0 ? 3 : requestWrites == 2 ? 0 : 4;
  }
  assert(!socket && writes < 4 && length == wanted[writes]);
  assert(buf == ref->gnet.upload->buf + offset[writes]);
  return sent[writes++];
}

int socketReadData(int socket, void *buf, int length)
{
  int i;
  assert(!socket && buf && length > 0);
  reads++;
  now += ticks;
  if (stalled || (stopAfter && reads > stopAfter))
    return failure ? -1 : 0;
  if (chunk && length > chunk)
    length = chunk;
  for (i = 0; i < length; i++)
    ((unsigned char *)buf)[i] = input++;
  return length;
}

void closeSocket(int socket) { assert(socket == 9); closed++; }
int socketClosed(int socket) { assert(!socket); return 0; }
int socketReadLine(int socket, void *buf, int cap, char eol, int *status, int *length)
{ (void)socket; (void)buf; (void)cap; (void)eol; (void)status; (void)length; abort(); }
int socketConnectToAddr(int ip, int port) { (void)ip; (void)port; abort(); }
int socketCheckState(int socket) { (void)socket; abort(); }
int bigWrite(int file, const void *buf, int length, unsigned int pos)
{ (void)file; (void)buf; (void)length; (void)pos; abort(); }
int bigRead(int file, void *buf, int length, unsigned int pos)
{ (void)file; (void)buf; (void)length; (void)pos; abort(); }
int bigTruncate(int file, unsigned int pos) { (void)file; (void)pos; abort(); }
#define updateStatusIcons(...) ((void)0)
#define decrementDownloads(num) assert((num) == 0)
#define rangeStatus(num) assert((num) == 0)
static int discovery, localError, starts;
#define discoveryEnabled() discovery
#define sendPush(num) "Push route lost"
#define searchStatusChanged() ((void)0)
#define setTransferRetryTime(...) ((void)0)
#define setDownloadStatusText(...) ((void)0)
#define startData(...) abort()
#define FETCH_TREE 1
#define CHECK_PREFIX 2
#define PART_WHOLE 0
#define PART_UNKNOWN 1
#define PART_RIGHT 2
#define httpHasWord(...) (abort(), 0)
#define bigOpen(...) (abort(), 0)
#define releaseSockets(d) assert(!(d)->ranges)
#define discardTree(d) abort()
static unsigned int verified;
#define piecesVerified(p) verified
#define piecesCulprit(p) 1
#define MAX_FILESIZE 0xfffffffeu
#define activeDownloads() 0
#define discoveryForget(num) ((void)(num))
#define statsFinished(type) ((void)0)
#define downloadOffer(result) (abort(), -1)
#define charsetToLocal(name,lost) (*(lost) = 0, strdup(name))
#define nameForFont(name) NULL
#define convertFilenameROS(name,out,flag) strcpy(out, name)
#define matchSource(...) abort()
#define reservedPath(...) FALSE
#define createDownloadLine(d,pos) (pos)
static void downloadFlipPosition(int num)
{
  struct download *d = &ref->gnet.download[num];
  assert(!d->queued);
  d->queued = TRUE;
  d->status = STATUS_RESERVED;
}
static void downloadCloseConnection(int num, const char *reason, int enqueue)
{
  (void)reason;
  if (enqueue)
    downloadFlipPosition(num);
  else
    ref->gnet.download[num].status = STATUS_STOPPED;
}
static int downloadReady(int num)
{
  starts++;
  if (localError)
    downloadCloseConnection(num, "Directory clash", FALSE);
  return !localError;
}
static int downloadExtent(const char *path, unsigned int *extent)
{
  (void)path;
  *extent = 11;
  return TRUE;
}
static void downloadPause(int num)
{
  downloadFlipPosition(num);
  ref->gnet.download[num].paused = TRUE;
}
int bigClose(int file) { (void)file; abort(); }
static void startSingle(int num, struct wireHost host)
{
  assert(!num && host.ip == 2);
  ref->gnet.download[num].status = STATUS_CONNECTING;
}
int transferSendData(int num, char *buf, int length, int type, char ignoreFull);
void uploadPoll(int num);
#include "poll-code.h"

static void repair(void)
{
  struct download *d = ref->gnet.download;
  struct sourceSlots slots;
  int i, used[MAX_DOWNLOADS];
  memset(ref->gnet.download, 0, sizeof(ref->gnet.download));
  d->status = STATUS_CONNECTED;
  d->file = 7;
  d->pieces = (struct pieces *)d;
  d->sources.count = d->sources.ready = 2;
  d->sources.host[0].ip = 1;
  d->sources.host[1].ip = 2;
  d->sources.root.present = 2;
  d->received = 99;
  sourceFailed(&d->sources, 2, now);
  retryPiece(0, 1);
  assert(d->queued && d->pieces && d->file == 7 && d->sources.root.present == 2);
  assert(d->repair == 100 && d->sources.excluded == 1 && d->sources.bad[0] == 1);
  downloadSlots(&slots, used, NULL);
  assert(!slots.count);
  d->queued = FALSE;
  d[1].status = STATUS_CONNECTING;
  d[1].peer.ip = 2;
  now += 1500;
  downloadStart(0);
  assert(d->queued && d->badPieces == 1 && d->sources.excluded == 1);
  d->queued = FALSE;
  d[1].status = STATUS_DOINGSODALL;
  downloadStart(0);
  assert(!d->queued && d->peer.ip == 2 && d->preparing == CHECK_PREFIX);
  for (i = 0; i < 3; i++) {
    d->status = STATUS_CONNECTED;
    d->queued = FALSE;
    d->accepted = TRUE;
    d->part = PART_UNKNOWN;
    strcpy(d->sha1, "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567");
    if (!i)
      downloadHeader(0, "Content-URN", "urn:sha1:BAD");
    else if (i == 1)
      downloadHeader(0, "Content-Range", "bytes 1-100/101");
    else
      downloadHeadersReceived(0);
    assert(d->queued && d->sources.score[1].failures == (unsigned int)i + 2);
  }
  d->queued = FALSE;
  d->sources.count = d->sources.ready = 1;
  repairPiece(0);
  assert(d->status == STATUS_STOPPED && !d->queued);
}

static void startup(void)
{
  struct download *d = ref->gnet.download;
  struct result hit = {0};
  struct wireHost saved[2];
  int i;
  for (i = 0; i < 6; i++) {
    memset(d, 0, sizeof(*d));
    d->size = 100;
    d->sha1[0] = 'A';
    d->flagPush = i != 3;
    discovery = i == 2 || i == 4;
    localError = i == 4;
    starts = 0;
    downloadInitial(0, i == 0, i != 5);
    assert(starts == (i != 0) && d->queued == (i != 5));
    assert(d->paused == (i == 0 || i == 1 || i == 4));
    if (!i)
      assert(d->received == 11);
    if (i == 5)
      assert(d->status == STATUS_STOPPED);
  }

  memset(ref->gnet.download, 0, sizeof(ref->gnet.download));
  hit.filename = "explicit";
  hit.size = 1234;
  strcpy(hit.sha1, "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567");
  hit.root.present = 2;
  saved[0].port = saved[1].port = 6346;
  assert(wireParseAddress("9.8.7.6", &saved[0].ip, &saved[0].port));
  assert(wireParseAddress("9.8.7.5", &saved[1].ip, &saved[1].port));
  assert(downloadRestore(&hit, TRUE, saved, 2));
  hit.filename = "plain";
  hit.root.present = 0;
  assert(downloadRestore(&hit, FALSE, saved, 0));
  assert(d->paused && d->sources.root.present == 2 && d->sources.count == 2);
  assert(d->sources.host[0].ip == saved[0].ip && d->sources.host[1].ip == saved[1].ip);
  assert(!d[1].paused && d[1].queued && !d[1].sources.count && !d[1].sources.root.present);
  assert(strcmp(d->pathname, d[1].pathname));
  for (i = 0; i < 2; i++) {
    free(d[i].filename);
    free(d[i].localname);
    free(d[i].filename_riscos);
    free(d[i].pathname);
  }
}

static void schedule(void)
{
  struct download *d = ref->gnet.download, *other = d + 1;
  struct ranges *a, *b;
  struct wireHost peers[MAX_SOURCES] = {{0}};
  int i;
  d->socket = 9;
  d->request = strdup("GET1234");
  d->requestLength = 7;
  d->timeout = 123;
  for (i = 0; i < 3; i++) {
    transferConnectionPoll(0, ICON_DOWNLOADS);
    assert(!!d->request == (i < 2) && d->timeout == 123);
  }
  assert(d->sample.slow == 1 && !d->sources.score[0].failures);
  d->file = 4;
  d->pieces = (struct pieces *)d;
  d->size = 999999;
  d->sha1[0] = 'A';
  d->sources.count = d->sources.ready = 2;
  d->sources.host[1].ip = 2;
  ref->gnet.settings.dl_sources = ref->gnet.settings.dl_max = 2;
  ref->gnet.settings.dl_maxsingle = 1;
  other->status = STATUS_CONNECTING;
  other->peer.ip = 2;
  now += 100;
  downloadSchedule(0);
  ref->gnet.settings.dl_max = 3;
  now += 100;
  downloadSchedule(0);
  assert(!d->ranges && !closed);
  other->status = STATUS_DOINGSODALL;
  a = rangesStart(peers, 8, 0, d->size);
  b = rangesStart(peers, 4, 0, d->size);
  assert(a && b);
  now += 100;
  downloadSchedule(0);
  assert(!d->ranges && !closed && d->socket == 9);
  rangesFree(a);
  rangesFree(b);
  d->repair = 4000;
  verified = 3999;
  now += 100;
  downloadSchedule(0);
  assert(!d->ranges && !closed);
  verified = 4000;
  now += 100;
  downloadSchedule(0);
  assert(d->ranges && rangesActive(d->ranges) == 2 && closed == 1 && d->socket == -1);
  assert(d->received == 4096 && d->file == 4 && d->pieces == (struct pieces *)d);
  rangesFree(d->ranges);
  d->ranges = NULL;
  d->socket = 9;
  sourceWhole(&d->sources, 2);
  now += 100;
  downloadSchedule(0);
  assert(!d->ranges && closed == 1);
  d->sources.score[1].whole = d->sources.score[1].tried = 0;
  ref->gnet.settings.dl_sources = 1;
  memset(&d->sample, 0, sizeof(d->sample));
  d->sample.last = now;
  for (i = 1; i <= 15; i++) {
    now += 100;
    sourceObserve(&d->sources, 1, &d->sample, now, 8, 0);
    downloadSchedule(0);
    assert(closed == 1 + (i == 15));
  }
  assert(d->status == STATUS_CONNECTING && d->sources.score[0].cooling);
}

static void batches(void)
{
  struct download *d = ref->gnet.download;
  memset(d, 0, sizeof(*d));
  d->status = STATUS_CONNECTED;
  d->binary = BINARY_YES;
  d->size = d->end = 1000000;
  d->push = TRUE;
  bandwidthSet(0, 0);
  stalled = reads = decodes = decoded = input = 0;
  transferConnectionPoll(0, ICON_DOWNLOADS);
  assert(reads == 8 && decodes == 4 && decoded == 65536 && !d->limited);

  chunk = 700;
  reads = decodes = 0;
  transferConnectionPoll(0, ICON_DOWNLOADS);
  assert(reads == 8 && decodes == 1 && decoded == 65536 + 5600);
  assert(d->bodyBytes == 1400 && d->sources.push.bytes == d->received);

  bandwidthSet(2, 0);
  bandwidthPoll(now += 100, 1, 0);
  reads = decodes = 0;
  transferConnectionPoll(0, ICON_DOWNLOADS);
  assert(reads == 3 && decodes == 1 && decoded == 65536 + 5600 + 2048 && d->limited);
  assert(!bandwidthGrant(BW_DOWN, 1));
  bandwidthSet(0, 0);

  now = 0xffffffffu;
  ticks = 1;
  reads = decodes = 0;
  transferConnectionPoll(0, ICON_DOWNLOADS);
  assert(reads == 2 && decodes == 1 && decoded == input && now == 1 && !d->limited);
  ticks = 3;
  reads = decodes = 0;
  transferConnectionPoll(0, ICON_DOWNLOADS);
  assert(reads == 1 && decodes == 1 && decoded == input);

  ticks = reads = decodes = 0;
  stopAfter = 2;
  transferConnectionPoll(0, ICON_DOWNLOADS);
  assert(reads == 3 && decodes == 1 && decoded == input && !lost);
  failure = 1;
  reads = decodes = 0;
  transferConnectionPoll(0, ICON_DOWNLOADS);
  assert(reads == 3 && decodes == 1 && lost == 1 && d->received == (unsigned int)input);
  retry = 1;
  reads = decodes = 0;
  transferConnectionPoll(0, ICON_DOWNLOADS);
  assert(reads == 3 && decodes == 1 && lost == 1 && d->status == STATUS_RESERVED);
  stopAfter = failure = chunk = reads = decodes = 0;
  d->status = STATUS_CONNECTED;
  transferConnectionPoll(0, ICON_DOWNLOADS);
  assert(reads == 2 && decodes == 1 && d->status == STATUS_RESERVED);

  retry = reads = decodes = 0;
  d->status = STATUS_CONNECTED;
  d->size = d->end = 0xfffffffeu;
  d->received = d->size - 1;
  d->skip = 16384;
  transferConnectionPoll(0, ICON_DOWNLOADS);
  assert(reads == 3 && decodes == 2 && !d->skip && d->received == d->size);
  assert(d->status == STATUS_STOPPED && decoded == input && d->sources.push.bytes == (unsigned int)input);
}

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
  d->size = d->end = 1000000;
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
      assert(!d->sample.slow && !d->sample.elapsed && !d->sample.quiet);
      assert(d->received == 4096 && !d->bodyBytes && d->limited);
      assert((unsigned int)d->timeout == now + 500);
      bandwidthPoll(now, 2, 0);
      transferConnectionPoll(0, ICON_DOWNLOADS);
      assert(reads == 8 && d->limited);
    }
  }
  /* A host that ignores a request for the next part has not failed. */
  ref->gnet.download->status = STATUS_CONNECTED;
  ref->gnet.download->binary = BINARY_INIT;
  ref->gnet.download->timeout = Time_Monotonic();
  ignored = 1;
  timeoutCheck(ICON_DOWNLOADS, 0);
  assert(expired == 1);
  ref->gnet.download->binary = BINARY_YES;
  timeoutCheck(ICON_DOWNLOADS, 0);
  assert(expired == 2);
  ignored = 0;
  expired = 1;
  assert(reads == 14 && d->sources.stats[0].bytes == 4096 && d->sources.meter.bytes == 4096);
  schedule();
  repair();
  startup();
  batches();
  puts("Transfer poll tests passed");
  return 0;
}
