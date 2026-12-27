// Exercise the sharing poll without a database, clock or files.
#include <assert.h>
#include <limits.h>
#include <stdlib.h>
#include "bigfile.h"

typedef unsigned int SHA1_CTX;
#include "hash-types.h"

static struct { struct { struct fileHash fileHash; } gui; } state, *ref = &state;
static unsigned int size, now, cost;
static int reads, failRead, oom, allocations, finished, icons;

static void *allocate(size_t n)
{
  assert(n == 32768 && ++allocations == 1);
  return oom ? NULL : malloc(n);
}

int bigOpen(const char *name, int mode)
{
  assert(mode == BIG_READ);
  return *name != 0;
}

int bigRead(int file, void *buf, int length, unsigned int position)
{
  int i;
  assert(file && buf && length > 0 && length <= 32768);
  assert(position <= size && (unsigned int)length <= UINT_MAX - position);
  now += cost;
  if (++reads == failRead)
    return -1;
  for (i = 0; i < length && position + i < size; i++)
    ((unsigned char *)buf)[i] = (position + i) % 251;
  return i;
}

// Verify every byte supplied to the digest, including across poll boundaries.
static void SHA1Update(SHA1_CTX *offset, unsigned char *buf, unsigned int n)
{
  unsigned int i;
  for (i = 0; i < n; i++)
    assert(buf[i] == (*offset + i) % 251);
  *offset += n;
}

static void hashFinished(int success)
{
  struct fileHash *h = &ref->gui.fileHash;
  assert(!finished && h->context == h->position);
  assert(!success || h->position == size);
  finished = success ? 1 : -1;
  h->id = -1;
  free(h->buf);
  h->buf = NULL;
}

#define TRUE 1
#define FALSE 0
#define debug(...) ((void)0)
#define Time_Monotonic() now
#define SHA1Init(ctx) (*(ctx) = 0)
#define updateStatusIconShare(on) ((void)(on), icons++)
#define malloc allocate
#include "hash-code.h"

static void start(unsigned int length)
{
  size = length;
  now = cost = 0;
  reads = failRead = allocations = finished = icons = 0;
  hashStart(1, "file");
}

int main(void)
{
  struct fileHash *h = &ref->gui.fileHash;
  int i;
  start(1048576 + 17);
  for (i = 1; i <= 4; i++) {
    now = 25 * i;
    hashPoll();
    assert(!finished && h->position == 262144u * i && icons == (i == 4));
  }
  hashPoll();
  assert(finished == 1 && icons == 2);

  start(4 * 32768);
  now = UINT_MAX - 2;
  cost = 1;
  hashPoll();
  assert(!finished && reads == 2 && icons == 1);
  hashPoll();
  assert(!finished && reads == 4 && icons == 1);
  hashPoll();
  assert(finished == 1 && reads == 5);

  start(0);
  hashPoll();
  assert(finished == 1 && reads == 1);

  start(100000);
  failRead = 2;
  hashPoll();
  assert(finished == -1 && h->position == 32768 && reads == 2);

  start(MAX_FILESIZE);
  h->context = h->position = MAX_FILESIZE - 32768;
  hashPoll();
  assert(finished == 1 && reads == 2);

  start(MAX_FILESIZE + 1);
  h->context = h->position = MAX_FILESIZE - 8;
  hashPoll();
  assert(finished == -1 && reads == 1 && h->position == MAX_FILESIZE - 8);

  oom = 1;
  start(10);
  hashPoll();
  assert(finished == -1 && !reads && allocations == 1);
  finished = 0;
  hashStart(2, "");
  hashPoll();
  assert(finished == -1 && !reads && allocations == 1);
  return 0;
}
