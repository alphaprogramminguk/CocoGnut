/* Exercise the real range scheduler against deterministic short reads. */
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "ranges.h"
#include "pieces.h"
#include "tth.h"
#include "connection_lib.h"
#include "bigfile.h"

#define HASH "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"
static struct wireHost hosts[MAX_SOURCES];
static struct sources s;
static struct response {
  unsigned int start, end, sent;
  int open, ip, line;
} replies[32];
static int requests, opened, tick, writeError, drop, stall, refuse;
static unsigned int prefix, size, disk;
static const char *bad;
static int badLine;
static unsigned char sample[4 * RANGE_BYTES + 123], body[1024];
static unsigned int bodySize;
static int fetching, damage, truncateError;
static struct tthRoot root;
static struct pieces *tree;

int socketConnectToAddr(int ip, int port)
{
  struct response *p = &replies[requests];
  assert(requests < 32 && port == 6346);
  if (refuse)
    return -1;
  p->ip = ip;
  p->open = 1;
  opened++;
  return requests++;
}

void closeSocket(int s)
{
  assert(replies[s].open);
  replies[s].open = 0;
  opened--;
}

int socketCheckState(int s)
{
  assert(replies[s].open);
  return 4;
}

int socketSendData(int s, void *data, int length)
{
  struct response *p = &replies[s];
  char request[512], *range;
  int i;
  assert(length < (int)sizeof(request));
  memcpy(request, data, length);
  request[length] = 0;
  if (fetching) {
    assert(strstr(request, "GET /uri-res/N2X?urn:sha1:" HASH " HTTP/1.0\r\n") == request);
    assert(strstr(request, "\r\nConnection: close\r\n") && !strstr(request, "Range:"));
    return length;
  }
  assert(strstr(request, "GET /uri-res/N2R?urn:sha1:" HASH " HTTP/1.0\r\n") == request);
  range = strstr(request, "\r\nRange: bytes=");
  assert(range && sscanf(range, "\r\nRange: bytes=%u-%u", &p->start, &p->end) == 2);
  p->end++;
  assert(p->start >= disk && p->end > p->start && p->end <= size);
  assert(p->end - p->start <= RANGE_BYTES);
  for (i = 0; i < s; i++)
    if (replies[i].open) {
      assert(replies[i].ip != p->ip);
      assert(replies[i].end <= p->start || p->end <= replies[i].start);
    }
  return length;
}

int socketReadLine(int s, void *buf, int cap, char eol, int *status, int *length)
{
  struct response *p = &replies[s];
  int line = p->line++;
  assert(eol == 1 && p->open);
  *status = 1;
  if (bad && line == badLine)
    snprintf(buf, cap, "%s", bad);
  else if (fetching) {
    const char *headers[] = {"HTTP/1.1 200 OK\r", "Content-Type: application/dime\r",
                             "Content-Length: %u\r", "\r"};
    snprintf(buf, cap, headers[line], bodySize);
  }
  else if (!line)
    snprintf(buf, cap, "HTTP/1.1 206 Partial Content\r");
  else if (line == 1)
    snprintf(buf, cap, "content-range: bytes=%u-%u/%u\r", p->start, p->end - 1, size);
  else if (line == 2)
    snprintf(buf, cap, "Content-Length: %u\r", p->end - p->start);
  else
    snprintf(buf, cap, "\r");
  *length = strlen(buf) + 1;
  return 0;
}

int socketClosed(int s)
{
  return s == 0 && drop;
}

int socketReadData(int s, void *buf, int length)
{
  struct response *p = &replies[s];
  unsigned int left = p->end - p->start - p->sent;
  assert(p->open);
  if (fetching) {
    if (length > 97)
      length = 97;
    assert(p->sent + length <= bodySize);
    memcpy(buf, body + p->sent, length);
    p->sent += length;
    return length;
  }
  if (!s && (drop || stall || tick < 25))
    return 0;
  if (left < (unsigned int)length)
    length = left;
  memset(buf, (p->start - prefix) / RANGE_BYTES, length);
  if (damage && p->start == 2 * RANGE_BYTES && !p->sent)
    ((char *)buf)[0] ^= 1;
  p->sent += length;
  return length;
}

int bigWrite(int file, const void *buf, int length, unsigned int position)
{
  int i;
  assert(file == 7 && position == disk);
  for (i = 0; !tree && i < length; i++)
    assert(((const unsigned char *)buf)[i] == (position - prefix) / RANGE_BYTES);
  if (writeError)
    return 0;
  disk += length;
  return 1;
}

int bigTruncate(int file, unsigned int position)
{
  assert(file == 7 && position >= prefix && position < disk);
  if (truncateError)
    return 0;
  disk = position;
  return 1;
}

int bigRead(int file, void *buf, int length, unsigned int position)
{
  assert(file == 7 && position + length <= disk);
  memcpy(buf, sample + position, length);
  return length;
}

static void throttled(int stuck)
{
  struct wireHost fallback, peers[2];
  struct ranges *r;
  enum rangeResult result = RANGE_MORE;
  unsigned int now = 0xfffffe00u, received = 0;
  unsigned long long before = s.meter.bytes, first = s.stats[0].bytes;
  size = 2 * RANGE_BYTES;
  requests = disk = prefix = 0;
  memset(replies, 0, sizeof(replies));
  r = rangesStart(hosts, 2, prefix, size);
  assert(r && rangesPeers(r, peers) == 2 && peers[0].ip == hosts[0].ip);
  assert(rangesOffset(r, peers[0].ip) == UINT_MAX);
  stall = stuck;
  s.timeout = downloadTimeout(5);
  bandwidthSet(1, 0);
  for (tick = 25; tick < 180 && result == RANGE_MORE; tick++) {
    bandwidthPoll(now, rangesReaders(r) != 0, 0);
    result = rangesPoll(r, now, "test", HASH, 7, &received, &fallback, NULL, &s);
    assert(s.meter.bytes - before <= (unsigned int)(tick - 24) * 1024);
    if (tick == 32 && !stuck)
      assert(rangesOffset(r, peers[0].ip) == replies[0].sent && replies[0].sent);
    now += 100;
  }
  if (stuck)
    assert(result == RANGE_SINGLE && first == s.stats[0].bytes);
  else {
    assert(result == RANGE_DONE && received == size && disk == size);
    assert(s.meter.bytes - before == size && s.stats[0].bytes - first == RANGE_BYTES);
  }
  rangesFree(r);
  assert(!opened);
  bandwidthSet(0, 0);
  stall = s.timeout = 0;
}

static int run(int count, enum rangeResult expected)
{
  struct ranges *r = rangesStart(hosts, count, prefix, size);
  struct wireHost fallback = {0};
  enum rangeResult result = RANGE_MORE;
  unsigned int received = prefix;
  assert(r && rangesReserved(r, NULL) == count);
  requests = 0;
  memset(replies, 0, sizeof(replies));
  disk = prefix;
  for (tick = 0; tick < 200 && result == RANGE_MORE; tick++) {
    result = rangesPoll(r, 0xfffffe00u + tick * 100, "test", HASH, 7, &received, &fallback,
                        tree, &s);
    assert(received == disk);
    if (!drop && tick < 25)
      assert(received == prefix && requests <= count);
  }
  assert(result == expected);
  if (result == RANGE_DONE)
    assert(disk == size);
  if (result == RANGE_SINGLE) {
    sourceFallback(&s, r);
    assert(fallback.port == 6346 && disk == prefix);
  }
  if (result == RANGE_FAILED || result == RANGE_BUSY)
    assert(disk == prefix);
  rangesFree(r);
  assert(!opened);
  return fallback.ip;
}

/* Two full pieces (two workers per piece) and a promoted short tail. */
static void fixture(void)
{
  const char *type = "http://open-content.net/spec/thex/breadthfirst";
  unsigned int i, len, span = 2 * RANGE_BYTES;
  unsigned char *record, *nodes;
  struct tth ctx;
  size = sizeof(sample);
  for (i = 0; i < size; i++)
    sample[i] = i / RANGE_BYTES;
  body[0] = 12;
  body[1] = 16;
  body[7] = 8;
  memcpy(body + 12, "text/xml", 8);
  len = sprintf((char *)body + 20,
    "<hashtree><file size='%u' segmentsize='1024'/>"
    "<digest algorithm='http://open-content.net/spec/digest/tiger' outputsize='24'/>"
    "<serializedtree depth='2' type='%s' uri='uuid:123'/></hashtree>", size, type);
  body[10] = len >> 8;
  body[11] = len;
  record = body + 20 + ((len + 3) & ~3u);
  record[0] = 10;
  record[1] = 32;
  record[5] = 8;
  record[7] = strlen(type);
  record[11] = 6 * 24;
  memcpy(record + 12, "uuid:123", 8);
  memcpy(record + 20, type, strlen(type));
  nodes = record + 20 + ((strlen(type) + 3) & ~3u);
  bodySize = nodes + 6 * 24 - body;
  for (i = 0; i < 3; i++) {
    tthInit(&ctx);
    tthUpdate(&ctx, sample + i * span, i == 2 ? size - i * span : span);
    tthFinal(&ctx, nodes + (i + 3) * 24);
  }
  memcpy(nodes + 48, nodes + 120, 24);
  tthParent(nodes + 72, nodes + 96, nodes + 24);
  tthParent(nodes + 24, nodes + 48, nodes);
  memcpy(root.bytes, nodes, 24);
  root.present = 2;
}

static void fetch(enum pieceResult expected)
{
  enum pieceResult result = PIECE_MORE;
  fetching = 1;
  requests = 0;
  memset(replies, 0, sizeof(replies));
  tree = piecesStart(hosts[0], 0xfffffe00u);
  assert(tree && opened == 1);
  for (tick = 0; tick < 30 && result == PIECE_MORE; tick++)
    result = piecesFetch(tree, tick, "test", HASH, size, &root);
  assert(result == expected);
  if (result != PIECE_OK)
    piecesFree(tree);
  assert(!opened);
  fetching = 0;
}

static void piecesTests(void)
{
  unsigned int received, span = RANGE_BYTES * 2;
  struct pieces *limited[4];
  struct sources hints = {0};
  struct tthRoot conflict;
  char urn[128], text[40];
  int i;
  fixture();
  wireRootText(&root, text);
  sprintf(urn, "/uri-res/N2X?urn:sha1:" HASH ";%s", text);
  assert(piecesHeader("X-Thex-URI", urn, HASH, &hints) && hints.root.present == 1);
  assert(!memcmp(hints.root.bytes, root.bytes, 24));
  assert(!sourceMatchRoot(&hints, &root)); /* Cannot upgrade an active request silently. */
  conflict = hints.root;
  conflict.bytes[0] ^= 1;
  hints.excluded = 1;
  assert(sourceMatchRoot(&hints, &conflict));
  assert(hints.ignoreHints && !hints.root.present && !hints.excluded);
  assert(sourceMatchRoot(&hints, &conflict) && !hints.root.present);
  assert(!sourceMatchRoot(&hints, &root));
  s.root = root;
  assert(!sourceMatchRoot(&s, &conflict));
  sourceDropHint(&s);
  assert(!s.ignoreHints && s.root.present == 2 && !memcmp(s.root.bytes, root.bytes, 24));
  sprintf(urn, "urn:bitprint:" HASH ".%s", text);
  assert(piecesHeader("Content-URN", urn, HASH, &s) && s.root.present == 2);
  requests = 0;
  for (i = 0; i < 4; i++)
    assert((limited[i] = piecesStart(hosts[i], 0)));
  assert(!piecesStart(hosts[4], 0));
  assert(piecesFetch(limited[0], 1500, "test", HASH, size, &root) == PIECE_UNAVAILABLE);
  for (i = 0; i < 4; i++)
    piecesFree(limited[i]);
  assert(!opened);
  badLine = 2;
  bad = "Content-Length: 114689";
  fetch(PIECE_UNAVAILABLE);
  badLine = 3;
  bad = "Content-Length: 3";
  fetch(PIECE_UNAVAILABLE);
  bad = "Transfer-Encoding: chunked";
  fetch(PIECE_UNAVAILABLE);
  bad = NULL;
  body[bodySize - 1] ^= 1;
  fetch(PIECE_UNAVAILABLE);
  body[bodySize - 1] ^= 1;
  fetch(PIECE_OK);
  prefix = 0;
  damage = 1;
  /* Conflicting HTTP hint during a live transfer disables verification
     without failing a worker or using the verifier after invalidation. */
  s.root.present = 1;
  wireRootText(&conflict, text);
  sprintf(urn, "Content-URN: urn:bitprint:" HASH ".%s", text);
  bad = urn;
  run(2, RANGE_DONE);
  assert(s.ignoreHints && !s.root.present);
  piecesFree(tree);
  s.ignoreHints = 0;
  s.root = root;
  bad = NULL;
  fetch(PIECE_OK);
  run(2, RANGE_BAD_PIECE);
  assert(disk == span && !piecesCulprit(tree));
  damage = 0;
  received = disk;
  assert(piecesResume(tree, 7, received) == PIECE_OK);
  sample[span] ^= 1;
  assert(piecesWrite(tree, 7, &received, sample + span, span, hosts[1].ip) == PIECE_BAD);
  assert(disk == span && received == span && piecesCulprit(tree) == hosts[1].ip);
  s.bad[0] = hosts[1].ip;
  s.excluded = 1;
  s.next = 1;
  assert(sourceSelect(&s, NULL, 0, 1, 1, hosts, 1) == 1 && hosts[0].ip != s.bad[0]);
  sample[span] ^= 1;
  assert(piecesWrite(tree, 7, &received, sample + span, size - span, hosts[0].ip) == PIECE_OK);
  assert(disk == size && received == size);
  piecesFree(tree);

  fetch(PIECE_OK);
  prefix = disk = received = span + 37;
  while (piecesResume(tree, 7, received) == PIECE_MORE) {}
  sample[prefix] ^= 1;
  assert(piecesWrite(tree, 7, &received, sample + prefix, size - prefix, 1) == PIECE_BAD);
  assert(disk == prefix && received == prefix && !piecesCulprit(tree));
  assert(piecesResume(tree, 7, received) == PIECE_OK);
  truncateError = 1;
  assert(piecesWrite(tree, 7, &received, sample + prefix, size - prefix, 1) == PIECE_IO);
  assert(received == prefix);
  piecesFree(tree);
}

int main(void)
{
  struct wireHost out[MAX_SOURCES];
  struct ranges *a, *b;
  int used[MAX_SOURCES], i, port = 6346, ip;
  const char *invalid[] = {
    "Content-Length: 65536", "Content-Range: bytes 0-65535/200000",
    "Content-Encoding: identity, gzip", "Transfer-Encoding: chunked",
    "Content-Type: multipart/byteranges", "X-Gnutella-Content-URN: urn:sha1:BAD",
    " Content-Length: 1", "Content-Length : 1", "No colon", NULL
  };

  assert(sourceLimit("1") == 1 && sourceLimit("8") == 8 && sourceLimit("2\r") == 2);
  assert(sourceLimit("") == 3 && sourceLimit("0") == 3 && sourceLimit("9") == 3);
  assert(sourceLimit("4x") == 3 && sourceLimit("4294967297") == 3);
  assert(downloadTimeout(0) == 6000 && downloadTimeout(3600) == 360000);
  assert(wireParseAddress("10.2.3.4", &ip, &port));
  sourceAdd(&s, ip, port, 0);
  assert(!s.count && !sourceResume(&s, NULL));
  for (i = 0; i < MAX_CANDIDATES + 1; i++) {
    char addr[32];
    sprintf(addr, "9.8.7.%d", i + 1);
    assert(wireParseAddress(addr, &ip, &port));
    sourceAdd(&s, ip, port, i == 0);
    sourceAdd(&s, ip, port + 1, 1);
  }
  assert(s.count == MAX_CANDIDATES && s.ready == MAX_CANDIDATES);
  {
    struct sources busy = {0};
    sourceAdd(&busy, s.host[0].ip, port, 1);
    sourceReceived(&busy, s.host[0].ip, 42);
    sourceAdd(&busy, s.host[1].ip, port, 0);
    assert(!busy.stats[0].bytes && busy.stats[1].bytes == 42);
    sourceAdd(&busy, s.host[0].ip, port, 0);
    sourceReceived(&busy, 0, 7);
    assert(busy.stats[1].bytes == 42 && busy.push.bytes == 7 && busy.meter.bytes == 49);
  }
  assert(sourceSelect(&s, used, 0, 32, 1, hosts, MAX_SOURCES) == MAX_SOURCES);
  used[0] = hosts[0].ip;
  assert(sourceSelect(&s, used, 1, 1, 1, out, 8) == 0);
  assert(sourceSelect(&s, used, 1, 3, 1, out, 8) == 2 && out[0].ip == hosts[1].ip);
  assert(sourceSelect(&s, used, 1, 3, 2, out, 1) == 1 && out[0].ip == hosts[0].ip);
  sourceAdvance(&s, hosts, 3);
  assert(sourceResume(&s, NULL)->ip == hosts[3].ip);
  assert(sourceSelect(&s, used, 0, 3, 1, out, 3) == 3 && out[0].ip == hosts[3].ip);
  assert(!rangesStart(hosts, 1, 0, 999999) && !rangesStart(hosts, 3, 0, RANGE_BYTES));
  a = rangesStart(hosts, 8, 0, 999999);
  b = rangesStart(hosts, 8, 0, 999999);
  assert(a && b && rangesReserved(a, used) == 8 && rangesReserved(b, NULL) == 4);
  assert(sourceResume(&s, a)->ip == hosts[0].ip);
  assert(!rangesStart(hosts, 2, 0, 999999));
  assert(rangesPoll(a, 0, "test", HASH, 7, &disk, out, NULL, NULL) == RANGE_MORE && opened == 8);
  rangesFree(a);
  rangesFree(b);
  assert(!opened);

  throttled(0);
  throttled(1);
  size = 0xfffffffeu;
  prefix = size - 7 * RANGE_BYTES - 123;
  run(3, RANGE_DONE);
  drop = 1;
  run(3, RANGE_DONE);
  run(2, RANGE_SINGLE);
  drop = 0;
  stall = 1;
  run(2, RANGE_SINGLE);
  stall = 0;
  writeError = 1;
  run(2, RANGE_WRITE_ERROR);
  writeError = 0;
  refuse = 1;
  run(2, RANGE_FAILED);
  refuse = 0;
  bad = "HTTP/1.0 200 OK";
  /* With only whole-file hosts, the ordinary retry must get a new peer. */
  s.count = s.ready = 2;
  s.next = 0;
  for (i = 0; i < 2; i++) {
    assert(sourceSelect(&s, used, 0, 2, 1, hosts, 2) == 2);
    sourceAdvance(&s, hosts, 2);
    assert(run(2, RANGE_SINGLE) == s.host[1 - i].ip);
  }
  s.count = s.ready = 4;
  s.next = 0;
  for (i = 0; i < 4; i++) {
    assert(sourceSelect(&s, used, 0, 2, 1, hosts, 2) == 2);
    sourceAdvance(&s, hosts, 2);
    assert(run(2, RANGE_SINGLE) == s.host[(i + 1) % 4].ip);
  }
  bad = "HTTP/1.1 503 Busy";
  assert(sourceSelect(&s, used, 0, 2, 1, hosts, 2) == 2 && hosts[0].ip == s.host[0].ip);
  sourceAdvance(&s, hosts, 2);
  run(2, RANGE_BUSY);
  assert(sourceResume(&s, NULL)->ip == s.host[2].ip);
  bad = "HTTP/1.1 206x";
  run(2, RANGE_FAILED);
  badLine = 3;
  for (i = 0; invalid[i]; i++) {
    bad = invalid[i];
    run(2, RANGE_FAILED);
  }
  size = 200000;
  prefix = 0;
  badLine = 1;
  bad = "Content-Range: bytes 0-65534/200000";
  run(2, RANGE_FAILED);
  bad = "Content-Range: bytes 0-65535/200001";
  run(2, RANGE_FAILED);
  bad = "Content-Range: bytes 4294967296-65535/200000";
  run(2, RANGE_FAILED);
  bad = "Content-Range: bytes +0-65535/200000";
  run(2, RANGE_FAILED);
  bad = "Content-Range: bytes 0-65535/200000x";
  run(2, RANGE_FAILED);
  bad = "X-Ignored: no range";
  run(2, RANGE_FAILED);
  badLine = 2;
  bad = "Content-Length: 65535";
  run(2, RANGE_FAILED);
  bad = "X-Ignored: no length";
  run(2, RANGE_FAILED);
  piecesTests();
  puts("Range tests OK");
  return 0;
}
