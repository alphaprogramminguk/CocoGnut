/* Real Gnutella headers, poll loop and deflate queues, deterministic socket. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "netstream.h"
#include "wire.h"
#include "gnet-types.h"
#include "../!CocoGnut/h/gnet_main"
#include "../!CocoGnut/h/peer_tls"

struct gnet_c {
  struct gnet array[MAX_GNETS];
  int connected, connected_ultrapeer, gnetarraysize, firewallChecking;
  struct { int ip, force_ip, ultrapeers_aim, ultrapeers_try; } settings;
};
static struct { struct gnet_c gnet; } app, *ref = &app;
static struct gnet *p = app.gnet.array;
static int mode, encrypted, starts, state, failStart, hint, detect, reads;
static int limit, used, pings;
static char output[4096];
static const char *input;

#define TRUE 1
#define FALSE 0
#define VERSION "test"
#define debug(...) ((void)0)
#define debugRaw(...)
#define timeoutReset(...)
#define updateTypeIcon(...)
#define updateStatusIcons(...)
#define updateSentReceived(...)
#define incrementSent(...)
#define setStatusText(...)
#define setUserAgent(...)
#define queryQueueCheck(...)
#define queryQueueNewConnection(...)
#define removeTry(...) ((void)0)
#define gwebNewData(...) abort()
#define hostCacheData(...) 0
#define acceptableIP(...) 1
#define peerRoom(...) ((slot)->ip != 0)
#define firewallReceivedTCP() abort()
#define pollMessages(...) abort()
#define downloadGIVReceived(...) abort()
#define downloadHeadersReceived(...) abort()
#define downloadReplyReceived(...) abort()
#define downloadHeader(...) abort()
#define uploadHeadersReceived(...) abort()
#define uploadGETReceivedFromPush(...) abort()
#define uploadRangeHeader(...) abort()
static int socketCheckState(int s) { assert(s == 8); return state; }
#define socketClosed(s) 0
#define socketGetError() "error"
#define copyText(out, size, in) snprintf(out, size, "%s", in)

void closeConnection(int n, char *reason)
{
  assert(!n && *reason);
  p->status = STATUS_DYING;
}

int peerTLSMode(void) { return mode; }
int peerEncrypted(int s) { assert(s == 8); return encrypted; }
void peerTLSHint(int ip, int port) { assert(ip == 123 && port == 6346); hint = 1; }
int peerAcceptTLS(int s, int *stage)
{
  assert(s == 8 && *stage == (detect ? 1 : 0));
  *stage = detect ? 2 : 1;
  return detect;
}
int peerUpgrade(int s, int server)
{
  assert(s == 8 && server == (p->type == GNET_INCOMING));
  assert(!p->stream.outLength && !p->stream.deflater && !p->stream.inflater);
  assert(++starts == 1);
  return -failStart;
}
static int socketSendData(int s, const void *buf, int n)
{
  assert(s == 8 && (!starts || encrypted));
  if (n > limit)
    n = limit;
  assert(used + n < (int)sizeof(output));
  memcpy(output + used, buf, n);
  used += n;
  output[used] = 0;
  return n;
}
static int socketReadLine(int s, char *buf, int cap, int eol, int *ok, int *len)
{
  const char *lf;
  assert(s == 8 && eol == 1 && !starts && input);
  reads++;
  lf = strchr(input, '\n');
  assert(lf && lf - input < cap);
  *ok = 1;
  *len = lf - input + 1;
  memcpy(buf, input, *len - 1);
  buf[*len - 1] = 0;
  input = lf + 1;
  return 0;
}
static void sendPing(int n, int ttl)
{
  static const char ping[WIRE_HEADER] = {0};
  assert(ttl == 1 && p->binary == BINARY_YES && (!starts || encrypted));
  pings++;
  sendData(n, ping, sizeof(ping));
}
#include "gnet-code.h"

static void reset(int type, int policy)
{
  p->status = STATUS_DOINGSODALL;
  ref->gnet.gnetarraysize = MAX_GNETS;
  ref->gnet.connected_ultrapeer = 0;
  ref->gnet.settings.ultrapeers_aim = 2;
  assert(newConnection(&ref->gnet, GNET_OUTGOING) == 0);
  p->socket = 8;
  p->ip = 123;
  p->port = 6346;
  p->type = type;
  p->status = STATUS_CONNECTED;
  mode = policy;
  state = 2;
  limit = sizeof(output);
  starts = failStart = encrypted = pings = hint = reads = detect = used = 0;
  input = NULL;
  output[0] = 0;
}

static void receive(const char *text)
{
  input = text;
  while (*input && p->status == STATUS_CONNECTED)
    connectionPoll(0);
  input = NULL;
}

#define REPLY "GNUTELLA/0.6 200 OK\r\nX-Ultrapeer: True\r\n"
#define OFFER "Upgrade: TLS/1.0\r\n"
#define ACCEPT "Connection: Upgrade\r\n"
#define REQUEST "GNUTELLA CONNECT/0.6\r\nX-Ultrapeer: True\r\n"

int main(void)
{
  int i;
  struct wireWriter w;
  unsigned char bytes[WIRE_HEADER];
  reset(GNET_OUTGOING, 1);
  sendInit(0, GNET_OUTGOING);
  assert(strstr(output, OFFER) && !strstr(output, ACCEPT));
  assert(strstr(output, "X-Features: tls/1.0\r\n"));
  used = limit = 0;
  receive(REPLY "Accept-Encoding: deflate\r\nContent-Encoding: deflate\r\n"
          "Connection: keep-alive, upGrade\r\nUpgrade: tls/1.0\r\n\r\n");
  wireWriterInit(&w, bytes, sizeof(bytes));
  w.length = WIRE_HEADER;
  assert(!sendMessage(0, &w));
  assert(hint && !starts && !pings && !used);
  limit = 3;
  for (i = 0; i < 40; i++)
    connectionPoll(0);
  assert(starts && !pings && !p->stream.deflater && !p->stream.inflater);
  assert(!strcmp(output, "GNUTELLA/0.6 200 OK\r\n" ACCEPT "Content-Encoding: deflate\r\n\r\n"));
  limit = sizeof(output);
  state = 4;
  encrypted = 1;
  connectionPoll(0);
  assert(pings == 1 && p->stream.deflater && p->stream.inflater);

  reset(GNET_UNKNOWN, 1);
  connectionPoll(0);
  assert(!reads && p->capabilities.tlsDetect == 1);
  detect = 1;
  receive(REQUEST OFFER "X-Features: tls/1.0\r\n\r\n");
  assert(!hint && strstr(output, OFFER ACCEPT) && !starts);
  receive(REPLY ACCEPT "\r\n");
  connectionPoll(0);
  assert(starts && !pings);
  state = 4;
  encrypted = 1;
  connectionPoll(0);
  assert(pings == 1);

  reset(GNET_UNKNOWN, 1);
  connectionPoll(0);
  detect = 1;
  receive(REQUEST OFFER ACCEPT "\r\n" REPLY "\r\n");
  assert(p->status == STATUS_DYING && !pings);
  reset(GNET_UNKNOWN, 2);
  connectionPoll(0);
  detect = -1;
  connectionPoll(0);
  assert(p->status == STATUS_DYING && !reads);

  for (i = 0; i < 3; i++)
  {
    reset(GNET_OUTGOING, 1);
    receive(REPLY OFFER ACCEPT "\r\n");
    failStart = i == 0;
    state = i == 1 ? -1 : 4; /* Even "connected" must be encrypted. */
    connectionPoll(0);
    assert(starts && !pings && p->status == STATUS_DYING);
  }
  reset(GNET_OUTGOING, 1);
  receive(REPLY "Upgrade: notTLS/1.0\r\n" ACCEPT "\r\n");
  assert(p->status == STATUS_DYING && !pings);
  reset(GNET_OUTGOING, 1);
  receive(REPLY "X-Features: foo/1.0, TlS/1.0\r\n\r\n");
  assert(hint && !starts && pings);
  reset(GNET_OUTGOING, 2);
  sendInit(0, GNET_OUTGOING);
  assert(!used && p->status == STATUS_DYING);
  reset(GNET_OUTGOING, 2);
  encrypted = 1;
  sendInit(0, GNET_OUTGOING);
  assert(!strstr(output, OFFER));
  receive(REPLY "\r\n");
  assert(pings && !starts);
  reset(GNET_OUTGOING, 0);
  sendInit(0, GNET_OUTGOING);
  assert(!strstr(output, OFFER) && !strstr(output, "X-Features:"));
  receive(REPLY "\r\n");
  assert(pings && !starts);
  streamFree(&p->stream);
  puts("Gnutella TLS negotiation passed");
  return 0;
}
