/* Host self-check: gcc -Wall test.c EasyNet.c -lssl -lcrypto && ./a.out */
#include <assert.h>
#include <signal.h>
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

/* Fill the kernel send queue, then change the address and size on retries.
   Check the entire stream, including the record credited in small pieces. */
static void backpressure(int c, int s)
{
  static unsigned char stream[65536 + 30000], moved[20000], buf[30000];
  int sent = 0, got = 0, i, n, end, offer;

  for (i = 0; i < (int)sizeof(stream); i++)
    stream[i] = (i * 73) ^ ((i % 65536) >> 13);
  do
  {
    assert(sent < 64 * 1024 * 1024);
    n = netSendData(c, stream + sent % 65536, 16384);
    assert(n >= 0);
    sent += n;
  } while (n);

  end = sent + 40000;
  assert(!netSocketClosed(c));
  for (i = 0; got < end || sent < end; i++)
  {
    assert(i < 20000);
    if (sent < end)
    {
      offer = end - sent;
      if (offer > 20000) offer = 20000;
      if (sent == end - 40000) offer = 97;
      memcpy(moved, stream + sent % 65536, offer);
      n = netSendData(c, moved, offer);
      assert(n >= 0 && n <= offer);
      sent += n;
    }
    n = netReadData(s, buf, sizeof(buf));
    assert(n >= 0 && got + n <= end && !memcmp(buf, stream + got % 65536, n));
    got += n;
    if (!n) usleep(1000);
  }
}

static void tls(int l, int ip, int port, int upgrade)
{
  int c, s, i, n, a, b;
  char buf[32];

  c = netConnectToAddr(ip, port);
  assert(c >= 0 && !netEncrypted(c));
  if (!upgrade)
  {
    assert(netStartTLS(c, 0) == 0);
    assert(netSendData(c, "bad", 3) == 0);
  }
  for (i = 0; (s = netAccept(l)) == ENET_NOCONNECTION; i++)
  {
    assert(i < 1000);
    usleep(1000);
  }
  assert(s >= 0 && !netEncrypted(s) && netDetectTLS(s) == 2);
  if (upgrade)
  {
    assert(netCheckConnectionState(c) == ENET_CONNECTED);
    assert(netSendData(c, "UP\n", 3) == 3);
    assert(netStartTLS(c, 0) == 0);
    assert(netCheckConnectionState(c) == ENET_CONNECTING);
    assert(netDetectTLS(s) == 0);
    assert(line(s, buf, sizeof(buf), &n) && !strcmp(buf, "UP"));
  }
  assert(!netEncrypted(c) && netCheckConnectionState(c) == ENET_CONNECTING);
  assert(netSendData(c, "bad", 3) == 0);
  for (i = 0; netDetectTLS(s) == 2; i++)
  {
    assert(i < 1000);
    usleep(1000);
  }
  assert(netDetectTLS(s) == 1 && netStartTLS(s, 1) == 0);
  assert(!netEncrypted(s) && netDetectTLS(s) < 0);
  for (i = 0; ; i++)
  {
    a = netCheckConnectionState(s);
    b = netCheckConnectionState(c);
    assert((a == ENET_CONNECTING || a == ENET_CONNECTED) &&
           (b == ENET_CONNECTING || b == ENET_CONNECTED));
    assert(netEncrypted(s) == (a == ENET_CONNECTED));
    assert(netEncrypted(c) == (b == ENET_CONNECTED));
    if (netEncrypted(s) && netEncrypted(c)) break;
    assert(i < 1000);
    usleep(1000);
  }

  assert(netSendData(c, "ab", 2) == 2);
  assert(netSendData(c, "c\r", 2) == 2);
  assert(netSendData(c, "\n\n\0\377x", 5) == 5);
  assert(!line(s, buf, 2, &n) && n == 5);
  assert(!netSocketClosed(s));
  assert(line(s, buf, n, &n) && !strcmp(buf, "abc\r"));
  assert(line(s, buf, sizeof(buf), &n) && n == 1);
  assert(!netSocketClosed(s) && netReadData(s, buf, sizeof(buf)) == 3);
  assert(!memcmp(buf, "\0\377x", 3) && !netReadData(s, buf, sizeof(buf)));
  if (!upgrade) backpressure(c, s);
  assert(netSendData(s, "end\n", 4) == 4);
  netCloseSocket(s);
  assert(!netSocketClosed(c) && line(c, buf, sizeof(buf), &n) && !strcmp(buf, "end"));
  for (i = 0; !netSocketClosed(c); i++)
  {
    assert(i < 1000);
    usleep(1000);
  }
  assert(!netEncrypted(c) && netSendData(c, "bad", 3) < 0);
  netCloseSocket(c);
}

static void tlsFailure(int l, int ip, int port)
{
  int c = netConnectToAddr(ip, port), s, i, state;
  char buf[8];

  assert(netCheckConnectionState(c) == ENET_CONNECTED);
  s = netAccept(l);
  assert(s >= 0 && netStartTLS(s, 1) == 0);
  assert(netSendData(c, "not TLS\n", 8) == 8);
  for (i = 0; (state = netCheckConnectionState(s)) == ENET_CONNECTING; i++)
  {
    assert(i < 1000);
    usleep(1000);
  }
  assert(state < 0 && netCheckConnectionState(s) == state && !netEncrypted(s));
  assert(netReadData(s, buf, sizeof(buf)) < 0 && netSendData(s, "bad", 3) < 0);
  assert(netSendTo(s, ip, port, "bad", 3) < 0 && netSocketClosed(s));
  netCloseSocket(c);
  netCloseSocket(s);
}

static void tlsLimit(int l, int ip, int port)
{
  int c[17], s[17], i;

  for (i = 0; i < 17; i++)
  {
    c[i] = netConnectToAddr(ip, port);
    assert(netCheckConnectionState(c[i]) == ENET_CONNECTED);
    s[i] = netAccept(l);
    assert(s[i] >= 0);
    assert(netStartTLS(s[i], 1) == (i < 16 ? 0 : ENET_TOOMANYSOCKETS));
  }
  assert(netSendData(s[16], "bad", 3) < 0);
  for (i = 0; i < 17; i++)
  {
    netCloseSocket(c[i]);
    netCloseSocket(s[i]);
  }
}

int main(void)
{
  static char big[8193], buf[1024];
  int l, c, s, ip, port, n, i;

  signal(SIGPIPE, SIG_IGN);
  l = netListen("127.0.0.1", 0);
  assert(l >= 0 && netAccept(l) == ENET_NOCONNECTION);
  assert(netGetLocalAddressInt(l, &ip, &port) == 0 && port > 0);
  assert(netListen("127.0.0.1", port) == ENET_ADDRESSINUSE);
  tlsLimit(l, ip, port);
  tlsFailure(l, ip, port);
  tls(l, ip, port, 0);
  tls(l, ip, port, 1);
  puts("Peer TLS OK");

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

  /* The largest accepted line leaves the following binary byte untouched. */
  memset(big, 'x', sizeof(big));
  big[8191] = '\n';
  assert(netSendData(c, big, sizeof(big)) == sizeof(big));
  assert(line(s, big, 8192, &n) == 1 && n == 8192 && strlen(big) == 8191);
  assert(netReadData(s, buf, sizeof(buf)) == 1 && buf[0] == 'x');

  /* One byte over the limit, even with a terminating LF. */
  memset(big, 'x', sizeof(big));
  big[8192] = '\n';
  assert(netSendData(c, big, sizeof(big)) == sizeof(big));
  for (i = 0; i < 1000 && !netReadLine(s, buf, 1024, ENET_EOL_LF, &n, &n); i++)
    usleep(100);
  assert(i < 1000);

  /* Peer closing, a refused connection, bad names and handles */
  while (netReadData(s, big, sizeof(big)) > 0);
  netCloseSocket(c);
  usleep(10000);
  assert(netSocketClosed(s) == 1);
  netCloseSocket(s);
  assert(netCheckConnectionState(c) == ENET_BADHANDLE && netSendData(999, "", 1) < 0);
  netCloseSocket(l);
  c = netConnectToAddr(ip, port);
  for (i = 0; (n = netCheckConnectionState(c)) == ENET_CONNECTING && i < 1000; i++)
    usleep(1000);
  assert(n < 0);
  netCloseSocket(c);
  c = netConnectToHost("no-such-host.invalid", 1);
  assert(netCheckConnectionState(c) == ENET_NOSUCHHOST);
  netCloseSocket(c);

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
