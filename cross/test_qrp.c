/* Build a real QRP patch and decode the packets sent to two peers. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zlib:zlib.h"
#include "charset.h"
#include "wire.h"
#include "qrp-types.h"

#define ENABLE_QRP
#define SQLITE_OK 0
#define SQLITE_NOMEM 7
#define SQLITE_TOOBIG 18
#define SQLITE_ROW 100
#define SQLITE_DONE 101
typedef int sqlite_vm;
static struct { struct { struct qrp qrp; struct { int setup; } settings; } gnet; } state, *ref = &state;
static int row, packets, warnings, fatals, compressions, large;
static enum { OK, TABLE_OOM, QUERY_ERROR, STEP_ERROR, FINAL_ERROR, PATCH_OOM,
              SHORT_BUFFER, BROKEN_ZLIB, SHRINK_OOM } failure;

static int databaseQueryReport(const char *sql, sqlite_vm **vm)
{
  assert(!strcmp(sql, "SELECT filename FROM file"));
  row = 0;
  *vm = &row;
  return failure == QUERY_ERROR ? 1 : SQLITE_OK;
}

static int databaseStep(sqlite_vm *vm, int *cols, const char ***values,
                        const char ***names)
{
  static const char *name = "0 1 120 469 120";
  static char token[16];
  assert(vm == &row && !names);
  if (failure == STEP_ERROR)
    return 1;
  *cols = 1;
  *values = &name;
  if (large)
  {
    if (row == 5000)
      return SQLITE_DONE;
    sprintf(token, "%08x", ++row * 2654435761u);
    name = token;
    return SQLITE_ROW;
  }
  return row++ ? SQLITE_DONE : SQLITE_ROW;
}

static int databaseFinaliseReport(sqlite_vm *vm)
{
  assert(vm == &row);
  return failure == FINAL_ERROR ? 1 : SQLITE_OK;
}

static int testCompress(Bytef *dst, uLongf *size, const Bytef *src, uLong len)
{
  compressions++;
  if (failure == BROKEN_ZLIB)
    return Z_MEM_ERROR;
  if (failure == SHORT_BUFFER && *size < len)
    return Z_BUF_ERROR;
  return compress(dst, size, src, len);
}

static struct gnet_id header(void)
{
  struct gnet_id id = {{0}};
  return id;
}

static void sendMessage(int num, struct wireWriter *w)
{
  static const unsigned char reset[] = {0, 0, 64, 0, 0, 2};
  static const unsigned char patch[] = {1, 1, 1, 1, 4};
  unsigned char expected[8192] = {0}, decoded[8192];
  uLongf size = sizeof(decoded);
  unsigned char *data = w->data + WIRE_HEADER;
  int length = wireFinish(w) - WIRE_HEADER;

  assert(w->data[16] == DESCRIPTOR_QRP);
  if (large)
  {
    const struct qrp *q = &ref->gnet.qrp;
    int parts = (q->zlibsize + 4095) / 4096;
    int part = packets % (parts + 1);
    assert(parts > 1 && num == packets / (parts + 1));
    packets++;
    if (!part)
      assert(length == 6 && data[0] == 0 && data[5] == 2);
    else
    {
      int offset = (part - 1) * 4096;
      assert(length == 5 + (part == parts ? q->zlibsize - offset : 4096));
      assert(data[0] == 1 && data[1] == part && data[2] == parts);
      assert(data[3] == 1 && data[4] == 4);
      assert(!memcmp(data + 5, q->zlib + offset, length - 5));
    }
    return;
  }
  assert(num == packets / 2);
  if (packets++ % 2 == 0)
  {
    assert(length == (int)sizeof(reset) && !memcmp(data, reset, sizeof(reset)));
    return;
  }

  assert(length > 5 && !memcmp(data, patch, sizeof(patch)));
  assert(uncompress(decoded, &size, data + 5, length - 5) == Z_OK);
  expected[13644 / 2] = 0xf0; /* 0 */
  expected[2323 / 2] = 0x0f;  /* 1 */
  expected[15900 / 2] = 0xff; /* 120 and 469 */
  assert(size == sizeof(expected) && !memcmp(decoded, expected, size));
}

#define debug(...) ((void)0)
#define splashText(s) ((void)0)
#define errorReport(...) (++warnings)
#define errorReportFatal(...) (++fatals)
#define calloc(n,s) (failure == TABLE_OOM ? NULL : calloc(n,s))
#define malloc(n) (failure == PATCH_OOM ? NULL : malloc(n))
#define realloc(p,n) (failure == SHRINK_OOM ? NULL : realloc(p,n))
#define compress testCompress
#include "qrp-code.h"

int main(void)
{
  struct qrp *q = &ref->gnet.qrp;
  char *saved;

  for (failure = OK; failure <= SHRINK_OOM; failure++)
  {
    packets = warnings = fatals = compressions = 0;
    setupQRP();
    assert(!q->table);
    saved = q->zlib;
    sendQRPTable(0);
    sendQRPTable(1);
    assert(saved == q->zlib);
    if (failure == OK || failure == SHORT_BUFFER || failure == SHRINK_OOM)
    {
      assert(!warnings && !fatals && packets == 4 && q->hits == 4);
      assert(compressions == (failure == SHORT_BUFFER ? 2 : 1));
    }
    else
    {
      assert(!packets && !saved && !q->zlibsize);
      assert(fatals == (failure <= FINAL_ERROR) && warnings == !fatals);
    }
  }
  /* Once running, a failure must not end the program. */
  ref->gnet.settings.setup = 1;
  fatals = warnings = 0;
  failure = TABLE_OOM;
  setupQRP();
  assert(!fatals && warnings == 1 && !q->zlib);
  large = 1;
  failure = OK;
  packets = compressions = 0;
  setupQRP();
  assert(q->bits > QRP_MINBITS && q->hits <= q->threshold && !q->table);
  sendQRPTable(0);
  sendQRPTable(1);
  assert(packets == 2 * (1 + (q->zlibsize + 4095) / 4096) && compressions == 1);
  free(q->zlib);
  puts("QRP patch tests passed");
  return 0;
}
