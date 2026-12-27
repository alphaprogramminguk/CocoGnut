/* Exercise the final verification loop, not the digest implementations. */
#include <assert.h>
#include <limits.h>
#include <string.h>
#include "ranges.h"
#include "poll-types.h"
#include "bigfile.h"

enum { FALSE, TRUE };
static struct {
  struct { struct download download[MAX_DOWNLOADS]; } gnet;
} state, *ref = &state;
static struct download *d = state.gnet.download;
static unsigned int now = UINT_MAX;
static int reads, fail, closed;
typedef unsigned int SHA1_CTX;
struct tth { unsigned int bytes; };
#define Time_Monotonic() now
#define SHA1Init(c) (*(c) = 0)
#define SHA1Update(c, b, n) (*(c) += (n))
#define SHA1Final(out, c) assert(*(c) == d->size)
#define wireSha1Text(out, text) ((void)(out), strcpy(text, "match"))
#define tthInit(t) ((t)->bytes = 0)
#define tthUpdate(t, b, n) ((t)->bytes += (n))
#define tthFinal(t, out) (assert((t)->bytes == d->size), memset(out, 0, 24))

int bigOpen(const char *path, int mode)
{
  assert(path == d->pathname && mode == BIG_READ);
  return 7;
}
int bigRead(int file, void *buf, int length, unsigned int position)
{
  unsigned int left = d->size - position;
  assert(file == 7 && buf && length == 32768 && position == d->checked);
  now += 2;
  if (++reads == fail)
    return -1;
  return left < (unsigned int)length ? (int)left : length;
}
int bigClose(int file)
{
  assert(file == 7 && !closed++);
  return 1;
}
static void downloadCloseConnection(int i, const char *why, int retry)
{
  assert(!i && !retry && !strcmp(why, fail ? "Could not read file" : "Wrong Tiger tree root"));
  if (d->file)
    bigClose(d->file);
  d->status = STATUS_STOPPED;
}
static void downloadCheckFailed(int i)
{
  assert(!i && closed);
  d->status = STATUS_STOPPED;
}
static void transferCompleted(int i)
{
  assert(!i && closed);
  d->status = STATUS_COMPLETED;
}
#include "check-code.h"

static void start(unsigned int size)
{
  memset(d, 0, sizeof(*d));
  d->status = STATUS_CHECKING;
  d->size = size;
  d->sources.root.present = 2;
  strcpy(d->sha1, "match");
  closed = reads = fail = 0;
}

int main(void)
{
  start(65536);
  assert(downloadCheckPoll() && d->progressPending && d->checked == 32768);
  assert(downloadCheckPoll() && d->checked == 65536 && !closed);
  assert(!downloadCheckPoll() && reads == 3 && d->status == STATUS_COMPLETED);
  start(32769);
  assert(downloadCheckPoll() && !downloadCheckPoll() && d->status == STATUS_COMPLETED);
  start(32769);
  fail = 2;
  assert(downloadCheckPoll() && !downloadCheckPoll() && closed && d->status == STATUS_STOPPED);
  start(17);
  strcpy(d->sha1, "wrong");
  assert(!downloadCheckPoll() && d->status == STATUS_STOPPED);
  start(17);
  d->sources.root.bytes[0] = 1;
  assert(!downloadCheckPoll() && d->status == STATUS_STOPPED);
  return 0;
}
