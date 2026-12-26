#include <assert.h>
#include "../!CocoGnut/c/peer_tls"

static int starts, closed, detect, state, encrypted, fail;
int netConnectToAddr(int ip, int port) { assert(ip && port); return 7; }
int netStartTLS(int sock, int server)
{
  assert(sock == 7 && server == (detect == 1));
  starts++;
  return fail ? -1 : 0;
}
void netCloseSocket(int sock) { assert(sock == 7); closed++; }
int netEncrypted(int sock) { assert(sock == 7); return encrypted; }
int netDetectTLS(int sock) { assert(sock == 7); return detect; }
int netCheckConnectionState(int sock) { assert(sock == 7); return state; }

int main(void)
{
  int stage = 0;
  peerTLSInit(1);
  peerTLSHint(1, 100);
  assert(peerConnect(1, 101) == 7 && !starts);
  assert(peerConnect(1, 100) == 7 && starts == 1);
  fail = 1;
  assert(peerConnect(1, 100) < 0 && closed == 1);
  peerTLSInit(2);
  assert(peerConnect(2, 100) < 0 && closed == 2);
  assert(peerAcceptTLS(7, &stage) < 0);
  fail = 0;
  detect = 2;
  assert(!peerAcceptTLS(7, &stage) && !stage);
  detect = 1;
  state = ENET_CONNECTING;
  assert(!peerAcceptTLS(7, &stage) && stage == 1);
  state = ENET_CONNECTED;
  assert(peerAcceptTLS(7, &stage) < 0);
  encrypted = 1;
  assert(peerAcceptTLS(7, &stage) == 1 && stage == 2 && starts == 4);
  stage = 0;
  peerTLSInit(0);
  assert(peerAcceptTLS(7, &stage) < 0);
  detect = 0;
  assert(peerAcceptTLS(7, &stage) == 1 && starts == 4);
  return 0;
}
