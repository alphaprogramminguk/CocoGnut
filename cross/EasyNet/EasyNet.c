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
#include <openssl/err.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>

#ifdef __riscos__
#include <kernel.h>
#define Resolver_GetHost 0x46001
#endif

#include "EasyNet.h"

/* CocoGnut itself refuses to track more than 255 sockets */
#define MAX_ENTRIES 256
/* No caller accepts a longer line, including its LF. */
#define MAX_LINE 8192
#define MAX_TLS 64
#define MAX_HANDSHAKES 16
#define MAX_WRITE 16384

struct entry
{
  int   used;
  int   fd;      /* -1 until the socket exists */
  int   state;   /* TCP state or sticky failure; zero for listener/UDP */
  int   ip;      /* network byte order */
  int   port;
  char *host;    /* only while the name is being looked up */
  char *line;    /* start of a line that has not been handed over yet */
  int   lineLength;
  SSL  *tls;
  int   ready;
  char *retry;   /* one blocked SSL_write, then any uncredited suffix */
  int   retryLength;
  int   credited;
  int   blocked;
};

static struct entry entries[MAX_ENTRIES];
static SSL_CTX *clientContext, *serverContext;
static int tlsCount, handshakes;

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
  return errno == EWOULDBLOCK || errno == EAGAIN ||
         errno == EINPROGRESS || errno == EALREADY;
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
  e->fd    = newSocket(SOCK_STREAM);
  e->state = e->fd < 0 ? ENET_TOOMANYSOCKETS : tryConnect(e);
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

/* One ephemeral identity per run, never written to disc. */
static int serverIdentity(SSL_CTX *ctx)
{
  EVP_PKEY *key = EVP_EC_gen("prime256v1");
  X509 *cert = X509_new();
  X509_NAME *name = cert ? X509_get_subject_name(cert) : NULL;
  int ok = key && name &&
    ASN1_INTEGER_set(X509_get_serialNumber(cert), 1) &&
    X509_gmtime_adj(X509_getm_notBefore(cert), -3600L) &&
    X509_gmtime_adj(X509_getm_notAfter(cert), 31536000L) &&
    X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC,
                               (const unsigned char *)"CocoGnut", -1, -1, 0) &&
    X509_set_issuer_name(cert, name) && X509_set_pubkey(cert, key) &&
    X509_sign(cert, key, EVP_sha256()) > 0 &&
    SSL_CTX_use_certificate(ctx, cert) && SSL_CTX_use_PrivateKey(ctx, key) &&
    SSL_CTX_check_private_key(ctx);

  X509_free(cert);
  EVP_PKEY_free(key);
  return ok;
}

static SSL_CTX *peerContext(int server)
{
  SSL_CTX **slot = server ? &serverContext : &clientContext;
  SSL_CTX *ctx;

  if (*slot)
    return *slot;

  ctx = SSL_CTX_new(server ? TLS_server_method() : TLS_client_method());
  if (!ctx || !SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION) ||
      !SSL_CTX_set_max_early_data(ctx, 0) ||
      (server && (!SSL_CTX_set_num_tickets(ctx, 0) || !serverIdentity(ctx))))
  {
    SSL_CTX_free(ctx);
    return NULL;
  }

  SSL_CTX_set_verify(ctx, SSL_VERIFY_NONE, NULL);
  SSL_CTX_set_session_cache_mode(ctx, SSL_SESS_CACHE_OFF);
  SSL_CTX_set_options(ctx, SSL_OP_NO_RENEGOTIATION | SSL_OP_NO_TICKET);
  SSL_CTX_clear_mode(ctx, SSL_MODE_AUTO_RETRY);
  SSL_CTX_set_mode(ctx, SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER | SSL_MODE_RELEASE_BUFFERS);
  *slot = ctx;
  return ctx;
}

int netStartTLS(int sock, int server)
{
  struct entry *e = findEntry(sock);
  SSL_CTX *ctx;

  if (!e)
    return ENET_BADHANDLE;
  if (e->state < 0)
    return e->state;
  if (!e->state || e->tls || e->lineLength)
    return e->state = ENET_TLSFAILED;
  if (tlsCount >= MAX_TLS || handshakes >= MAX_HANDSHAKES)
    return e->state = ENET_TOOMANYSOCKETS;

  ERR_clear_error();
  if (RAND_status() != 1 || !(ctx = peerContext(server)) ||
      !(e->tls = SSL_new(ctx)))
    return e->state = ENET_TLSFAILED;

  tlsCount++;
  handshakes++;
  if (!SSL_set_fd(e->tls, e->fd))
    return e->state = ENET_TLSFAILED;
  if (server)
    SSL_set_accept_state(e->tls);
  else
    SSL_set_connect_state(e->tls);
  return 0;
}

int netEncrypted(int sock)
{
  struct entry *e = findEntry(sock);
  return e && e->state == ENET_CONNECTED && e->ready;
}

int netDetectTLS(int sock)
{
  struct entry *e = findEntry(sock);
  unsigned char c;
  int got;

  if (!e || e->state != ENET_CONNECTED || e->tls || e->lineLength)
    return ENET_NOTCONNECTED;
  got = recv(e->fd, &c, 1, MSG_PEEK);
  if (got == 1)
    return c == 0x16;
  return got < 0 && wouldBlock() ? 2 : ENET_NOTCONNECTED;
}

static int tlsResult(struct entry *e, int result)
{
  int error;

  if (result > 0)
    return result;
  error = SSL_get_error(e->tls, result);
  if (error != SSL_ERROR_SYSCALL)
    errno = 0; /* Not a socket error, so netGetError has none to give */
  if (error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE)
    return 0;
  return e->state = error == SSL_ERROR_ZERO_RETURN ? ENET_NOTCONNECTED : ENET_TLSFAILED;
}

int netCheckConnectionState(int sock)
{
  struct entry *e = findEntry(sock);
  int state;

  if (e == NULL)
    return ENET_BADHANDLE;

  if (e->state < 0)
    return e->state;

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

  if (e->state == ENET_CONNECTING)
    e->state = tryConnect(e);
  if (e->state != ENET_CONNECTED || !e->tls || e->ready)
    return e->state ? e->state : ENET_NOTCONNECTED;

  ERR_clear_error();
  state = tlsResult(e, SSL_do_handshake(e->tls));
  if (state <= 0)
    return state ? state : ENET_CONNECTING;
  e->ready = 1;
  handshakes--;
  return ENET_CONNECTED;
}

void netCloseSocket(int sock)
{
  struct entry *e = findEntry(sock);

  if (e == NULL)
    return;

  if (e->tls)
  {
    if (!e->ready)
      handshakes--;
    else if (!e->blocked && (e->state == ENET_CONNECTED ||
                             e->state == ENET_NOTCONNECTED))
    {
      ERR_clear_error();
      SSL_shutdown(e->tls); /* best effort, never wait for the peer */
    }
    SSL_free(e->tls);
    tlsCount--;
    free(e->retry);
  }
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
  entries[client].state = ENET_CONNECTED;
  entries[client].ip   = addr.sin_addr.s_addr;
  entries[client].port = ntohs(addr.sin_port);
  return client;
}

int netSendData(int sock, const void *buffer, int length)
{
  struct entry *e = findEntry(sock);
  int sent;

  if (!e || e->state <= 0 || length < 0)
    return ENET_NOTCONNECTED;
  if (e->state == ENET_CONNECTING)
    return 0;

  if (!e->tls)
  {
    sent = send(e->fd, buffer, length, 0);
    return sent >= 0 ? sent : wouldBlock() ? 0 : -1;
  }
  if (!length || !e->ready)
    return 0;

  if (!e->retry)
  {
    if (length > MAX_WRITE)
      length = MAX_WRITE;
    ERR_clear_error();
    sent = tlsResult(e, SSL_write(e->tls, buffer, length));
    if (sent)
      return sent;

    /* OpenSSL needs the same bytes and length on every retry. The caller
       may append packets, move the queue or have a smaller bandwidth grant. */
    e->retry = malloc(length);
    if (!e->retry)
      return e->state = ENET_NOMEMORY;
    memcpy(e->retry, buffer, length);
    e->retryLength = length;
    e->credited = 0;
    e->blocked = 1;
    return 0;
  }

  if (length > e->retryLength - e->credited)
    length = e->retryLength - e->credited;
  if (memcmp(buffer, e->retry + e->credited, length))
    return e->state = ENET_TLSFAILED;
  if (e->blocked)
  {
    ERR_clear_error();
    sent = tlsResult(e, SSL_write(e->tls, e->retry, e->retryLength));
    if (sent <= 0)
      return sent;
    e->blocked = 0;
  }
  e->credited += length;
  if (e->credited == e->retryLength)
  {
    free(e->retry);
    e->retry = NULL;
  }
  return length;
}

static int readStream(struct entry *e, void *buffer, int length, int peek)
{
  int got;

  if (!e || e->state <= 0 || length < 0)
    return ENET_NOTCONNECTED;
  if (e->state == ENET_CONNECTING)
    return 0;

  if (e->tls)
  {
    /* After SSL_write WANT_WRITE only the exact write may drive I/O. */
    if (!length || !e->ready || e->blocked)
      return 0;
    ERR_clear_error();
    got = peek ? SSL_peek(e->tls, buffer, length) : SSL_read(e->tls, buffer, length);
    return tlsResult(e, got);
  }
  got = recv(e->fd, buffer, length, peek ? MSG_PEEK : 0);
  return got >= 0 ? got : wouldBlock() ? 0 : -1;
}

int netReadData(int sock, void *buffer, int length)
{
  return readStream(findEntry(sock), buffer, length, 0);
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

  if (e == NULL || e->fd < 0 || e->state)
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

  if (e == NULL || e->fd < 0 || e->state)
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

  if (!e || e->state <= 0)
    return ENET_NOTCONNECTED;

  if (eol != ENET_EOL_LF)
    return -1;

  if (e->lineLength == 0 || e->line[e->lineLength - 1] != '\n')
  {
    /* Take nothing after the LF: binary data may follow the last header, and
       that is read with netReadData */
    got = readStream(e, chunk, sizeof(chunk), 1);

    if (got <= 0)
      return got;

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
    got = readStream(e, e->line + e->lineLength, got, 0);

    if (got <= 0)
      return got;

    e->lineLength += got;

    if (e->line[e->lineLength - 1] != '\n')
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

  if (e->state < 0)
    return 1;
  if (e->lineLength && e->line[e->lineLength - 1] == '\n')
    return 0;
  if (e->tls)
    return !SSL_pending(e->tls) && readStream(e, &c, 1, 1) < 0;

  if (recv(e->fd, &c, 1, MSG_PEEK))
    return 0;
  errno = 0;
  return 1;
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
    case ENET_TLSFAILED:         return "TLS failed";
    case ENET_NOTCONNECTED:      return "EasyNet handle has yet to connect";
    case ENET_BADHANDLE:         return "Bad EasyNet handle";
    case ENET_NOMEMORY:          return "EasyNet: Not enough memory to establish connection";
    default:                     return "Unknown Error";
  }
}

char *netGetError(void)
{
  return errno ? strerror(errno) : "by the other end";
}

void netDumpSocketList(int count)
{
  int i;

  for (i = 0; i < count && i < MAX_ENTRIES; i++)
    printf("%2d: Socket %d\n", i, entries[i].used ? entries[i].fd : -1);

  printf("\n");
}
