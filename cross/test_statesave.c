// Exercise the production persistence code against disposable Choices files.
#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ranges.h"
#include "resultview.h"
#include "poll-types.h"
#include "state-limits.h"

enum { FALSE, TRUE };
static struct {
  struct { struct download download[MAX_DOWNLOADS]; } gnet;
} state, *ref = &state;
static int errors, restored, paused, count, failRestore, failRename, failFlush;
static struct result result;
static struct wireHost hosts[MAX_CANDIDATES];
static char filename[256];
#define debug(...) ((void)0)
#define errorReport(...) ((void)errors++)
#include "state-helpers.h"

static int downloadRestore(struct result *r, int pause, const struct wireHost *h, int n)
{
  if (failRestore)
    return 0;
  restored++;
  result = *r;
  result.filename = strcpy(filename, r->filename);
  paused = pause;
  count = h ? n : -1;
  if (n)
    memcpy(hosts, h, n * sizeof(*h));
  return 1;
}

static int testRename(const char *from, const char *to)
{
  if (failRename && !--failRename)
    return -1;
  return rename(from, to);
}

#define rename testRename
#define fflush(f) (failFlush ? EOF : fflush(f))
#define Time_Monotonic() 100u
#include "state-code.h"
#undef rename
#undef fflush

#define HEADER "| [VER 02] CocoGnut Current Downloads\n|\n| Generated\n\n"
#define LEGACY "| [VER 01] CocoGnut Current Downloads\r\n|\r\n| Generated\r\n\r\n"
#define GUID "0123456789abcdef0123456789abcdef"
#define HASH "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"
#define DETAILS "123, -1:" GUID ", 1.2.3.4:1234\n"
#define ROW "example\n" DETAILS HASH " 0 *\n0, 3, 1\n"
#define SOURCE " 0102030404d2"

static void put(const char *text)
{
  FILE *f = fopen(DOWNLOAD_FILE, "wb");
  assert(f && fputs(text, f) >= 0 && !fclose(f));
}

static void unchanged(const char *text)
{
  char data[2048];
  FILE *f = fopen(DOWNLOAD_FILE, "rb");
  assert(f && fread(data, 1, sizeof(data), f) == strlen(text) && !fclose(f));
  assert(!memcmp(data, text, strlen(text)));
}

static void load(int ok, int rows)
{
  errors = restored = 0;
  loadDownloads();
  assert(errors == !ok && canSaveDownloads == ok && restored == rows);
}

static void malformed(void)
{
  FILE *f;
  const char *bad[] = {
    "", "| [VER 03] Future\n|\n| Generated\n\n", HEADER "name",
    HEADER "\n" DETAILS "* 0 *\n0, 0\n\n",
    "| [VER 02] CocoGnut Current Downloads\n| Downloads: 1\n| Generated\n\n"
    "file\n" DETAILS HASH " 0 *\n0, 3\nS1" SOURCE "\n",
    HEADER "bad\tname\n" DETAILS "* 0 *\n0, 0\n\n",
    HEADER "file\n0, 1:" GUID ", 1.2.3.4:1234\n* 0 *\n0, 0\n\n",
    HEADER "file\n4294967295, 1:" GUID ", 1.2.3.4:1234\n* 0 *\n0, 0\n\n",
    HEADER "file\n123, 2147483648:" GUID ", 1.2.3.4:1234\n* 0 *\n0, 0\n\n",
    HEADER "file\n123, 1:abc, 1.2.3.4:1234\n* 0 *\n0, 0\n\n",
    HEADER "file\n123, 1:" GUID ", 1.2.3.4:1234junk\n* 0 *\n0, 0\n\n",
    HEADER "file\n123, 1:" GUID ", 10.2.3.4:1234\n* 0 *\n0, 0\n\n",
    HEADER "file\n" DETAILS HASH " 2 *\n0, 0\n\n",
    HEADER "file\n" DETAILS "* 0 *\n0, 0, 2\n\n",
    HEADER "file\n" DETAILS "* 0 *\n0, 0\nS1" SOURCE "\n",
    LEGACY "file\n" DETAILS "bogus\n0, 0\n\n",
    HEADER ROW, HEADER ROW ROW "\n", HEADER ROW "S2\n", HEADER ROW "S1\n",
    HEADER ROW "S1" SOURCE " 010203041234\n", HEADER ROW "S1" SOURCE " 7f0000011234\n",
    HEADER ROW "S1" SOURCE " 080808080000\n", HEADER ROW "S1 080808080050\n",
    HEADER ROW "S1" SOURCE " x\n", HEADER ROW "S1" SOURCE,
    "| [VER 02] CocoGnut Current Downloads\n| Downloads: 1\n| Generated\n\n",
    NULL
  };
  char longLine[600];
  int i;
  for (i = 0; bad[i]; i++)
  {
    put(bad[i]);
    load(0, 0);
    saveDownloads();
    unchanged(bad[i]);
  }
  memset(longLine, 'A', sizeof(longLine));
  memcpy(longLine, HEADER, strlen(HEADER));
  strcpy(longLine + 400, "\n" DETAILS "* 0 *\n0, 0\n\n");
  put(longLine);
  load(0, 0);
  f = fopen(DOWNLOAD_FILE, "wb");
  assert(f && fprintf(f, HEADER "bad%cname\n" DETAILS "* 0 *\n0, 0\n\n", 0) > 0);
  assert(!fclose(f));
  load(0, 0);
  f = fopen(DOWNLOAD_FILE, "wb");
  assert(f && fputs(HEADER ROW "S1", f) >= 0);
  for (i = 0; i <= MAX_CANDIDATES; i++)
    assert(fprintf(f, " 010203%02x04d2", i + 4) > 0);
  assert(fputc('\n', f) != EOF && !fclose(f));
  load(0, 0);
  put(HEADER ROW "\ntruncated\n");
  load(0, 1);
  saveDownloads();
  unchanged(HEADER ROW "\ntruncated\n");
}

int main(void)
{
  char dir[] = "/tmp/opencode-downloads-XXXXXX";
  int i, ip, port;
  struct download *d = state.gnet.download;
  struct sources *s = &d->sources;
  assert(mkdtemp(dir) && !chdir(dir));
  load(1, 0);
  d->filename = "Artist/Album\\Track.mp3";
  d->size = MAX_FILESIZE;
  d->status = STATUS_RESERVED;
  d->paused = 1;
  d->flagPush = 1;
  strcpy(d->sha1, HASH);
  s->root.present = 2;
  s->root.bytes[23] = 97;
  assert(wireParseAddress("1.2.3.4:1234", &ip, &port));
  for (i = 0; i < MAX_CANDIDATES; i++)
  {
    ((unsigned char *)&ip)[3] = i + 1;
    sourceAdd(s, ip, port + i, 0);
  }
  s->next = 5;
  saveDownloads();
  assert(!errors && missing(DOWNLOAD_OLD) && missing(DOWNLOAD_NEW));
  load(1, 1);
  assert(paused && !result.flagPush && result.size == MAX_FILESIZE &&
         !strcmp(filename, d->filename) && !strcmp(result.sha1, HASH) &&
         result.root.present == 2 && result.root.bytes[23] == 97);
  assert(count == MAX_CANDIDATES && result.ip == s->host[5].ip);
  for (i = 0; i < count; i++)
    assert(hosts[i].ip == s->host[(5 + i) % count].ip &&
           hosts[i].port == s->host[(5 + i) % count].port);
  s->score[5].cooling = 1;
  s->score[5].until = 150;
  saveDownloads();
  load(1, 1);
  assert(count == MAX_CANDIDATES && hosts[0].ip == s->host[6].ip &&
         hosts[count - 1].ip == s->host[5].ip);
  d->flagPush = 0;
  d->status = STATUS_CONNECTED;
  d->peer = s->host[5];
  d->ip = s->bad[0] = d->peer.ip;
  d->port = d->peer.port;
  s->excluded = 1;
  saveDownloads();
  load(1, 1);
  assert(count == MAX_CANDIDATES - 1 && result.ip == s->host[6].ip);
  for (i = 0; i < count; i++)
    assert(hosts[i].ip != d->ip);
  s->count = 0;
  d->paused = 0;
  saveDownloads();
  load(1, 1);
  assert(count == 0 && !result.ip && !result.port && !result.flagPush &&
         !paused && result.root.present == 2);
  d->flagPush = 1;
  d->push = 1;
  s->excluded = 0;
  saveDownloads();
  load(1, 1);
  assert(count == -1 && result.flagPush && result.ip == d->ip);

  put(LEGACY "file\r\n123, 1:" GUID ", 10.1.2.3:0\r\n*\r\n1, 2\r\n\r\n");
  load(1, 1);
  assert(count == -1 && result.flagPush && !*result.sha1 && !paused);
  put(LEGACY "file\n" DETAILS HASH "\n0, 0\n\n");
  load(1, 1);
  assert(!strcmp(result.sha1, HASH) && count == -1 && !result.flagPush);
  put(HEADER ROW "\n");
  load(1, 1);
  assert(paused && count == -1 && result.index == -1 && result.port == 1234);
  put(HEADER ROW "\nsecond\n" DETAILS "* 0 *\n0, 0\n\n");
  load(1, 2);
  assert(!strcmp(filename, "second") && !paused && !result.sha1[0]);
  put(HEADER ROW "\n");
  failRestore = 1;
  load(0, 0);
  saveDownloads();
  unchanged(HEADER ROW "\n");
  failRestore = 0;
  malformed();

  put(HEADER);
  load(1, 0);
  failFlush = 1;
  saveDownloads();
  assert(errors == 1 && missing(DOWNLOAD_NEW));
  unchanged(HEADER);
  failFlush = 0;
  failRename = 2;
  saveDownloads();
  assert(errors == 2 && missing(DOWNLOAD_NEW) && missing(DOWNLOAD_OLD));
  unchanged(HEADER);
  d->filename = "injected\nrecord";
  saveDownloads();
  assert(errors == 3 && missing(DOWNLOAD_NEW));
  unchanged(HEADER);
  assert(!rename(DOWNLOAD_FILE, DOWNLOAD_OLD));
  put(HEADER ROW "\n");
  assert(!rename(DOWNLOAD_FILE, DOWNLOAD_NEW));
  load(0, 0);
  saveDownloads();
  assert(missing(DOWNLOAD_FILE) && !missing(DOWNLOAD_OLD) && !missing(DOWNLOAD_NEW));
  assert(!remove(DOWNLOAD_OLD));
  load(0, 1);
  assert(!remove(DOWNLOAD_NEW) && !chdir("/") && !rmdir(dir));
  puts("Download state tests passed");
  return 0;
}
