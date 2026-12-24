/* Host self-check over loopback: gcc -Wall test.c EasyNet.c && ./a.out */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "EasyNet.h"

static int line(int s, char *buf, int size, int *length)
{
  int i, status = 0;

  for (i = 0; i < 1000; i++)
  {
    assert(netReadLine(s, buf, size, ENET_EOL_LF, &status, length) == 0);
    if (status || *length) break;
    usleep(1000);
  }
  return status;
}

int main(void)
{
  static char big[70000], buf[1024];
  int l, c, s, ip, port, n, i;

  l = netListen("127.0.0.1", 0);
  assert(l >= 0 && netAccept(l) == ENET_NOCONNECTION);
  assert(netGetLocalAddressInt(l, &ip, &port) == 0 && port > 0);
  assert(netListen("127.0.0.1", port) == ENET_ADDRESSINUSE);

  c = netConnectToHost("localhost", port);
  for (i = 0; netCheckConnectionState(c) != ENET_CONNECTED; i++)
  {
    assert(i < 1000);
    usleep(1000);
  }
  s = netAccept(l);
  assert(s >= 0 && netSocketClosed(s) == 0);
  assert(netReadLine(s, buf, 1024, ENET_EOL_LF, &i, &n) == 0 && !i && !n);

  /* CR kept, LF dropped, length counts the NUL; split line; binary after it */
  netSendData(c, "A: b\r\n\r", 7);
  assert(line(s, buf, 1024, &n) == 1 && n == 6 && !strcmp(buf, "A: b\r"));
  usleep(10000);
  assert(netReadLine(s, buf, 1024, ENET_EOL_LF, &i, &n) == 0 && !i && !n);
  netSendData(c, "\n\1\2\3", 4);
  assert(line(s, buf, 1024, &n) == 1 && n == 2 && !strcmp(buf, "\r"));
  assert(netReadData(s, buf, 1024) == 3 && buf[2] == 3);
  assert(netReadData(s, buf, 1024) == 0);

  /* Too long for the buffer: size reported, then readable */
  memset(big, 'x', sizeof(big));
  big[2999] = '\n';
  netSendData(c, big, 3000);
  assert(line(s, buf, 1024, &n) == 0 && n == 3000);
  assert(line(s, big, n, &n) == 1 && strlen(big) == 2999);

  /* Endless line is refused */
  memset(big, 'x', sizeof(big));
  assert(netSendData(c, big, sizeof(big)) == sizeof(big));
  for (i = 0; i < 1000 && !netReadLine(s, buf, 1024, ENET_EOL_LF, &n, &n); i++)
    usleep(100);
  assert(i < 1000);

  /* Peer closing, a refused connection, bad names and handles */
  while (netReadData(s, big, sizeof(big)) > 0);
  netCloseSocket(c);
  usleep(10000);
  assert(netSocketClosed(s) == 1);
  assert(netCheckConnectionState(c) == ENET_BADHANDLE && netSendData(999, "", 1) < 0);
  netCloseSocket(l);
  c = netConnectToAddr(ip, port);
  for (i = 0; (n = netCheckConnectionState(c)) == ENET_CONNECTING && i < 1000; i++)
    usleep(1000);
  assert(n < 0);
  c = netConnectToHost("no-such-host.invalid", 1);
  assert(netCheckConnectionState(c) == ENET_NOSUCHHOST);

  puts("EasyNet OK");

  s = netOpenUDP();
  c = netOpenUDP();
  assert(s >= 0 && c >= 0 && netResolve("localhost", &ip) == 0);
  assert(netReceiveFrom(s, buf, 9, &n, &i) == 0);
  assert(netSendTo(c, ip, 1, "x", 1) == 1);  /* binds it */
  netGetLocalAddressInt(c, &n, &port);
  assert(netSendTo(s, ip, port, "ping", 4) == 4);
  for (i = 0; (n = netReceiveFrom(c, buf, 9, &ip, &l)) <= 0; i++)
  {
    assert(i < 1000);
    usleep(1000);
  }
  netGetLocalAddressInt(s, &i, &port);
  assert(n == 4 && !memcmp(buf, "ping", 4) && l == port);
  netCloseSocket(s);
  netCloseSocket(c);
  puts("Network OK");
  return 0;
}
