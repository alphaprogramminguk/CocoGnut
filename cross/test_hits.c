/* Exercise the real icon reuse decisions with a controlled result ordering. */
#include <assert.h>
#include <string.h>
enum { TRUE = 1, FALSE = 0, ICON_SEARCH = 4 };
struct result { int count; };
struct search { int windowpos, arraysize; struct result *array; };
static struct {
  struct { int selectedsearch, searchicons; struct search search[1]; } gnet;
  struct { int search; } win;
} state, *ref = &state;
static struct { int height; } box = {448};
static int firstRow, rowCount, rows[128], insertAbove, redraws, creates;
static struct result *icons[128];
static int searchRowCount(void) { return rowCount; }
static int searchRow(int i) { return rows[i]; }
static void rebuild(int firstNew)
{
  assert(firstNew == rowCount);
  if (insertAbove)
    memmove(rows + 1, rows, rowCount * sizeof(*rows));
  rows[insertAbove ? 0 : rowCount] = firstNew;
  rowCount++;
}
static void deleteSearchIcons(void) { ref->gnet.searchicons = 0; }
static void createSearchLine(struct result *r, int i) { icons[i] = r; creates++; }
static int updateSearchIcons(void);
static void redrawSearch(int num)
{
  assert(!num);
  redraws++;
  deleteSearchIcons();
  assert(updateSearchIcons());
}
static void checkWindowHeight(int win, int h) { assert(!win && h == rowCount * 40); }
#define Window_ForceRedraw(...) ((void)0)
#include "hits-code.h"

int main(void)
{
  struct result initial[64] = {{0}}, moved[128] = {{0}};
  struct search *s = ref->gnet.search;
  int i, before;
  s->array = initial;
  s->arraysize = 64;
  for (i = 0; i < 63; i++)
    rebuild(i);
  s->windowpos = -800;
  assert(updateSearchIcons() && icons[20] == initial + 20);
  before = creates;
  refreshHits(s, 63, 64);
  assert(!redraws && creates == before);
  s->array = moved;
  s->arraysize = 128;
  refreshHits(s, 64, 64);
  assert(redraws == 1 && icons[20] == moved + 20);
  insertAbove = 1;
  refreshHits(s, 65, 128);
  assert(redraws == 2 && icons[20] == moved + 19);
  return 0;
}
