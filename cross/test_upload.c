/* Real upload, transfer and timeout functions, with a stalled peer. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ranges.h"
#include "options.h"
#include "poll-types.h"
#include "connection_lib.h"
#include "bigfile.h"

enum { FALSE, TRUE, GNET_GWEBCACHE, GNET_OUTGOING, TIMEOUT_GWEB_CONNECT,
       TIMEOUT_CONNECT, TIMEOUT_BINARY, TIMEOUT_PINGSENT };
#define VERSION "test"
struct options options;
static struct {
  struct {
    struct download download[1];
    struct upload upload[1];
    struct gnet { int status, binary, type, timeout, timeout_ping; } array[1];
    struct { int ul_max; } settings;
    int ul_trying, uploads, ul_stopped, serventid;
  } gnet;
  struct { int viewing; } win;
} state, *ref = &state;
static struct dir { char *location; } dir = { "dir" };
static struct file {
  char *filename, *sha1;
  unsigned int size;
  struct dir *dir;
} file = { "name", "", 6, &dir };
static unsigned int now = 0x7fffff00u;
static int sockets, files, reads, lines, limit, used;
static char output[1024];
static unsigned int Time_Monotonic(void) { return now; }
#define debug(...) ((void)0)
#define debugRaw(...) ((void)0)
#define transferProgress(...) ((void)0)
#define updateStatusIcons(...) ((void)0)
#define statsFinished(type) ((void)0)
#define setTransferStatusText(n, text, type) assert(*(text))
#define processHeader(...) abort()
#define errorReport(...) abort()
#define clearUpload(...) abort()
#define removeTry(...) abort()
#define closeConnection(...) abort()
#define sendPing(...) abort()
#define GUIlistRemoveRow(...) abort()
#define checkWindowHeight(...) abort()
#define streamFree(...) abort()
#define downloadDecodeBinary(...) abort()
#define transferPartLost(...) (abort(), 0)
#define downloadNextPart(...) (abort(), 0)
#define HTTPError(...) abort()
#define charsetToUTF8(name) strdup(name)
#define convertFilenameROS(name, dest, mode) strcpy(dest, name)
#define transferLost(n, type) uploadCloseConnection(n, "Lost")
void uploadCloseConnection(int num, char *reason);
void uploadPoll(int num);
void uploadFillBuffer(int num);
int transferSendData(int num, char *buf, int length, int type, char ignoreFull);
static void transferCloseConnection(int num, char *reason, int retry, int type)
{
  (void)retry;
  assert(!num && type == ICON_UPLOADS);
  uploadCloseConnection(num, reason);
}
#include "upload-code.h"

void stringToHexString(const void *id, char *text)
{
  assert(id == &ref->gnet.serventid);
  strcpy(text, "0123456789ABCDEF0123456789ABCDEF");
}
int convertFilenameURI(char *name, char *out, int encode, int write)
{
  assert(encode);
  if (write) strcpy(out, name);
  return strlen(name);
}
int bigOpen(const char *path, int mode)
{
  assert(!strcmp(path, "dir.name") && mode == BIG_READ && !files);
  return ++files;
}
int bigClose(int handle) { assert(handle == 1 && files == 1); files--; return 1; }
int bigTruncate(int file, unsigned int pos) { (void)file; (void)pos; abort(); }
int bigWrite(int file, const void *buf, int len, unsigned int pos)
{ (void)file; (void)buf; (void)len; (void)pos; abort(); }
int socketConnectToAddr(int ip, int port) { (void)ip; (void)port; abort(); }
int socketCheckState(int socket) { (void)socket; abort(); }
int bigRead(int handle, void *buf, int len, unsigned int pos)
{
  assert(handle == 1 && files && pos == 1 && len == 4);
  memcpy(buf, "DATA", len);
  return len;
}
void closeSocket(int s) { assert(s == 7 && sockets == 1); sockets--; }
int socketClosed(int s) { assert(s == 7); return 0; }
int socketReadData(int s, void *buf, int len)
{
  assert(s == 7 && buf && len > 0);
  reads++;
  return 0;
}
int socketReadLine(int s, void *buf, int cap, char eol, int *status, int *len)
{
  assert(s == 7 && buf && cap && eol);
  *status = *len = 0;
  lines++;
  return 0;
}
int socketSendData(int s, void *buf, int len)
{
  assert(s == 7 && sockets && len > 0);
  if (limit < 0) return -1;
  if (len > limit) len = limit;
  assert(used + len < (int)sizeof(output));
  memcpy(output + used, buf, len);
  used += len;
  output[used] = 0;
  return len;
}

static struct upload *start(void)
{
  struct upload *u = ref->gnet.upload;
  assert(!sockets && !files && !ref->gnet.uploads && !ref->gnet.ul_trying);
  memset(&state, 0, sizeof(state));
  used = lines = reads = limit = 0;
  sockets = ref->gnet.settings.ul_max = ref->gnet.ul_trying = 1;
  u->socket = 7;
  u->file = &file;
  u->filenum = 3;
  u->buf = malloc(UPLOAD_BUFFER);
  assert(u->buf);
  u->rangeFrom = 1;
  u->rangeTo = 5;
  u->binary = BINARY_INIT;
  u->status = STATUS_RESERVED;
  timeoutReset(ICON_UPLOADS, 0);
  u->status = STATUS_CONNECTING;
  return u;
}
static void connected(struct upload *u)
{
  u->status = STATUS_CONNECTED;
  timeoutReset(ICON_UPLOADS, 0);
}
static void drain(struct upload *u, const char *expected)
{
  int i, deadline = u->timeout;
  const int grants[] = { 0, 3, 0, 1024 };
  used = lines = reads = 0;
  for (i = 0; i < 4; i++) {
    limit = grants[i];
    now++;
    transferConnectionPoll(0, ICON_UPLOADS);
    assert(!lines && !reads && !u->currPos && !u->meter.bytes);
    assert(u->timeout == deadline && u->control == (i < 3));
    assert(!strncmp(output, expected, used));
  }
  assert(!strcmp(output, expected));
}
int main(void)
{
  struct upload *u = start();
  now += TIMEOUT_TRANS_CONNECT - 1;
  timeoutCheck(ICON_UPLOADS, 0);
  assert(sockets && u->status == STATUS_CONNECTING);
  now++;
  timeoutCheck(ICON_UPLOADS, 0);
  assert(!sockets && !u->buf && u->status == STATUS_DYING && ref->gnet.ul_stopped == 1);

  u = start();
  connected(u);
  uploadConnectedSocket(0);
  drain(u, "GIV 3:0123456789ABCDEF0123456789ABCDEF/name\n\n");
  transferConnectionPoll(0, ICON_UPLOADS);
  assert(lines == 1);
  uploadHeadersReceived(0);
  drain(u, "HTTP/1.0 206 Partial Content\r\nServer: CocoGnut test\r\n"
           "Content-Type: application/octet-stream\r\nContent-Length: 4\r\n"
           "Content-Range: bytes 1-4/6\r\nConnection: close\r\n\r\n");
  used = 0;
  limit = 2;
  transferConnectionPoll(0, ICON_UPLOADS);
  assert(u->currPos == 2 && u->meter.bytes == 2 && !strcmp(output, "DA"));
  transferConnectionPoll(0, ICON_UPLOADS);
  assert(!strcmp(output, "DATA") && u->meter.bytes == 4 && !files && !sockets);

  u = start();
  connected(u);
  uploadHeadersReceived(0);
  now += TIMEOUT_HEADERS;
  limit = 1;
  transferConnectionPoll(0, ICON_UPLOADS);
  timeoutCheck(ICON_UPLOADS, 0);
  assert(!files && !sockets && !u->currPos && !ref->gnet.uploads);

  u = start();
  connected(u);
  uploadConnectedSocket(0);
  limit = -1;
  transferConnectionPoll(0, ICON_UPLOADS);
  assert(!sockets && !u->buf && !ref->gnet.ul_trying);
  puts("Upload deadlines and short writes passed");
  return 0;
}
