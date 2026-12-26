/* Exercise the real range scheduler against deterministic short reads. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ranges.h"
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
  if (!s && (drop || stall || tick < 25))
    return 0;
  if (left < (unsigned int)length)
    length = left;
  memset(buf, (p->start - prefix) / RANGE_BYTES, length);
  p->sent += length;
  return length;
}

int bigWrite(int file, const void *buf, int length, unsigned int position)
{
  int i;
  assert(file == 7 && position == disk);
  for (i = 0; i < length; i++)
    assert(((const unsigned char *)buf)[i] == (position - prefix) / RANGE_BYTES);
  if (writeError)
    return 0;
  disk += length;
  return 1;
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
    result = rangesPoll(r, 0xfffffe00u + tick * 100, "test", HASH, 7, &received, &fallback);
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
  assert(rangesPoll(a, 0, "test", HASH, 7, &disk, out) == RANGE_MORE && opened == 8);
  rangesFree(a);
  rangesFree(b);
  assert(!opened);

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
  puts("Range tests OK");
  return 0;
}
