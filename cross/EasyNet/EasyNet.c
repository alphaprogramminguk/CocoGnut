#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

#ifdef __riscos__
#include <kernel.h>
#define Resolver_GetHost 0x46001
#endif

#include "EasyNet.h"

/* CocoGnut itself refuses to track more than 255 sockets */
#define MAX_ENTRIES 256
/* A peer that never sends an LF must not eat all our memory */
#define MAX_LINE 65536

struct entry
{
  int   used;
  int   fd;      /* -1 until the socket exists */
  int   state;   /* ENET_CONNECTED means "ask the socket", or a failure */
  int   ip;      /* network byte order */
  int   port;
  char *host;    /* only while the name is being looked up */
  char *line;    /* start of a line that has not been handed over yet */
  int   lineLength;
};

static struct entry entries[MAX_ENTRIES];

static struct entry *findEntry(int sock)
{
  if (sock < 0 || sock >= MAX_ENTRIES || !entries[sock].used)
    return NULL;

  return &entries[sock];
}

static int newEntry(void)
{
  int i;

  for (i = 0; i < MAX_ENTRIES; i++)
  {
    if (!entries[i].used)
    {
      memset(&entries[i], 0, sizeof(entries[i]));
      entries[i].used = 1;
      entries[i].fd   = -1;
      return i;
    }
  }

  return ENET_NOMEMORY;
}

static int wouldBlock(void)
{
  return errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EALREADY;
}

static int errorToState(void)
{
  if (wouldBlock())
    return ENET_CONNECTING;

  switch (errno)
  {
    case EISCONN:       return ENET_CONNECTED;
    case EADDRINUSE:    return ENET_ADDRESSINUSE;
    case EADDRNOTAVAIL: return ENET_NOSUCHHOST;
    case ENETDOWN:      return ENET_HOSTUNREACHABLE;
    default:            return ENET_CONNECTIONREFUSED;
  }
}

static void fillAddress(struct sockaddr_in *addr, int ip, int port)
{
  memset(addr, 0, sizeof(*addr));
  addr->sin_family      = AF_INET;
  addr->sin_port        = htons((unsigned short)port);
  addr->sin_addr.s_addr = ip;
}

static int newSocket(int type)
{
  int fd, nonBlock = 1;

  fd = socket(AF_INET, type, 0);

  if (fd >= 0 && ioctl(fd, FIONBIO, &nonBlock) < 0)
  {
    close(fd);
    fd = -1;
  }

  return fd;
}

/* Called again to find out how an earlier connect() is getting on */
static int tryConnect(struct entry *e)
{
  struct sockaddr_in addr;

  fillAddress(&addr, e->ip, e->port);

  if (connect(e->fd, (struct sockaddr *)&addr, sizeof(addr)) == 0)
    return ENET_CONNECTED;

  return errorToState();
}

static void startConnect(struct entry *e)
{
  int state;

  e->fd    = newSocket(SOCK_STREAM);
  state    = e->fd < 0 ? ENET_TOOMANYSOCKETS : tryConnect(e);
  e->state = state < 0 ? state : ENET_CONNECTED;
}

int netResolve(const char *name, int *ip)
{
  struct hostent *host;

  if (name[strspn(name, "0123456789.")] == 0)
  {
    *ip = inet_addr(name);
    return 0;
  }

#ifdef __riscos__
  /* gethostbyname() would stop the whole desktop while it waits */
  _kernel_swi_regs regs;

  regs.r[0] = (int)name;

  if (_kernel_swi(Resolver_GetHost, &regs, &regs) != NULL)
    return ENET_NOSUCHHOST;

  if (regs.r[0] == EINPROGRESS)
    return ENET_LOOKINGUP;

  host = regs.r[0] == 0 ? (struct hostent *)regs.r[1] : NULL;
#else
  host = gethostbyname(name);
#endif

  if (host == NULL || host->h_addrtype != AF_INET || host->h_addr_list[0] == NULL)
    return ENET_NOSUCHHOST;

  memcpy(ip, host->h_addr_list[0], sizeof(*ip));
  return 0;
}

int netConnectToAddr(int ip, int port)
{
  int sock = newEntry();

  if (sock >= 0)
  {
    entries[sock].ip   = ip;
    entries[sock].port = port;
    startConnect(&entries[sock]);
  }

  return sock;
}

int netConnectToHost(const char *host, int port)
{
  int sock, ip;

  if (host[strspn(host, "0123456789.")] == 0)
    return netConnectToAddr(inet_addr(host), port);

  sock = newEntry();

  if (sock < 0)
    return sock;

  entries[sock].port = port;
  entries[sock].host = strdup(host);

  if (entries[sock].host == NULL)
  {
    netCloseSocket(sock);
    return ENET_NOMEMORY;
  }

  netResolve(host, &ip);  /* starts the lookup */
  return sock;
}

int netCheckConnectionState(int sock)
{
  struct entry *e = findEntry(sock);
  int state;

  if (e == NULL)
    return ENET_BADHANDLE;

  if (e->host != NULL)
  {
    state = netResolve(e->host, &e->ip);

    if (state == ENET_LOOKINGUP)
      return state;

    free(e->host);
    e->host = NULL;

    if (state < 0)
      e->state = state;
    else
      startConnect(e);
  }

  return e->state < 0 ? e->state : tryConnect(e);
}

void netCloseSocket(int sock)
{
  struct entry *e = findEntry(sock);

  if (e == NULL)
    return;

  if (e->fd >= 0)
    close(e->fd);

  free(e->host);
  free(e->line);
  e->used = 0;
}

int netListen(const char *address, int port)
{
  struct sockaddr_in addr;
  int fd, sock;

  fd = newSocket(SOCK_STREAM);

  if (fd < 0)
    return ENET_TOOMANYSOCKETS;

  fillAddress(&addr, address ? inet_addr(address) : htonl(INADDR_ANY), port);

  if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 || listen(fd, 1) < 0)
  {
    close(fd);
    return ENET_ADDRESSINUSE;
  }

  sock = newEntry();

  if (sock < 0)
    close(fd);
  else
    entries[sock].fd = fd;

  return sock;
}

int netAccept(int sock)
{
  struct entry *e = findEntry(sock);
  struct sockaddr_in addr;
  socklen_t size = sizeof(addr);
  int fd, client, nonBlock = 1;

  if (e == NULL || e->fd < 0)
    return ENET_BADHANDLE;

  fd = accept(e->fd, (struct sockaddr *)&addr, &size);

  if (fd < 0)
    return wouldBlock() ? ENET_NOCONNECTION : errorToState();

  client = ioctl(fd, FIONBIO, &nonBlock) < 0 ? ENET_TOOMANYSOCKETS : newEntry();

  if (client < 0)
  {
    close(fd);
    return client;
  }

  entries[client].fd   = fd;
  entries[client].ip   = addr.sin_addr.s_addr;
  entries[client].port = ntohs(addr.sin_port);
  return client;
}

int netSendData(int sock, const void *buffer, int length)
{
  struct entry *e = findEntry(sock);
  int sent;

  if (e == NULL || e->fd < 0)
    return ENET_NOTCONNECTED;

  sent = send(e->fd, buffer, length, 0);
  return sent >= 0 ? sent : wouldBlock() ? 0 : -1;
}

int netReadData(int sock, void *buffer, int length)
{
  struct entry *e = findEntry(sock);
  int got;

  if (e == NULL || e->fd < 0)
    return ENET_NOTCONNECTED;

  got = recv(e->fd, buffer, length, 0);
  return got >= 0 ? got : wouldBlock() ? 0 : -1;
}

int netOpenUDP(void)
{
  int fd = newSocket(SOCK_DGRAM), sock;

  if (fd < 0)
    return ENET_TOOMANYSOCKETS;

  sock = newEntry();

  if (sock < 0)
    close(fd);
  else
    entries[sock].fd = fd;

  return sock;
}

int netSendTo(int sock, int ip, int port, const void *buffer, int length)
{
  struct entry *e = findEntry(sock);
  struct sockaddr_in addr;

  if (e == NULL || e->fd < 0)
    return ENET_NOTCONNECTED;

  fillAddress(&addr, ip, port);
  return sendto(e->fd, buffer, length, 0, (struct sockaddr *)&addr, sizeof(addr));
}

int netReceiveFrom(int sock, void *buffer, int length, int *ip, int *port)
{
  struct entry *e = findEntry(sock);
  struct sockaddr_in addr;
  socklen_t size = sizeof(addr);
  int got;

  if (e == NULL || e->fd < 0)
    return ENET_NOTCONNECTED;

  got = recvfrom(e->fd, buffer, length, 0, (struct sockaddr *)&addr, &size);

  if (got < 0)
    return wouldBlock() ? 0 : -1;

  *ip   = addr.sin_addr.s_addr;
  *port = ntohs(addr.sin_port);
  return got;
}

int netReadLine(int sock, char *buffer, int size, int eol,
                int *status, int *length)
{
  struct entry *e = findEntry(sock);
  char chunk[256], *lf, *bigger;
  int got;

  *status = 0;
  *length = 0;

  if (e == NULL || e->fd < 0)
    return ENET_NOTCONNECTED;

  if (eol != ENET_EOL_LF)
    return -1;

  if (e->lineLength == 0 || e->line[e->lineLength - 1] != '\n')
  {
    /* Take nothing after the LF: binary data may follow the last header, and
       that is read with netReadData */
    got = recv(e->fd, chunk, sizeof(chunk), MSG_PEEK);

    if (got <= 0)
      return got == 0 || wouldBlock() ? 0 : -1;

    lf = memchr(chunk, '\n', got);

    if (lf != NULL)
      got = lf - chunk + 1;

    if (e->lineLength + got > MAX_LINE)
    {
      errno = EMSGSIZE;
      return -1;
    }

    bigger = realloc(e->line, e->lineLength + got);

    if (bigger == NULL)
      return ENET_NOMEMORY;

    e->line = bigger;
    got = recv(e->fd, e->line + e->lineLength, got, 0);

    if (got < 0)
      return -1;

    e->lineLength += got;

    if (lf == NULL)
      return 0;
  }

  *length = e->lineLength;

  if (e->lineLength > size)
    return 0;

  memcpy(buffer, e->line, e->lineLength - 1);
  buffer[e->lineLength - 1] = 0;
  *status = 1;

  free(e->line);
  e->line       = NULL;
  e->lineLength = 0;
  return 0;
}

int netSocketClosed(int sock)
{
  struct entry *e = findEntry(sock);
  char c;

  if (e == NULL || e->fd < 0)
    return ENET_NOTCONNECTED;

  return recv(e->fd, &c, 1, MSG_PEEK) == 0;
}

static int getAddress(int sock, int *ip, int *port, int remote)
{
  struct entry *e = findEntry(sock);
  struct sockaddr_in addr;
  socklen_t size = sizeof(addr);
  int failed;

  *ip   = 0;
  *port = 0;

  if (e == NULL || e->fd < 0)
    return ENET_NOTCONNECTED;

  failed = remote ? getpeername(e->fd, (struct sockaddr *)&addr, &size)
                  : getsockname(e->fd, (struct sockaddr *)&addr, &size);

  if (failed)
    return errorToState();

  *ip   = addr.sin_addr.s_addr;
  *port = ntohs(addr.sin_port);
  return 0;
}

int netGetLocalAddressInt(int sock, int *ip, int *port)
{
  return getAddress(sock, ip, port, 0);
}

int netGetRemoteAddressInt(int sock, int *ip, int *port)
{
  return getAddress(sock, ip, port, 1);
}

char *netDecodeState(int state)
{
  switch (state)
  {
    case ENET_LOOKINGUP:         return "Looking up host";
    case ENET_CONNECTING:        return "Connecting";
    case ENET_CONNECTED:         return "Connected";
    case ENET_NOSUCHHOST:        return "No such host";
    case ENET_TOOMANYSOCKETS:    return "Too many sockets";
    case ENET_HOSTUNREACHABLE:   return "Host unreachable";
    case ENET_CONNECTIONREFUSED: return "Connection refused";
    case ENET_ADDRESSINUSE:      return "Unable to bind to port, port in use";
    case ENET_NOCONNECTION:      return "No client connected";
    case ENET_NOTCONNECTED:      return "EasyNet handle has yet to connect";
    case ENET_BADHANDLE:         return "Bad EasyNet handle";
    case ENET_NOMEMORY:          return "EasyNet: Not enough memory to establish connection";
    default:                     return "Unknown Error";
  }
}

char *netGetError(void)
{
  return strerror(errno);
}

void netDumpSocketList(int count)
{
  int i;

  for (i = 0; i < count && i < MAX_ENTRIES; i++)
    printf("%2d: Socket %d\n", i, entries[i].used ? entries[i].fd : -1);

  printf("\n");
}
