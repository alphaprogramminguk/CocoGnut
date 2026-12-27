/* Host tests and fuzzing for c/wire, c/netstream and c/charset: see test.sh */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zlib.h>

#include "wire.h"
#include "netstream.h"
#include "charset.h"

/* Just the slot fields needed by the admission rules, without DeskLib. */
enum { STATUS_RESOLVING = 3, STATUS_CONNECTING, STATUS_CONNECTED, STATUS_DYING };
enum { GNET_INCOMING, GNET_OUTGOING, BINARY_YES = 2, MAX_UPLOADS = 32 };
struct upload { int ip, status; };
struct gnet { int ip, root, type, status, binary; };
#include "../!CocoGnut/h/netpolicy"

static void testPolicy(void)
{
  unsigned int bytes = 0;
  struct upload uploads[MAX_UPLOADS] = {{0}};
  struct gnet peers[2] = {{0}};
  struct try hosts[8];
  int a, neighbour, b, c, port = 0, i;

  /* No renewal on a trickle. A full block renews even during a resume skip. */
  for (i = 0; i < 4095; i++)
    assert(!downloadProgress(&bytes, 1));
  assert(downloadProgress(&bytes, 1) && bytes == 0);
  assert(downloadProgress(&bytes, 8192) && !downloadProgress(&bytes, 1));

  assert(wireParseAddress("9.8.7.1", &a, &port));
  assert(wireParseAddress("9.8.7.254", &neighbour, &port));
  assert(wireParseAddress("9.8.6.1", &b, &port));
  assert(wireParseAddress("9.8.5.1", &c, &port));
  assert(!uploadRoom(uploads, a, 0, 2) && uploadRoom(uploads, a, 1, 0));
  uploads[0].ip = uploads[1].ip = a;
  uploads[0].status = STATUS_CONNECTED;
  assert(!uploadRoom(uploads, a, 1, 2) && !uploadRoom(uploads, a, 3, 0));
  assert(!uploadRoom(uploads, a, 3, -1) && uploadRoom(uploads, a, 3, 2));
  uploads[1].status = STATUS_CONNECTING;
  assert(!uploadRoom(uploads, a, 3, 99) && uploadRoom(uploads, neighbour, 3, 2));
  uploads[1].status = STATUS_DYING;
  assert(uploadRoom(uploads, a, 3, 2));

  peers[0].ip = peers[0].root = a;
  peers[0].type = GNET_INCOMING;
  peers[0].status = STATUS_CONNECTED;
  assert(!peerRoom(peers, 2, 0, 0, a, a, peers));
  assert(peerRoom(peers, 2, 1, 0, a, a, peers)); /* Incoming only */
  assert(!peerRoom(peers, 2, 1, 1, a, a, peers));
  assert(peerRoom(peers, 2, 2, 20, a, a, peers));
  assert(peerRoom(peers, 2, 1, 20, a, a, NULL)); /* Incomplete inbound */
  peers[0].binary = BINARY_YES;
  peers[1].type = GNET_INCOMING;
  assert(!peerRoom(peers, 2, 1, 0, b, b, peers + 1));
  assert(!peerRoom(peers, 2, 3, 20, b, b, peers + 1));
  assert(!peerRoom(peers, 2, 3, 20, neighbour, neighbour, NULL));
  assert(peerRoom(peers, 2, 3, 20, b, b, NULL));
  peers[0].type = GNET_OUTGOING;
  peers[0].status = STATUS_CONNECTING;
  peers[0].root = b;
  assert(!peerRoom(peers, 2, 3, 20, c, b, NULL)); /* Sibling referral */
  assert(!peerRoom(peers, 2, 3, 20, b, b, NULL)); /* Original source */
  assert(peerRoom(peers, 2, 3, 20, c, c, NULL)); /* Independent cache entry */
  assert(peerRoom(peers, 2, 3, 20, a, b, peers)); /* Own final handshake */

  for (i = 0; i < 8; i++) {
    hosts[i].ip = a;
    ((unsigned char *)&hosts[i].ip)[3] = i + 1;
    hosts[i].root = b;
    assert(cacheRoom(hosts, i, hosts[i].ip, 6346, b));
  }
  assert(!cacheRoom(hosts, 1, a, 6347, c) && hosts[0].root == b);
  assert(!cacheRoom(hosts, 8, neighbour, 6346, c));
  assert(!cacheRoom(hosts, 8, c, 6346, b));
  assert(cacheRoom(hosts, 8, c, 6346, 0));
  assert(!cacheRoom(hosts, 8, a, 6347, 0));
  assert(hosts[0].root == a && hosts[0].port == 6347);
}

static struct gnet_id id = {"0123456789abcde"};
static int calls;

static void decodeAll(const void *message, int length)
{
  struct wireReader r;
  struct wireHeader h;
  struct wirePong pong; struct wireBye bye; struct wireQuery query;
  struct wirePush push; struct wireVendor vendor; struct wireHits hits;
  struct wireHit hit; struct wireHost hosts[300];
  unsigned char tls[300];
  int i;

  wireReadHostsTLS(message, length, message, hosts, 300, tls);
  wireReaderInit(&r, message, length);
  if (!wireReadHeader(&r, &h)) return;
#define TRY(call) do { struct wireReader c = r; calls += call; } while (0)
  TRY(wireReadPong(&c, &pong));
  TRY(wireReadBye(&c, &bye));
  TRY(wireReadQuery(&c, &query) && strlen(query.text) < 70000);
  TRY(wireReadPush(&c, &push));
  TRY(wireReadVendor(&c, &vendor));
  { struct wireReader c = r;
    if (wireReadHits(&c, &hits))
      for (i = 0; i < hits.count; i++) {
        /* Framing is guaranteed; individual identities may be invalid. */
        if (wireReadHit(&hits.results, &hit))
          calls += strlen(hit.name) + strlen(hit.info) + strlen(hit.sha1);
        assert(!hits.results.bad);
      } }
}

static int makeHits(unsigned char *buf, int size)
{
  struct wireWriter w;
  unsigned char ggep[] = {0xC3, 0x81, 'H', 0x40 | 21, 1, 1,2,3,4,5,6,7,8,9,10,
                          11,12,13,14,15,16,17,0x1C,19,20, 0};

  wireWriterInit(&w, buf, size);
  wireWriteHeader(&w, &id, 0x81, 4, 0);
  wireWrite8(&w, 3); wireWrite16(&w, 53981); wireWriteIP(&w, 0x04030201);
  wireWrite32(&w, 1000);
  wireWrite32(&w, 7); wireWrite32(&w, 123456); wireWriteString(&w, "a song.mp3");
  wireWriteString(&w, "128 kbps\x1Curn:sha1:PLSTHIPQGSSZTS5FJUPAKUZWUGYQYPFB");
  wireWrite32(&w, 8); wireWrite32(&w, 9); wireWriteString(&w, "b");
  wireWriteBytes(&w, ggep, sizeof(ggep));
  wireWrite32(&w, 9); wireWrite32(&w, -1); wireWriteString(&w, "c");
  /* 5 GB, as COBS encodes it */
  wireWriteString(&w, "\xC3\xC2LF\x46\x01\x01\x01\x03\x40\x01");
  wireWriteBytes(&w, "GTKG", 4); wireWrite8(&w, 4);
  wireWrite8(&w, 1 | 4 | 0x20); wireWrite8(&w, 1 | 0x20);
  wireWrite16(&w, 0);
  wireWriteTLS(&w);
  wireWriteBytes(&w, &id, 16);
  return wireFinish(&w);
}

static int readOne(const char *ext, struct wireHit *hit)
{
  char buf[512];
  struct wireWriter w;
  struct wireReader r;
  wireWriterInit(&w, buf, sizeof(buf));
  wireWrite32(&w, 1);
  wireWrite32(&w, -1);
  wireWriteString(&w, "file");
  wireWriteString(&w, ext);
  assert(!w.bad);
  wireReaderInit(&r, buf, w.length);
  return wireReadHit(&r, hit);
}

#define SHA "AEBAGBAFAYDQQCIKBMGA2DQPCAIREEYU"
#define TREE SHA "CULBOGA"
#define RAW20 "\1\2\3\4\5\6\7\10\11\12\13\14\15\16\17\20\21\22\23\24"
#define RAW24 RAW20 "\25\26\27\30"
#define BP "urn:bitprint:" SHA "." TREE
#define TT "TT\x58" RAW24
#define H "H\x6D\2" RAW20 RAW24

static void testIdentity(void)
{
  struct wireHit hit;
  char root[40];

  assert(readOne("URN:sha1:" SHA "\x1C" BP, &hit));
  assert(hit.root.present == 1 && !memcmp(hit.root.bytes, RAW24, 24));
  wireRootText(&hit.root, root);
  assert(!strcmp(root, TREE));
  assert(readOne("\xC3\x02" TT "\x81" H "\x1Curn:sha1:" SHA, &hit));
  assert(!strcmp(hit.sha1, SHA) && !memcmp(hit.root.bytes, RAW24, 24));
  assert(readOne("urn:sha1:" SHA "\x1C\xC3\x82" TT, &hit));
  assert(hit.root.present == 1 && !memcmp(hit.root.bytes, RAW24, 24));
  assert(readOne("\xC3\x81" H, &hit) && hit.root.present);
  assert(readOne("urn:tree:tiger:" TREE "\x1Curn:sha1:" SHA, &hit));
  assert(!readOne("urn:sha1:PLSTHIPQGSSZTS5FJUPAKUZWUGYQYP'B", &hit));
  assert(!readOne(BP "\x1Curn:sha1:PLSTHIPQGSSZTS5FJUPAKUZWUGYQYPFB", &hit));
  assert(!readOne("\xC3\x01" H "\x82TT\x58" RAW20 "abcd", &hit));
  assert(!readOne("\xC3\x02" TT "\x82TT\x58" RAW20 "abcd", &hit));
  assert(!readOne("\xC3\x01" H "\x81H\x55\1abcdefghijklmnopqrst", &hit));
  assert(!readOne(BP "\x1C\xC3\x81H\x55\2" RAW20, &hit));
  assert(!readOne("urn:bitprint:" SHA "." SHA "CULBOGB", &hit));
  assert(!readOne("urn:bitprint:" SHA, &hit));
  assert(!readOne("\xC3\x82LF\x48" "1234567\x80", &hit));
  assert(readOne("", &hit) && !hit.root.present && !hit.sha1[0]);
}

static void testPushTLS(void)
{
  unsigned char buf[WIRE_HEADER + 26 + WIRE_TLS_BYTES + 1];
  struct wireWriter w;
  struct wireReader r;
  struct wireHeader h;
  struct wirePush push;
  int length, i;

  wireWriterInit(&w, buf, sizeof(buf) - 1);
  wireWriteHeader(&w, &id, 0x40, 4, 0);
  wireWriteBytes(&w, &id, 16);
  wireWrite32(&w, 42);
  wireWriteIP(&w, 0x04030201);
  wireWrite16(&w, 6346);
  length = wireFinish(&w);
  assert(length == WIRE_HEADER + 26);
  wireReaderInit(&r, buf, length);
  assert(wireReadHeader(&r, &h) && wireReadPush(&r, &push) && !push.tls);
  wireWriteTLS(&w);
  length = wireFinish(&w);
  assert(length == WIRE_HEADER + 26 + WIRE_TLS_BYTES);
  assert(!memcmp(buf + WIRE_HEADER + 26, "\xC3\x83TLS\x40", 6));
  wireReaderInit(&r, buf, length);
  assert(wireReadHeader(&r, &h) && h.length == 32 && wireReadPush(&r, &push));
  assert(push.tls && !memcmp(&push.servent, &id, 16) && push.index == 42);
  assert(push.ip == 0x04030201 && push.port == 6346);
  for (i = 0; i < h.length; i++) {
    wireReaderInit(&r, buf + WIRE_HEADER, i);
    assert(wireReadPush(&r, &push) == (i >= 26) && !push.tls);
  }
  buf[length - 1] = 0x41;
  buf[length] = 0;
  wireReaderInit(&r, buf + WIRE_HEADER, h.length + 1);
  assert(wireReadPush(&r, &push) && !push.tls);
}

static void testTLS(void)
{
  unsigned char buf[2048], tls[9];
  struct wireReader r;
  struct wireHits hits;
  struct wireWriter w;
  struct wireHost hosts[9];
  int length = makeHits(buf, sizeof(buf)), i;
  unsigned char *marker = buf + length - 16 - 6;

#define NO_HINT() do { \
  wireReaderInit(&r, buf + WIRE_HEADER, length - WIRE_HEADER); \
  assert(wireReadHits(&r, &hits) && !hits.tls); \
} while (0)
  marker[-5] = 2; NO_HINT(); /* No scanning past the declared open data */
  marker[-5] = 255; NO_HINT();
  marker[-5] = 4; marker[-3] = 1; NO_HINT();
  marker[-3] |= 0x20; marker[1] = 3; NO_HINT(); /* Missing last entry */
  marker[1] = 0x83; marker[5] = 0x41; NO_HINT(); /* GUID is not payload */
  buf[length++] = 0; NO_HINT(); /* Complete but non-empty TLS */
  marker[-5] = 2; marker[-4] = 5; marker[-3] = 1;
  memcpy(marker - 2, &id, 16);
  length = marker - 2 - buf + 16;
  NO_HINT(); /* Legacy two-byte QHD, no GGEP */
  assert(hits.push == 1 && hits.busy == 0 && !memcmp(&hits.servent, &id, 16));
#undef NO_HINT

  wireWriterInit(&w, buf, sizeof(buf));
  wireWriteHeader(&w, &id, 1, 1, 0);
  wireWrite16(&w, 6346); wireWriteIP(&w, 0); wireWrite32(&w, 0); wireWrite32(&w, 0);
  wireWriteBytes(&w, "\xC3\x03IPP", 5); wireWrite8(&w, 0x40 | 54);
  for (i = 0; i < 9; i++) {
    wireWriteIP(&w, i == 1 ? 0x0100000A : 0x04040808);
    wireWrite16(&w, 6346 + i);
  }
  wireWriteBytes(&w, "\x87IPP_TLS\x42\xA1\x80", 11);
  length = wireFinish(&w);
  assert(wireReadHostsTLS(buf, length, &id, hosts, 9, tls) == 8);
  for (i = 0; i < 8; i++) {
    assert(hosts[i].port == 6346 + i + (i > 0));
    assert(tls[i] == (i == 0 || i == 1 || i == 6 || i == 7));
  }
  for (i = WIRE_HEADER + 14; i < length; i++) {
    buf[i] ^= 0xFF;
    decodeAll(buf, length);
    buf[i] ^= 0xFF;
  }
  buf[length - 3] = 0x41; w.length--; length = wireFinish(&w);
  assert(wireReadHostsTLS(buf, length, &id, hosts, 9, tls) == 8);
  assert(tls[6] && !tls[7]); /* Missing trailing zero bytes */
  buf[length - 2] = 0x42;
  assert(wireReadHostsTLS(buf, length, &id, hosts, 9, tls) == 8);
  for (i = 0; i < 8; i++) assert(!tls[i]);
  buf[0]++;
  assert(wireReadHostsTLS(buf, length, &id, hosts, 9, tls) == -1);
}

static void testMessages(void)
{
  unsigned char buf[2048], raw[20] = {0};
  struct wireReader r; struct wireHeader h; struct wireHits hits;
  struct wireHit hit; struct wireWriter w; struct wireHost hosts[4];
  struct wireBye bye; struct wireQuery q;
  char sha1[WIRE_SHA1];
  int length = makeHits(buf, sizeof(buf)), i, ip, port;

  assert(length > 0);
  wireReaderInit(&r, buf, length);
  assert(wireReadHeader(&r, &h) && h.type == 0x81 && h.length == length - 23);
  assert(wireReadHits(&r, &hits) && hits.port == 53981 && hits.ip == 0x04030201);
  assert(!strcmp(hits.vendor, "GTKG") && hits.push == 1 && hits.busy == 0 && hits.tls);
  assert(!memcmp(&hits.servent, &id, 16));
  assert(wireReadHit(&hits.results, &hit) && hit.index == 7 && hit.size == 123456);
  assert(!strcmp(hit.info, "128 kbps") && !strcmp(hit.sha1, "PLSTHIPQGSSZTS5FJUPAKUZWUGYQYPFB"));
  /* A GGEP hash containing the HUGE separator */
  assert(wireReadHit(&hits.results, &hit) && strlen(hit.sha1) == 32);
  /* Large file, no identity */
  assert(wireReadHit(&hits.results, &hit) && hit.sha1[0] == 0);
  assert(hit.size == 5LL << 30);
  /* Cut short anywhere, this must be refused or at least harmless */
  for (i = 0; i < length; i++) {
    unsigned char *cut = malloc(i ? i : 1);
    memcpy(cut, buf, i); decodeAll(cut, i); free(cut);
  }
  assert(makeHits(buf, 100) == -1);

  /* RFC 4648 */
  memcpy(raw, "foobar", 6); wireSha1Text(raw, sha1);
  assert(!strncmp(sha1, "MZXW6YTBOI", 9) && strlen(sha1) == 32);

  /* A host cache's pong */
  wireWriterInit(&w, buf, sizeof(buf));
  wireWriteHeader(&w, &id, 1, 1, 0);
  wireWrite16(&w, 6346); wireWriteIP(&w, 0); wireWrite32(&w, 0); wireWrite32(&w, 0);
  wireWrite8(&w, 0xC3); wireWrite8(&w, 0x02); wireWriteBytes(&w, "DU", 2);
  wireWrite8(&w, 0x41); wireWrite8(&w, 9);
  wireWrite8(&w, 0x83); wireWriteBytes(&w, "IPP", 3); wireWrite8(&w, 0x40 | 12);
  wireWriteBytes(&w, "\x08\x08\x04\x04\xCA\x18" "\x0A\x00\x00\x01\xCA\x18", 12);
  length = wireFinish(&w);
  assert(wireReadHosts(buf, length, &id, hosts, 4) == 1 && hosts[0].port == 6346);
  buf[0]++; assert(wireReadHosts(buf, length, &id, hosts, 4) == -1);

  wireReaderInit(&r, "\xF5\x01" "Busy\r\nX: y", 12);
  assert(wireReadBye(&r, &bye) && bye.code == 501 && !strcmp(bye.text, "Busy"));
  wireReaderInit(&r, "\0\0abc", 5); assert(!wireReadQuery(&r, &q));
  wireReaderInit(&r, "\0\0abc", 6); assert(wireReadQuery(&r, &q) && !strcmp(q.text, "abc"));

  assert(wireParseAddress("8.8.4.4:53981, 1.", &ip, &port) == 13 && port == 53981);
  assert(wireParseAddress("8.8.4.4", &ip, &port) == 7);
  assert(!wireParseAddress("8.8.4.256:1", &ip, &port) && !wireParseAddress("8.8.4", &ip, &port));
  assert(!wireParseAddress("8.8.4.4:70000", &ip, &port) && !wireParseAddress("", &ip, &port));
  wireParseAddress("192.168.1.1:80", &ip, &port); assert(!wirePublicAddress(ip, port));
  wireParseAddress("8.8.4.4:80", &ip, &port);
  assert(wirePublicAddress(ip, port) && !wirePublicAddress(ip, 0));
}

static void testStream(int compress, int step)
{
  struct netStream a = {0}, b = {0};
  unsigned char buf[2048], big[WIRE_HEADER + WIRE_MAX_PAYLOAD];
  const unsigned char *message;
  struct wireWriter w;
  int i, n, length = makeHits(buf, sizeof(buf)), bigLength, got = 0;

  for (i = 0; i < (int)sizeof(big); i++) big[i] = rand();
  wireWriterInit(&w, big, sizeof(big));
  wireWriteHeader(&w, &id, 0x30, 1, 0);
  w.length = sizeof(big);
  bigLength = wireFinish(&w);

  if (compress) { assert(streamDeflate(&a)); assert(streamInflate(&b)); }
  for (i = 0; i < 20; i++) assert(streamQueue(&a, buf, length));
  assert(streamQueue(&a, big, bigLength));
  if (compress) assert(a.outLength < bigLength + 20 * length);

  while (a.outLength > 0) {
    unsigned char *part;
    n = a.outLength < step ? a.outLength : step;
    part = malloc(n); memcpy(part, a.out, n);
    streamSent(&a, n);
    streamFeed(&b, part, n);
    while ((n = streamNext(&b, &message)) > 0) {
      assert(got < 20 ? n == length && !memcmp(message, buf, n)
                      : n == bigLength && !memcmp(message, big, n));
      got++;
    }
    assert(n == 0);
    free(part);
  }
  assert(got == 21 && b.inSize == bigLength);

  for (i = 0; streamQueue(&a, big, bigLength); i++) assert(i < 10);
  memset(buf, 0xFF, sizeof(buf));
  streamFeed(&b, buf, sizeof(buf));
  assert(streamNext(&b, &message) == -1);
  streamFree(&a); streamFree(&b); streamFree(&b);
}

static void testBomb(void)
{
  /* Megabytes of pings in little data must not all be held in memory */
  struct netStream a = {0}, b = {0};
  const unsigned char *message;
  unsigned char ping[23] = {0};
  int i, n = 0;

  streamDeflate(&a); streamInflate(&b);
  for (i = 0; i < 5000; i++) streamQueue(&a, ping, 23);
  streamFeed(&b, a.out, a.outLength);
  while (streamNext(&b, &message) == 23) n++;
  assert(n == 5000 && b.inSize <= 4096);
  streamFree(&a); streamFree(&b);
}

static void same(char *got, const char *wanted)
{
  if (got == NULL || strcmp(got, wanted)) { printf("%s, not %s\n", got, wanted); abort(); }
  free(got);
}

static void ros(const char *local, const char *disc)
{
  char out[100];

  convertFilenameROS(local, out, 1); assert(strcmp(out, disc) == 0);
  convertFilenameROS(disc, out, 0);  assert(strcmp(out, local) == 0);
}

static void testCharset(void)
{
  unsigned int ucs[256];
  int i, lost;

  /* As Latin 1, until told otherwise */
  ros("\xE0 la.mp3", "\xE0\xA0la/mp3");
  same(charsetToLocal("Caf\xC3\xA9 e\xCC\x81", &lost), "Caf\xE9 e"); assert(lost == 0);
  same(charsetToLocal("\xE6\x97\xA5\xF0\x9F\x98\x80.mp3", &lost), "__.mp3"); assert(lost == 2);
  same(charsetToLocal("Caf\xE9", &lost), "Caf\xE9"); /* Not UTF-8 */
  same(charsetToLocal("\xC0\xAF", NULL), "\xC0\xAF"); /* Overlong / is not a / */
  same(charsetToLocal("\xC2\x85", NULL), "_"); /* Control character */
  same(charsetToLocal("a\xE2\x82", NULL), "a\xE2_"); /* Cut short */
  same(charsetToUTF8("Caf\xE9"), "Caf\xC3\xA9");
  same(charsetFold("CAF\xC3\x89 \xC3\x98\xC3\x9F\xC3\x97\xC3\xBF E\xCC\x81\n"),
       "cafe \xC3\xB8\xC3\x9F\xC3\x97y e ");
  same(charsetFold("CAF\xC9"), "cafe");

  /* RISC OS has the euro at 0x80, and not all characters are defined */
  for (i = 0; i < 256; i++) ucs[i] = i;
  ucs[0x80] = 0x20AC; ucs[0x83] = -1;
  charsetSetAlphabet(ucs);
  same(charsetToLocal("5\xE2\x82\xAC", &lost), "5\x80"); assert(lost == 0);
  same(charsetToUTF8("5\x80\x83"), "5\xE2\x82\xAC_");

  charsetSetAlphabet(NULL);
  ros("\xC3\xA0 la.mp3", "\xC3\xA0\xC2\xA0la/mp3"); /* This has an A0 in the a-grave */
  same(charsetToLocal("\xE6\x97\xA5", &lost), "\xE6\x97\xA5"); assert(lost == 0);
  same(charsetToUTF8("\xF0\x9F\x98\x80"), "\xF0\x9F\x98\x80");
  same(charsetToLocal("Caf\xE9", NULL), "Caf\xC3\xA9");
}

static int hasSome(unsigned int c) { return (c >= 0x20 && c < 0x250 && c != 0x7F) || c == 0x65E5; }

static void testToFont(void)
{
  same(charsetToFont("\xC5\x81\xC3\xB3 \xE6\x97\xA5\xE6\x9C\xAC", hasSome), "\xC5\x81\xC3\xB3 \xE6\x97\xA5_");
  same(charsetToFont("e\xCC\x81\xF0\x9F\x98\x80\x1F", hasSome), "e__"); /* Accent, emoji, control */
  same(charsetToFont("Caf\xE9", hasSome), "Caf\xC3\xA9"); /* Not UTF-8 */
}

static void testDamagedGgep(void)
{
  /* Each of these starts a GGEP block that only fails at the end of the
     message. Looking at them all takes over a second for each message */

  static unsigned char buf[65000];
  struct wireReader    r;
  struct wireQuery     query;
  clock_t              start = clock();
  int                  i;

  memcpy(buf, "\0\0a", 4);

  for (i = 4; i + 5 <= (int)sizeof(buf); i += 5)
    memcpy(buf + i, "\x1C\xC3\x01xB", 5);

  for (i = 0; i < 20; i++)
  {
    wireReaderInit(&r, buf, sizeof(buf));
    wireReadQuery(&r, &query);
  }

  assert(clock() - start < CLOCKS_PER_SEC);
}

static void fuzz(int rounds)
{
  unsigned char buf[2048], ggep[64];
  char out[128];
  unsigned int alphabet[256];
  int i, j, length, good = makeHits(buf, sizeof(buf));

  for (i = 0; i < 256; i++) alphabet[i] = i % 3 ? i * 300 : -1;

  for (i = 0; i < rounds; i++) {
    unsigned char *copy;
    struct netStream s = {0};
    const unsigned char *message;

    length = rand() % 4 ? good : rand() % good + 1;
    copy = malloc(length); memcpy(copy, buf, length);
    for (j = rand() % 12; j >= 0; j--) copy[rand() % length] = rand() % 3 ? rand() : 0;
    decodeAll(copy, length);
    if (i % 2) streamInflate(&s);
    streamFeed(&s, copy, length);
    for (j = 0; j < 100 && streamNext(&s, &message) > 0; j++) ;
    streamFree(&s);
    free(copy);

    for (j = 0; j < 64; j++) ggep[j] = rand();
    ggep[0] = 0xC3; ggep[1] = rand() % 2 ? 0xE1 : 0xC1; ggep[2] = 'H'; ggep[3] = 0x40 | rand() % 60;
    ggep[63] = 0;
    if (i % 1000 == 0) charsetSetAlphabet(i % 2000 ? NULL : alphabet);
    free(charsetToLocal((char *)ggep + 4, NULL));
    free(charsetToFont((char *)ggep + 4, hasSome));
    free(charsetToUTF8((char *)ggep + 4)); free(charsetFold((char *)ggep + 4));
    calls += wireGgepFind(ggep, 64, "H", out, sizeof(out));
  }
}

int main(int argc, char **argv)
{
  srand(1);
  testPolicy();
  testIdentity();
  testTLS();
  testPushTLS();
  testMessages();
  testToFont(); /* Before the alphabet is changed */
  testCharset();
  testStream(0, 1); testStream(0, 1000); testStream(1, 1); testStream(1, 1000);
  testBomb();
  testDamagedGgep();
  fuzz(argc > 1 ? atoi(argv[1]) : 1000000);
  puts("All OK");
  return 0;
}
