/* Partial and completed files on an in-memory disc, through the real download,
   pieces and bg_file code. partial-code.h is extracted from the app by test.sh. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ranges.h"
#include "options.h"
#include "poll-types.h"
#include "connection_lib.h"
#include "bigfile.h"
#include "resultview.h"

/* Everything but the network fetch of the tree. */
#define piecesStart realStart
#define piecesFetch realFetch
#include "pieces.c"
#undef piecesStart
#undef piecesFetch
struct pieces *piecesStart(struct wireHost host, unsigned int now);
enum pieceResult piecesFetch(struct pieces *p, unsigned int now, const char *version,
                             const char *hash, unsigned int size, const struct tthRoot *root);

enum { FALSE, TRUE };
#define PIECE 65536u
#define SIZE (4 * PIECE)
#define SONG "Downloading.Song/mp3"
struct options options = { .timeout = 5, .tiger = 1 };
static struct {
  struct {
    struct download download[MAX_DOWNLOADS];
    struct { char *dir_complete; int dl_max, dl_maxsingle, dl_sources, retry_eof, retry_503, retry_error; } settings;
    struct { char *dir_download; } config;
    struct upload upload[1];
    struct { int results; struct result *array; } search[1];
    int searches, dl_trying, dl_stopped, dl_queued, downloads;
  } gnet;
  struct { int viewing, download, downqueue; } win;
  struct {
    struct {
      char *directory, *directory_to, *selection;
      int searching, operation, options;
    } filerAction;
  } gui;
} state, *ref = &state;
static struct download *d = state.gnet.download;
static unsigned int now = 1000, span, lowest;
static int errors, noTree, crossDisc, writeError;
static unsigned char sample[SIZE];
static struct file { char name[64]; unsigned char data[SIZE]; unsigned int size; } disc[4];

static struct file *find(const char *name)
{
  int i;
  for (i = 0; i < 4; i++)
    if (disc[i].name[0] && !strcasecmp(disc[i].name, name))
      return &disc[i];
  return NULL;
}

static struct file *put(const char *name, unsigned int length)
{
  struct file *f = find(name);
  int i;
  for (i = 0; !f; i++)
    if (!disc[i].name[0])
      f = &disc[i];
  strcpy(f->name, name);
  memcpy(f->data, sample, length);
  f->size = length;
  return f;
}

int bigOpen(const char *name, int mode)
{
  struct file *f = find(name);
  if (mode == BIG_CREATE)
    f = put(name, 0);
  return f ? f - disc + 1 : 0;
}
int bigClose(int file) { assert(file); return 1; }
int bigSize(const char *name, unsigned int *size)
{
  struct file *f = find(name);
  *size = f ? f->size : 0xdead;
  return f != NULL;
}
int bigRead(int file, void *buf, int length, unsigned int position)
{
  assert(position + length <= disc[file-1].size);
  memcpy(buf, disc[file-1].data + position, length);
  return length;
}
int bigWrite(int file, const void *buf, int length, unsigned int position)
{
  struct file *f = &disc[file-1];
  assert(position == f->size && position + length <= SIZE);
  memcpy(f->data + position, buf, length);
  f->size += writeError ? length / 2 : length;
  return !writeError;
}
int bigTruncate(int file, unsigned int size)
{
  assert(size <= disc[file-1].size);
  disc[file-1].size = size;
  if (size < lowest)
    lowest = size;
  return 1;
}
static void *move(const char *from, const char *to)
{
  if (crossDisc && strncmp(to, "Downloading.", 12))
    return "Cross-disc";
  assert(find(from) && !find(to));
  strcpy(find(from)->name, to);
  return NULL;
}

/* A host that sends at most so much of the file in each reply. */
static struct {
  unsigned int most, at, end;
  const char *status, *connection;
  int claim, requests, connections, line, vanish, gone;
} host;

int socketConnectToAddr(int ip, int port)
{
  (void)ip; (void)port;
  host.connections++;
  host.gone = 0;
  return 9;
}
void closeSocket(int socket) { (void)socket; }
int socketSendData(int s, void *b, int n)
{
  char text[2048], *range;
  assert(s == 9 && n < (int)sizeof(text));
  memcpy(text, b, n);
  text[n] = 0;
  assert(strstr(text, "\r\nConnection: Keep-Alive\r\n"));
  range = strstr(text, "\r\nRange: bytes=");
  host.at = range ? strtoul(range + 15, NULL, 10) : 0;
  host.end = SIZE - host.at > host.most ? host.at + host.most : SIZE;
  host.line = 0;
  host.requests++;
  if (host.vanish && host.requests > 1)
    host.gone = 1;
  return n;
}
int socketReadData(int s, void *b, int n)
{
  assert(s == 9 && n > 0);
  if (host.at == host.end)
    return 0;
  if ((unsigned int)n > host.end - host.at)
    n = host.end - host.at;
  memcpy(b, sample + host.at, n);
  host.at += n;
  return n;
}
int socketClosed(int s) { (void)s; return host.gone; }
int socketCheckState(int s) { (void)s; abort(); }
int socketReadLine(int s, void *b, int c, char e, int *t, int *n)
{
  assert(s == 9 && e == 1);
  *t = !host.gone;
  *n = 0;
  if (host.gone)
    return 0;
  switch (host.line++) {
    case 0: snprintf(b, c, "%s 206 Partial Content\r", host.status); break;
    case 1: snprintf(b, c, "Content-Length: %u\r", host.end - host.at + host.claim); break;
    case 2: snprintf(b, c, "Content-Range: bytes %u-%u/%u\r", host.at, host.end - 1, SIZE); break;
    case 3: snprintf(b, c, "%s\r", host.connection); break;
    default: strcpy(b, "\r");
  }
  *n = strlen(b) + 1;
  return 0;
}

typedef struct {
  struct { int size, sender, action; } header;
  union { int words[59]; char bytes[236]; } data;
} message_block;
typedef struct { struct { message_block message; } data; } event_pollblock;
typedef int task_handle;
#define message_FILEROPENDIR 1024
#define filing_NOTFOUND 0
#define filing_DIRECTORY 2
#define Filing_GetObjType(path) (find(path) ? 1 : filing_NOTFOUND)
#define Wimp_SendMessage(...) 0
#define Wimp_StartTask(command) NULL
#define E(call) ((void)taskhandle)
#define SWI(in, out, swi, reason, from, to) move(from, to)
#define VERSION "test"
#define debug(...) ((void)0)
#define errorReport(...) (errors++)
#define Time_Monotonic() (now)
#define updateStatusIcons(...) ((void)0)
#define searchStatusChanged() ((void)0)
#define timeoutReset(...) ((void)0)
#define discoveryForget(num) ((void)0)
#define statsFinished(type) ((void)0)
#define discoveryEnabled() 0
#define detailsForget(num) ((void)0)
#define sendPush(num) "No push"
#define setFileType(num) ((void)0)
#define getHostname(ip, text) strcpy(text, "host")
#define setDownloadStatusText(num, text) snprintf(d[num].info, 64, "%s", text)
#define charsetToLocal(name, lost) (*(lost) = 0, strdup(name))
#define nameForFont(name) NULL
#define convertFilenameROS(name, out, flag) strcpy(out, name)
#define createDownloadLine(d, pos) (pos)
#define GUIlistRemoveRow(...) ((void)0)
#define checkWindowHeight(...) ((void)0)
#define MAX_FILESIZE 0xfffffffeu

static void *Filing_CanonicalisePath(const char *path, char *out, int size, int *spare)
{
  if (out)
    snprintf(out, size, "%s", path);
  else
    *spare = -(int)strlen(path);
  return NULL;
}

struct pieces *piecesStart(struct wireHost host, unsigned int time)
{
  struct pieces *p = noTree ? NULL : calloc(1, sizeof(*p));
  (void)host; (void)time;
  if (!p)
    return NULL;
  allocated++;
  p->socket = -1;
  return p;
}
enum pieceResult piecesFetch(struct pieces *p, unsigned int time, const char *version,
                             const char *hash, unsigned int size, const struct tthRoot *root)
{
  struct tth context;
  unsigned int i, count = SIZE / span;
  (void)time; (void)version; (void)hash; (void)root;
  assert(size == SIZE);
  p->tree = malloc(sizeof(*p->tree) + count * 24);
  p->tree->span = span;
  p->tree->count = count;
  for (i = 0; i < count; i++) {
    tthInit(&context);
    tthUpdate(&context, sample + i * span, span);
    tthFinal(&context, p->tree->hashes[i]);
  }
  p->size = size;
  tthInit(&p->context);
  return PIECE_OK;
}

#include "bg_file.h"
#define BG_FILE_TEST
#include "bg_file.c"
int activeDownloads(void) { return 0; }
void downloadStart(int num);
void downloadPause(int num);
void decrementDownloads(int num);
void downloadFlipPosition(int num);
void transferCompleted(int num);
void setTransferRetryTime(int num, int time);
void downloadCloseConnection(int num, char reason[], int enqueue);
#pragma GCC diagnostic ignored "-Wsign-compare" /* As the app is built */
#define socketGetError() "by the other end"
static int lost;
static void transferCloseConnection(int num, char *reason, int retry, int type)
{
  assert(type == ICON_DOWNLOADS && !strcmp(reason, "Connection closed (by the other end)"));
  lost++;
  downloadCloseConnection(num, reason, retry);
}
void copyText(char *out, int size, const char *text) { snprintf(out, size, "%s", text); }
static void processHeader(int num, char *line, int type)
{
  char *data = strchr(line, ':');
  void downloadReplyReceived(int num, char *line);
  void downloadHeader(int num, const char *header, const char *data);
  void downloadHeadersReceived(int num);
  assert(type == ICON_DOWNLOADS);
  if (!strncmp(line, "HTTP/", 5))
    downloadReplyReceived(num, line);
  else if (!*line)
    downloadHeadersReceived(num);
  else {
    *data++ = 0;
    downloadHeader(num, line, data + strspn(data, " "));
  }
}
#define debugRaw(...) ((void)0)
#define PART_WHOLE 0
#define PART_UNKNOWN 1
#define PART_RIGHT 2
#define uploadPoll(...) abort()
#define uploadCloseConnection(...) abort()
int convertFilenameURI(char *in, char *out, int a, int b)
{ (void)in; (void)out; (void)a; (void)b; abort(); }
int downloadNextPart(int num);
void transferConnectionPoll(int num, int type);
int transferSendData(int num, char *buf, int length, int type, char ignoreFull);
#include "partial-code.h"

static void offer(const char *name, char hash, int trusted, int sources)
{
  struct result hit = {0};
  int i;
  hit.filename = (char *)name;
  hit.localname = (char *)name;
  hit.size = SIZE;
  memset(hit.sha1, hash, 32);
  hit.root.present = trusted ? 2 : 1;
  hit.port = 6346;
  assert(wireParseAddress("9.8.7.6", &hit.ip, &hit.port));
  for (i = 0; i < sources; i++) {
    ((unsigned char *)&hit.ip)[3] = i + 1;
    downloadFile(&hit);
  }
}

/* Up to the point where the peer starts to send. */
static void connected(int num)
{
  int i;
  for (i = 0; d[num].preparing; i++) {
    assert(i < 100);
    downloadPreparePoll(num);
  }
  if (d[num].status != STATUS_CONNECTING)
    return;
  assert(!d[num].ranges);
  d[num].status = STATUS_CONNECTED;
  ref->gnet.downloads++;
  ref->gnet.dl_trying--;
  if (!d[num].file)
    d[num].file = bigOpen(d[num].pathname, d[num].received ? BIG_UPDATE : BIG_CREATE);
}

/* The peer sends the right data up to here, then this much rubbish. */
static void feed(unsigned int to, unsigned int rubbish)
{
  char buf[1024];
  while (d->status == STATUS_CONNECTED && d->received < to + rubbish) {
    unsigned int left = d->received < to ? to - d->received : to + rubbish - d->received;
    int bad = d->received >= to;
    int n = left < sizeof(buf) ? left : sizeof(buf);
    memcpy(buf, sample + d->received, n);
    if (bad)
      memset(buf, 0xee, n);
    downloadDecodeBinary(0, buf, n);
  }
}

static void again(void)
{
  assert(d->queued && !d->file && !d->pieces);
  now += 100000;
  if (d->paused)
    downloadResume(0);
  else {
    downloadFlipPosition(0);
    ref->gnet.dl_trying++;
    downloadStart(0);
  }
  connected(0);
}

static void finish(void)
{
  int i;
  for (i = 0; d->status != STATUS_CHECKING; i++) {
    assert(i < 5 && d->status == STATUS_CONNECTED);
    feed(SIZE, 0);
    connected(0);
  }
  assert(find(SONG)->size == SIZE && !memcmp(find(SONG)->data, sample, SIZE));
}

static void reset(void)
{
  int i;
  for (i = 0; i < MAX_DOWNLOADS; i++)
    if (d[i].status != STATUS_DOINGSODALL)
      clearDownload(i);
  assert(!allocated);
  assert(!ref->gnet.dl_trying && !ref->gnet.dl_stopped && !ref->gnet.dl_queued && !ref->gnet.downloads);
  memset(d, 0, sizeof(state.gnet.download));
  memset(disc, 0, sizeof(disc));
  span = PIECE;
  lowest = SIZE;
  errors = noTree = crossDisc = writeError = 0;
  ref->gnet.settings.dl_sources = 1;
}

static void partials(void)
{
  int trusted, pause;
  for (trusted = 0; trusted < 2; trusted++)
    for (pause = 0; pause < 2; pause++) {
      /* 1000 bad bytes, a disconnection, then an honest peer. */
      reset();
      offer("Song/mp3", 'A', trusted, 1);
      connected(0);
      feed(PIECE + 7192, 1000);
      assert(d->received == 73728);
      if (pause)
        downloadPause(0);
      else
        downloadCloseConnection(0, "Lost", TRUE);
      again();
      assert(d->received == 73728 && lowest == SIZE); /* Nothing is known to be bad yet */
      feed(2 * PIECE, 0);
      assert(d->received == PIECE && lowest == PIECE && d->badPieces == 1);
      connected(0);
      finish();
      assert(lowest == PIECE && d->badPieces == 1);

      /* Good progress survives any number of short connections. */
      reset();
      offer("Song/mp3", 'A', trusted, 1);
      connected(0);
      while (d->received < SIZE - 5000) {
        unsigned int had = d->received;
        feed(had + 5000, 0);
        downloadCloseConnection(0, "Lost", TRUE);
        again();
        assert(d->received == had + 5000);
      }
      finish();
      assert(lowest == SIZE);

      /* What we found stays, but our own part of the same piece does not. */
      reset();
      put(SONG, PIECE + 5000);
      offer("Song/mp3", 'A', trusted, 1);
      connected(0);
      feed(PIECE + 7192, 1000);
      downloadCloseConnection(0, "Lost", TRUE);
      again();
      feed(2 * PIECE, 0);
      assert(d->received == PIECE + 5000);
      connected(0);
      finish();
      assert(lowest == PIECE + 5000);

      /* The user's file replaced ours while we were waiting. */
      reset();
      offer("Song/mp3", 'A', trusted, 1);
      connected(0);
      feed(5000, 0);
      downloadCloseConnection(0, "Lost", TRUE);
      put(SONG, 9000)->data[8999] ^= 1;
      again();
      feed(PIECE, 0);
      assert(d->received == 9000 && lowest == 9000);
    }

  /* A saved, paused download does not own the bytes it was restored with. */
  reset();
  put(SONG, 9000)->data[0] ^= 1;
  {
    struct result hit = {0};
    struct wireHost host = {0};
    hit.filename = hit.localname = "Song/mp3";
    hit.size = SIZE;
    memset(hit.sha1, 'A', 32);
    hit.root.present = 2;
    assert(wireParseAddress("9.8.7.6", &host.ip, &host.port));
    host.port = 6346;
    assert(downloadRestore(&hit, TRUE, &host, 1));
  }
  again();
  while (d->status == STATUS_CONNECTED) {
    feed(PIECE, 0);
    assert(d->received == 9000);
    connected(0);
  }
  assert(d->status == STATUS_STOPPED && find(SONG)->size == 9000 && lowest == 9000);
  /* A failed size check reset received, then the user removed the file. */
  d->received = 0;
  find(SONG)->name[0] = 0;
  assert(d->originalExtent == 9000 && downloadReady(0) && !d->originalExtent);
}

/* Data that arrived without a tree, read again once there is one. */
static void prefixes(void)
{
  int trusted;
  for (trusted = 0; trusted < 2; trusted++) {
    reset();
    noTree = 1;
    offer("Song/mp3", 'A', TRUE, 2);
    connected(0);
    feed(PIECE + 100, 1000);
    feed(2 * PIECE + 3000, 0);
    downloadCloseConnection(0, "Lost", TRUE);
    noTree = 0;
    d->sources.root.present = trusted + 1;
    ref->gnet.settings.dl_sources = 2;
    if (!trusted) {
      /* A mere hint may itself be wrong. */
      now += 100000;
      downloadFlipPosition(0);
      ref->gnet.dl_trying++;
      downloadStart(0);
      while (d->preparing)
        downloadPreparePoll(0);
      assert(d->received == 2 * PIECE + 3000 && lowest == SIZE && !d->sources.root.present);
      continue;
    }
    again(); /* Also checks that ranges from the old length have gone. */
    assert(!d->ranges);
    assert(d->status == STATUS_CONNECTED && d->received == PIECE && lowest == PIECE);
    finish();
  }

  /* A whole bad piece that was there first cannot be repaired. Keep it all. */
  reset();
  put(SONG, 2 * PIECE + 10)->data[PIECE] ^= 1;
  offer("Song/mp3", 'A', TRUE, 1);
  connected(0);
  assert(d->status == STATUS_STOPPED && !strcmp(d->info, "Wrong partial file"));
  assert(find(SONG)->size == 2 * PIECE + 10 && lowest == SIZE);

  /* A hint with huge pieces cannot throw away earlier progress. */
  reset();
  span = 2 * PIECE;
  offer("Song/mp3", 'A', FALSE, 1);
  connected(0);
  feed(PIECE, 1000);
  downloadCloseConnection(0, "Lost", TRUE);
  again();
  feed(2 * PIECE, 0);
  assert(d->received == PIECE + 1000 && lowest == PIECE + 1000);

  /* A failed write leaves nothing extra behind. */
  reset();
  offer("Song/mp3", 'A', TRUE, 1);
  connected(0);
  feed(5000, 0);
  writeError = 1;
  feed(6000, 0);
  assert(d->status == STATUS_STOPPED && find(SONG)->size == 5000);
}

/* A host that sends part of the file and hangs up is asked for more at once. */
static void parts(void)
{
  reset();
  ref->gnet.settings.retry_eof = 60000;
  offer("Song/mp3", 'A', FALSE, 1);
  connected(0);
  d->started = 0;
  feed(LEAST_PART - 1, 0);
  transferLost(0, ICON_DOWNLOADS);
  assert(lost == 1 && d->queued && d->retry == (int)(now * 10 + 60000));
  again();
  assert(d->started == d->size);
  d->started = d->received;
  feed(d->started + 65536, 0);
  transferLost(0, ICON_DOWNLOADS);
  assert(lost == 1 && d->queued && d->retry == (int)(now * 10 + 1000));
  again();
  assert(!transferPartLost(0));
  transferLost(0, ICON_DOWNLOADS); /* Before any headers */
  assert(lost == 2 && d->retry == (int)(now * 10 + 60000));
}

/* From a connection to the end of the file, or until it needs another. */
static void converse(void)
{
  int i;
  if (d->status == STATUS_CONNECTING) {
    d->status = STATUS_CONNECTED;
    downloadConnectedSocket(0);
  }
  for (i = 0; d->status == STATUS_CONNECTED; i++) {
    assert(i < 1000);
    transferConnectionPoll(0, ICON_DOWNLOADS);
  }
}

static void restart(void)
{
  assert(d->queued && d->retry == (int)(now * 10 + 1000) && !strcmp(d->info, "Asking for more..."));
  now += 100;
  downloadFlipPosition(0);
  ref->gnet.dl_trying++;
  downloadStart(0);
  while (d->preparing)
    downloadPreparePoll(0);
}

static void conversations(void)
{
  static const struct {
    const char *status, *connection;
    int claim, vanish, connections;
  } test[] = {
    {"HTTP/1.1", "X-Nothing: 1", 0, 0, 1},
    {"HTTP/1.0", "Connection: Keep-Alive", 0, 0, 1},
    {"HTTP/1.1", "Connection: close", 0, 0, 4},
    {"HTTP/1.0", "X-Nothing: 1", 0, 0, 4},
    {"HTTP/1.1", "X-Nothing: 1", 9, 0, 4},   /* We cannot tell where the next one starts */
    {"HTTP/1.1", "X-Nothing: 1", 0, 1, 4}    /* Says nothing, but hangs up */
  };
  unsigned int i;
  int before;
  for (i = 0; i < sizeof(test) / sizeof(*test); i++) {
    reset();
    before = lost;
    memset(&host, 0, sizeof(host));
    host.most = PIECE - 1000;
    host.status = test[i].status;
    host.connection = test[i].connection;
    host.claim = test[i].claim;
    put(SONG, 3000); /* So that the first request is for a part as well */
    offer("Song/mp3", 'A', FALSE, 1);
    while (d->preparing)
      downloadPreparePoll(0);
    host.connections = 1;
    for (;;) {
      host.requests = host.gone = 0;
      host.vanish = test[i].vanish;
      converse();
      if (d->status == STATUS_CHECKING)
        break;
      restart();
    }
    assert(!memcmp(find(SONG)->data, sample, SIZE) && lost == before);
    assert(host.connections == (test[i].connections == 4 ? 5 : 1));
  }

  /* Parts too small to be worth it do not keep a place for ever. */
  reset();
  memset(&host, 0, sizeof(host));
  host.most = 100;
  host.status = "HTTP/1.1";
  host.connection = "X-Nothing: 1";
  put(SONG, 3000);
  offer("Song/mp3", 'A', FALSE, 1);
  while (d->preparing)
    downloadPreparePoll(0);
  before = lost;
  converse();
  assert(host.requests == 1 && lost == before + 1 && d->queued && d->received == 3100);
}

static void completed(void)
{
  struct file *f;
  event_pollblock event = {0};

  /* An ordinary move leaves the name free for another file. */
  reset();
  put(SONG, SIZE);
  offer("Song/mp3", 'A', TRUE, 1);
  assert(d->status == STATUS_CHECKING);
  transferCompleted(0);
  assert(find("Complete.Song/mp3") && !find(SONG) && !filerActionWaiting(0));
  offer("Song/mp3", 'B', TRUE, 1);
  assert(!errors && d[1].status == STATUS_CONNECTING && !d[1].received);

  /* A successful rename can stay in the same directory. */
  reset();
  ref->gnet.settings.dir_complete = "Downloading";
  put(SONG, SIZE);
  offer("Song/mp3", 'A', TRUE, 1);
  transferCompleted(0);
  assert(find("Downloading.Song-2/mp3") && !filerActionWaiting(0));
  ref->gnet.settings.dir_complete = "Complete";

  /* The move failed: another Filer_Action is starting. */
  reset();
  crossDisc = ref->gui.filerAction.searching = 1;
  f = put(SONG, SIZE - 100); /* Shorter than the other file */
  offer("Song/mp3", 'A', TRUE, 1);
  downloadCloseConnection(0, "Stopped", FALSE);
  transferCompleted(0);
  assert(!strcmp(d->info, "Completed, but not moved") && filerActionWaiting(0));
  offer("SONG/mp3", 'B', TRUE, 1);
  assert(errors == 1 && d[1].status == STATUS_DOINGSODALL && f->size == SIZE - 100);

  /* Filer_Action is busy, then done. Its destination is taken meanwhile. */
  ref->gui.filerAction.searching = 0;
  put("Complete.Song/mp3", 1);
  transferCompleted(0);
  assert(!strcmp(d->destination, "Complete.Song-2/mp3") && filerActionWaiting(0));
  filerActionReply(&event);
  assert(!strcmp(d->pathname, "Downloading.Song-2/mp3"));
  assert(reservedPath(1, "Complete.Song-2/mp3") && !reservedPath(0, "Complete.Song-2/mp3"));
  offer("Song-2/mp3", 'B', TRUE, 1);
  assert(errors == 2 && d[1].status == STATUS_DOINGSODALL && f->size == SIZE - 100);
  strcpy(f->name, "Complete.Song-2/mp3");
  assert(!filerActionWaiting(0));
  offer("Song-2/mp3", 'B', TRUE, 1);
  assert(errors == 2 && d[1].status == STATUS_CONNECTING && !d[1].received);
}

int main(void)
{
  unsigned int i;
  for (i = 0; i < SIZE; i++)
    sample[i] = i * 7 + i / 1000;
  ref->gnet.settings.dir_complete = "Complete";
  ref->gnet.config.dir_download = "Downloading";
  ref->gnet.settings.dl_max = 5;
  ref->gnet.settings.dl_maxsingle = 1;
  partials();
  prefixes();
  completed();
  parts();
  conversations();
  reset();
  puts("Partial file tests passed");
  return 0;
}
