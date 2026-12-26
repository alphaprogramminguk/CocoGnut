// Real codec, source list and scheduler; no sockets, Wimp or GUI search slots.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "magnet.h"
#include "ranges.h"
#include "resultview.h"
#include "options.h"

#define DISCOVERY_TEST
#define MAX_DOWNLOADS 3
#define STATUS_RESERVED 2
#define STATUS_RESOLVING 3
#define STATUS_CONNECTING 4
#define STATUS_CONNECTED 5
#define STATUS_STOPPED 6
#define STATUS_COMPLETED 7
#define STATUS_PUSHSENT 8
#define STATUS_CHECKING 9
#define BINARY_YES 2
#define ULTRAPEER 3
#define GNET_INCOMING 0
#define GNET_OUTGOING 1
#define GNET_GWEBCACHE 4
#define DESCRIPTOR_QUERY 0x80
#define TTL_DEFAULT 4
#define OUT 1
#define HASH "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"
#define OTHER "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB"

struct options options;
struct gnet
{
  int status, binary, peerType, type;
  char close_now[2];
  struct { int outLength; } stream;
};
struct download
{
  char sha1[WIRE_SHA1];
  int paused, status;
  unsigned int size, received;
  struct sources sources;
};
static struct
{
  struct
  {
    struct gnet array[6];
    int gnetarraysize;
    struct download download[MAX_DOWNLOADS];
    struct gnet_id serventid;
    struct { int ip, dl_sources; } settings;
  } gnet;
} state, *ref = &state;
static unsigned int now;
static int sends, stats;
static int hints, hintIP, hintPort;
static struct wireHeader last;
static struct wireQuery query;

static unsigned int Time_Monotonic(void) { return now; }
static void peerTLSHint(int address, int port)
{
  hints++;
  hintIP = address;
  hintPort = port;
}
static struct gnet_id header(void)
{
  static unsigned int counter;
  struct gnet_id id = {{0}};
  id.bytes[0] = ++counter;
  return id;
}
static void statsIncrement(int direction, int type)
{
  assert(direction == OUT && type == DESCRIPTOR_QUERY);
  stats++;
}
static int sendMessage(int num, struct wireWriter *w)
{
  struct wireReader r;
  int length = wireFinish(w);
  assert(num == 0 && length == WIRE_HEADER + 2 + 2 + 9 + 32);
  wireReaderInit(&r, w->data, length);
  assert(wireReadHeader(&r, &last) && last.type == DESCRIPTOR_QUERY &&
         last.ttl == TTL_DEFAULT && !last.hops);
  assert(wireReadQuery(&r, &query) && query.flags == 0xC0 &&
         !strcmp(query.text, "\\") && query.sha1[0]);
  sends++;
  return 1;
}
#include "../!CocoGnut/c/discovery"

static int ip(const char *text)
{
  int address, port = 0;
  assert(wireParseAddress(text, &address, &port));
  return address;
}

static int reply(struct gnet_id id, int address, int port, int push,
                 unsigned int size, const char *urn)
{
  char data[256];
  struct wireWriter w;
  struct wireReader r;
  struct wireHits hits;
  struct gnet_id servent = {{7}};
  wireWriterInit(&w, data, sizeof(data));
  wireWrite8(&w, 1);
  wireWrite16(&w, port);
  wireWriteIP(&w, address);
  wireWrite32(&w, 0);
  wireWrite32(&w, 1);
  wireWrite32(&w, size);
  wireWriteString(&w, "unused");
  wireWriteString(&w, urn);
  wireWriteBytes(&w, "TEST", 4);
  wireWrite8(&w, 2);
  wireWrite8(&w, 0x20 | push);
  wireWrite8(&w, 0x21);
  wireWriteBytes(&w, "\xC3\x83TLS\x40", 6);
  wireWriteBytes(&w, &servent, 16);
  assert(!w.bad);
  wireReaderInit(&r, data, w.length);
  assert(wireReadHits(&r, &hits) && hits.tls);
  return discoveryReturned(&id, &hits);
}

static void testDuplicatePush(void)
{
  struct result row = {0};
  struct wireHit hit = {0};
  struct wireHits hits = {0};
  row.filename = "same";
  hit.name = row.filename;
  row.size = hit.size = 123;
  row.ip = hits.ip = ip("8.8.8.8");
  row.port = hits.port = 6346;
  row.flagPush = hits.push = 1;
  row.serventid.bytes[0] = hits.servent.bytes[0] = 7;
  strcpy(row.sha1, HASH);
  strcpy(hit.sha1, HASH);
  assert(duplicatePush(&row, 1, &hits, &hit));
  assert(!duplicatePush(&row, 0, &hits, &hit));
  hits.servent.bytes[0]++;
  assert(!duplicatePush(&row, 1, &hits, &hit));
  hits.servent = row.serventid;
  hits.push = 0;
  assert(!duplicatePush(&row, 1, &hits, &hit));
  hits.push = 1;
  strcpy(hit.sha1, OTHER);
  assert(!duplicatePush(&row, 1, &hits, &hit));
  strcpy(hit.sha1, HASH);
  row.flagPush = 0;
  assert(!duplicatePush(&row, 1, &hits, &hit));
  hits.push = 0;
  hits.tls = 1;
  hits.port++;
  assert(!duplicatePush(&row, 1, &hits, &hit) && !hints);
  hits.port = row.port;
  strcpy(hit.sha1, OTHER);
  assert(!duplicatePush(&row, 1, &hits, &hit) && !hints);
  strcpy(hit.sha1, HASH);
  assert(!duplicatePush(&row, 1, &hits, &hit));
  assert(hints == 1 && hintIP == row.ip && hintPort == row.port);
  hints = 0;
}

int main(void)
{
  int i, address = ip("8.8.8.8");
  struct gnet *p = ref->gnet.array;
  struct download *d = ref->gnet.download;
  struct gnet_id first;
  struct wireHits hits = {0};
  struct wireHit hit = {0};
  struct tthRoot root = {{42}, 1};
  testDuplicatePush();
  now = ~0u - 1000;
  ref->gnet.gnetarraysize = 6;
  ref->gnet.settings.dl_sources = 2;
  ref->gnet.settings.ip = ip("9.9.9.9");
  ref->gnet.serventid.bytes[0] = 8;
  for (i = 0; i < 6; i++)
  {
    p[i].type = GNET_OUTGOING;
    p[i].peerType = ULTRAPEER;
    p[i].binary = BINARY_YES;
    p[i].status = STATUS_CONNECTED;
  }
  p[1].type = GNET_GWEBCACHE;
  p[2].peerType = 0;
  p[3].binary = 0;
  p[4].status = STATUS_CONNECTING;
  p[5].close_now[0] = 'x';
  d->status = STATUS_CONNECTED;
  d->size = 123;
  strcpy(d->sha1, HASH);
  discoverySecondPoll();
  assert(!sends);
  options.discovery = 1;
  p->binary = 0;
  discoverySecondPoll();
  p->binary = BINARY_YES;
  p->stream.outLength = 1;
  discoverySecondPoll();
  p->stream.outLength = 0;
  d->paused = 1;
  discoverySecondPoll();
  d->paused = 0;
  d->sources.ready = d->sources.count = 2;
  discoverySecondPoll();
  d->sources.score[0].cooling = 1;
  d->sources.score[0].until = now + 10;
  assert(needsSources(&d->sources, now) && !needsSources(&d->sources, now + 10));
  d->sources.score[0].cooling = 0;
  d->sources.ready = d->sources.count = 0;
  d->sha1[0] = '?';
  discoverySecondPoll();
  assert(!sends);
  strcpy(d->sha1, HASH);
  d[1] = d[2] = *d;
  strcpy(d[1].sha1, OTHER);
  d->sources.root = root;
  discoverySecondPoll();
  assert(sends == 1 && !strcmp(query.sha1, HASH));
  first = last.id;
#define GOOD "urn:sha1:" HASH
  assert(reply(first, address, 0, 0, 123, GOOD));
  assert(reply(first, address, 80, 1, 123, GOOD));
  assert(reply(first, ip("192.168.1.1"), 80, 0, 123, GOOD));
  assert(reply(first, ref->gnet.settings.ip, 80, 0, 123, GOOD));
  ref->gnet.serventid.bytes[0] = 7;
  assert(reply(first, address, 80, 0, 123, GOOD));
  ref->gnet.serventid.bytes[0] = 8;
  assert(reply(first, address, 80, 0, 124, GOOD));
  assert(reply(first, address, 80, 0, 123, "urn:sha1:" OTHER));
  assert(reply(first, address, 80, 0, 123, ""));
  assert(reply(first, address, 80, 0, 123,
               "urn:bitprint:" HASH ".AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"));
  assert(!hints && !d->sources.count && !memcmp(&root, &d->sources.root, sizeof(root)));
  assert(reply(first, address, 80, 0, 123, GOOD));
  assert(reply(first, address, 81, 0, 123, GOOD));
  assert(d->sources.count == 1 && d->sources.host[0].port == 80);
  assert(hints == 1 && hintIP == address && hintPort == 80);
  assert(!d[2].sources.count);
  now += 2999;
  discoverySecondPoll();
  assert(sends == 1);
  now++;
  discoverySecondPoll();
  assert(sends == 2 && !strcmp(query.sha1, OTHER));
  discoveryForget(1);
  assert(!reply(last.id, address, 80, 0, 123, "urn:sha1:" OTHER));
  now += 9000;
  assert(!reply(first, address, 80, 0, 123, GOOD));
  discoverySecondPoll();
  assert(sends == 2);
  now += 78000;
  discoverySecondPoll();
  assert(sends == 3 && !strcmp(query.sha1, HASH));
  options.discovery = 0;
  assert(!discoveryEnabled());
  options.discovery = 1;
  assert(!reply(last.id, address, 80, 0, 123, GOOD));
  d[1].status = STATUS_STOPPED;
  now += 179999;
  discoverySecondPoll();
  assert(sends == 3);
  now++;
  discoverySecondPoll();
  assert(sends == 4 && stats == sends);
  options.discovery = 0;
  hits.ip = ip("1.1.1.1");
  hits.port = 6346;
  strcpy(hit.sha1, HASH);
  hit.size = 123;
  hit.root = root;
  d[2].paused = 1;
  discoveryPassive(&hits, &hit);
  assert(hints == 1 && d->sources.count == 2 && !d[2].sources.count);
  hits.tls = 1;
  hits.port++;
  discoveryPassive(&hits, &hit);
  hits.port--;
  hit.size++;
  discoveryPassive(&hits, &hit);
  assert(hints == 1);
  hit.size--;
  discoveryPassive(&hits, &hit);
  assert(hints == 2 && hintIP == hits.ip && hintPort == hits.port &&
         d->sources.count == 2);
  d[2].paused = 0;
  d->status = STATUS_CHECKING;
  hits.ip = ip("8.8.4.4");
  discoveryPassive(&hits, &hit);
  assert(hints == 3 && hintIP == hits.ip && hintPort == hits.port);
  assert(d->sources.count == 2 && d[2].sources.count == 1 &&
         !d[2].sources.root.present);
  puts("Discovery tests passed");
  return 0;
}
