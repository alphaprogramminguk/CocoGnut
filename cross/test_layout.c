#include <assert.h>
#include <limits.h>
#define LAYOUT_TEST
#include "../!CocoGnut/c/layout"

static void checkWidths(void)
{
  int i, j;
  columns();
  for (i = 0; i < 3; i++)
  {
    assert(edges[i][0] == 0 && edges[i][4] == layoutWidth() - MARGIN);
    for (j = 0; j < 4; j++)
      assert(edges[i][j+1] - edges[i][j] >= minimum[j]);
  }
}

int main(void)
{
  struct geometry original = box;
  FILE *file;
  int i, j, width;
  fit(1920, 1280);
  checkWidths();
  assert(edges[1][1] > 536 && edges[2][1] > 356);
  assert(layoutSearchRows() > 16);
  moveEdge(1, 1, 620);
  checkWidths();
  assert(edges[1][1] == 620);
  file = tmpfile();
  assert(file && fwrite(&box, sizeof box, 1, file) == 1);
  rewind(file);
  box = original;
  restore(file);
  fclose(file);
  checkWidths();
  assert(edges[1][1] == 620);

  box.x = INT_MIN;
  box.top = box.width = INT_MAX;
  box.height = INT_MIN;
  fit(1280, 512);
  assert(box.x >= 0 && box.x + layoutWidth() <= 1280);
  assert(box.top <= 512 - 48 && box.top >= layoutHeight());
  assert(queueHeight(0) >= 120 && layoutHeight()-180-queueHeight(1) >= 120);
  assert(layoutSearchRows() == 8);
  for (box.height = 448; box.height <= LIMIT; box.height++)
  {
    int bottom = logoBottom();
    if (box.height < 1052)
      assert(bottom == 0);
    else
      assert(bottom >= 72 - box.height && bottom + LOGO_HEIGHT <= -288);
  }
  original.right[1][0] = INT_MAX;
  file = tmpfile();
  assert(file && fwrite(&original, sizeof original, 1, file) == 1);
  rewind(file);
  restore(file);
  assert(box.right[1][0] != INT_MAX);
  restore(file); /* Truncated file also leaves the current layout alone. */
  fclose(file);
  for (width = 960; width <= LIMIT; width += 2)
  {
    box.width = width;
    checkWidths();
    for (i = 0; i < 3; i++)
      for (j = 1; j <= 3; j++)
      {
        moveEdge(i, j, INT_MAX);
        checkWidths();
        moveEdge(i, j, INT_MIN);
        checkWidths();
      }
  }
  return 0;
}
