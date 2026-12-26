#include <assert.h>
#include <stdio.h>
#include <string.h>

#define DIAGNOSTICS_TEST
#define MAX_ULTRAPEERS 4
#define STATUS_CONNECTED 5
#define BINARY_YES 2
#define GNET_INCOMING 0
#define GNET_OUTGOING 1
#define GNET_GWEBCACHE 4
struct gnet_capabilities { int qrp, vendor, bear7, gtkg7; };
struct gnet
{
  int status, type, binary, port, socket;
  char iptext[129];
  struct gnet_capabilities capabilities;
  struct { void *inflater, *deflater; } stream;
};
struct gnet_c
{
  struct gnet array[6];
  int gnetarraysize, trying, utries, tries, gweb_trying_try, gwebcaches;
  int port, firewallChecking, firewallRequestsTCP, firewalled, firewallNextCheck;
  struct { int allow_incoming, ultrapeers_aim; } settings;
};
static int triesAvailable(void) { return 0; }
static int udpCacheBusy(void) { return 1; }
static int peerEncrypted(int socket) { return socket == 1; }
static int peerTLSMode(void) { return 1; }
static void copyText(char *out, int size, const char *in)
{
  snprintf(out, size, "%s", in);
}
#include "../!CocoGnut/c/diagnostics"

int main(void)
{
  struct gnet_c g = {0};
  struct gnet *p = g.array;
  g.gnetarraysize = 6;
  g.settings.allow_incoming = g.firewalled = 1;
  snapshot(&g);
  assert(strstr(text[LISTENER], "could not open"));
  assert(strstr(text[REACH], "TCP unknown, UDP unknown"));
  assert(strstr(text[BOOTSTRAP], "UDP cache querying, web cache idle"));

  g.port = 6346;
  g.firewallChecking = g.firewallRequestsTCP = 1;
  p->status = STATUS_CONNECTED;
  p->type = GNET_OUTGOING;
  strcpy(p->iptext, "192.0.2.1");
  p->port = 6346;
  p[1] = *p;
  p[1].type = GNET_GWEBCACHE;
  p[1].binary = BINARY_YES;
  snapshot(&g);
  assert(strstr(text[NETWORK], "0 active") && strstr(text[NETWORK], "1 negotiating"));
  assert(!*text[FIRST] && strstr(text[REACH], "unknown (awaiting callback)"));
  g.firewallChecking = 0;
  g.firewallNextCheck = 100;
  p->binary = BINARY_YES;
  p->stream.inflater = p;
  p->capabilities.qrp = p->capabilities.bear7 = 1;
  snapshot(&g);
  assert(strstr(text[REACH], "unknown (no callback received)"));
  assert(strstr(text[NETWORK], "1 active") && !*text[FIRST + 1]);
  assert(strstr(text[FIRST], "Deflate: receive") && strstr(text[FIRST], "QRP TCP-back"));
  assert(strstr(text[FIRST], "plain") && strstr(text[SECURITY], "preferred"));
  p->socket = 1;
  g.firewalled = 0;
  p->stream.deflater = p;
  snapshot(&g);
  assert(strstr(text[REACH], "incoming connection seen"));
  assert(strstr(text[FIRST], "Deflate: both") && strstr(text[FIRST], "TLS"));
  diagnosticsClosed(p, "Ping timeout");
  diagnosticsClosed(p + 1, "Host not found");
  memset(g.array, 0, sizeof(g.array));
  snapshot(&g);
  assert(!*text[FIRST] && strstr(text[PEER_CLOSE], "192.0.2.1: Ping timeout"));
  assert(strstr(text[WEB_CLOSE], "Host not found"));
  return 0;
}
