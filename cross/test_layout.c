#include <assert.h>
#include <limits.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* Just enough of DeskLib and CocoGnut to record what the layout asks for. */
#define LAYOUT_TEST
#define ENABLE_FILESTORE
#define TRUE 1
#define FALSE 0
typedef int BOOL, window_handle, os_error;
typedef struct { int x, y; } wimp_point;
typedef struct { wimp_point min, max; } wimp_rect;
typedef struct {
  window_handle window;
  wimp_rect screenrect;
  wimp_point scroll;
  window_handle behind;
} window_openblock;
typedef struct {
  window_openblock openblock;
  struct { struct { unsigned open:1, istoggling:1; } data; } flags;
} window_state;
typedef struct {
  wimp_point pos;
  struct { struct { unsigned menu:1, select:1, adjust:1, dragselect:1, dragadjust:1; } data; } button;
  window_handle window;
  int icon;
} mouse_block;
typedef struct { union { mouse_block mouse; wimp_rect screenrect; } data; } event_pollblock;
typedef struct { window_handle window; int type; wimp_rect screenrect, parent; } drag_block;
typedef struct {
  int window;
  struct {
    union { unsigned value; struct { unsigned buttontype; } data; } flags;
    union { struct { const char *name; unsigned int *spritearea; int nameisname; } indirectsprite; } data;
  } icondata;
} icon_createblock;
enum { icon_SPRITE = 2, icon_INDIRECTED = 256, iconbtype_CLICK = 3 };
enum { GRIP = 48, SHARING, SHARES, DLG_LABEL, DLG_BUTTON };
enum { drag_RESIZEWINDOW = 2, drag_FIXEDBOX, pane2_FIXED = 1, pane2_MAINTOP = 2, pane2_PANETOP = 4,
       LEGACY = 0, SWI_Wimp_ResizeIcon };
enum { ICON_GNUTELLANET = 1, ICON_UPLOADS, ICON_DOWNLOADS, ICON_SEARCH, ICON_MONITOR,
       ICON_STATISTICS, ICON_STATUS, ICON_GNET_MAX_WRITE, ICON_GNET_ULTRA_WRITE = 11,
       ICON_GNET_MIN_WRITE = 14, ICON_GNET_MIN_LABEL = 17, ICON_GNET_MAX_LABEL,
       ICON_GNET_ULTRA_LABEL, ICON_GNET_LABEL, ICON_SEARCH_CURLABEL, ICON_SEARCH_CURTEXT,
       ICON_SEARCH_MENU, ICON_SEARCH_NEWLABEL, ICON_SEARCH_NEWWRITE, ICON_MONITOR_ENABLED,
       ICON_MONITOR_NUMLABEL, ICON_MONITOR_NUMWRITE };
enum { MAIN = 1, SEARCHTITLE, SEARCHPANE, UPTITLE, UPPANE, WINDOWS };
static struct { int rememberWindow; } options;
static struct reference {
  struct {
    int main, viewing, gnet, gnet_title, search, search_title, smon, stats, upload,
        upload_title, download, download_title, downqueue,
        downqueue_title;
    unsigned int *templateSprites;
  } win;
  struct {
    int current, searchicons;
    struct { int status; } array[1], upload[1];
    struct { int status, queued; } download[1];
    struct { int dirs; } settings;
    struct { int entries; } filestore;
  } gnet;
  struct { int entries; } monitor;
} state, *ref = &state;
static struct { int x, y; } screen_size = {1920, 1280};
static struct { int screen_mode; } screen_mode;
enum { keycode_PAGEDOWN = 414, keycode_PAGEUP, keycode_CTRL_CURSORDOWN = 430, keycode_CTRL_CURSORUP };
static int statsLayout(int width) { (void)width; return 1172; }
static window_state wimp;
static int gripBox[4], opens, extents, resizes, redraws[WINDOWS], deepest, scrolls, searchRows;
static char headings[WINDOWS][32];
#define E(x) (void)(x)

static int SWI(int in, int out, int swi, ...)
{
  va_list args;
  int win, icon, i;
  (void)in; (void)out; (void)swi;
  va_start(args, swi);
  win = va_arg(args, int);
  icon = va_arg(args, int);
  if (win == MAIN && icon == GRIP)
    for (i = 0; i < 4; i++)
      gripBox[i] = va_arg(args, int);
  va_end(args);
  resizes++;
  return 0;
}
static void Screen_CacheModeInfo(void) {}
static void swiError(os_error *error) { (void)error; abort(); }
static void errorReportFatal(int n, const char *text) { (void)n; (void)text; abort(); }
static os_error *Wimp_GetWindowState(int win, window_state *out)
{
  assert(win == MAIN);
  *out = wimp;
  return NULL;
}
static os_error *Wimp_OpenWindow(window_openblock *open)
{
  opens++;
  /* Raising the main window by itself would cover its panes. */
  if (wimp.flags.data.open)
    assert(open->behind == wimp.openblock.behind);
  wimp.openblock = *open;
  wimp.flags.data.open = 1;
  return NULL;
}
static drag_block dragged;
static os_error *Wimp_DragBox(drag_block *drag) { dragged = *drag; return NULL; }
static os_error *Wimp_CreateIcon(icon_createblock *create, int *icon)
{
  assert(create->window == MAIN && !strcmp(create->icondata.data.indirectsprite.name, "resize"));
  *icon = GRIP;
  return NULL;
}
static const char *sharingLine;
static int dialogIcon(int win, int x, int top, int width, char *text, int size, int kind)
{
  (void)x; (void)top; (void)width;
  if (kind == DLG_BUTTON)
    return SHARES;
  assert(win == MAIN && size == 80 && kind == DLG_LABEL);
  sharingLine = text;
  return SHARING;
}
static void Icon_ForceRedraw(int win, int icon) { assert(win == MAIN && icon == SHARING); }
static int Pane2_AddPane(int win, int pane, wimp_point *offset, wimp_point *size, int flags)
{
  (void)win; (void)pane; (void)offset; (void)size; (void)flags;
  return 1;
}
static void Pane2_SetVars(int win, int pane, wimp_point *offset, wimp_point *size)
{
  (void)win; (void)pane; (void)offset; (void)size;
}
static void Pane2_DeletePane(int win, int pane) { (void)win; (void)pane; }
static void Pane2_OpenWindow(int win, window_openblock *open)
{
  assert(win == MAIN);
  wimp.openblock = *open;
}
static void Window_ForceRedraw(int win, int x0, int y0, int x1, int y1)
{
  assert(x0 < x1 && y0 < y1);
  redraws[win]++;
  if (y0 < deepest)
    deepest = y0;
}
static void Window_SetExtent(int win, int x0, int y0, int x1, int y1)
{
  (void)win; (void)x0; (void)y0; (void)x1; (void)y1;
  extents++;
}
static void Icon_GetText(int win, int icon, char *text) { assert(!icon); strcpy(text, headings[win]); }
static void Icon_SetText(int win, int icon, const char *text) { assert(!icon); strcpy(headings[win], text); }
static void hideMainIcon(int icon) { (void)icon; }
static int clientMode(void) { return LEGACY; }
static int getFirstSearch(void) { return 0; }
static int getMaxRows(int type) { (void)type; return 0; }
static int getListWindow(int type) { (void)type; return 0; }
static int guiIcon(int i, int type) { (void)type; return i; }
static int guiPosition(int i, int type) { (void)type; return i; }
static void listRepositionIcon(int win, int icon, int x0, int x1, int row)
{
  assert(win == SEARCHPANE && x0 < x1 && icon/4 == row);
  resizes++;
}
static void searchScrolledWindow(void) { scrolls++; }
void layoutExtent(window_handle win, int height);
void layoutRedraw(window_handle win);
#include "../!CocoGnut/c/layout"

static void checkWidths(void)
{
  int i, j;
  columns();
  for (i = 0; i < 3; i++)
  {
    assert(edges[i][0] == 0 && edges[i][4] == layoutWidth() - MARGIN);
    for (j = 0; j < 4; j++)
      assert(edges[i][j+1] - edges[i][j] >= minimum[i][j]);
  }
}

static int visible(int scroll, int rows)
{
  int first = 0, count = 0, top = -scroll / 40, end;
  assert(layoutSearchRows(scroll, rows, &first, &count) == (rows > 0));
  end = (box.height - 188 - scroll + 39) / 40;
  if (end > rows)
    end = rows;
  assert(first >= 0 && first <= top && first >= top - OVERSCAN);
  assert(first + count >= end && first + count <= end + OVERSCAN && first + count <= rows);
  /* The same view, and one a row either side, reuse the icons. */
  assert(!layoutSearchRows(scroll, rows, &first, &count));
  if (top)
    assert(!layoutSearchRows(scroll + 40, rows, &first, &count));
  if (end < rows)
    assert(!layoutSearchRows(scroll - 40, rows, &first, &count));
  return end - top;
}

static void request(int x, int top, int width, int height, int behind)
{
  window_openblock open = {MAIN, {{0, 0}, {0, 0}}, {0, 0}, 0};
  open.screenrect.min.x = x;
  open.screenrect.min.y = top - height;
  open.screenrect.max.x = x + width;
  open.screenrect.max.y = top;
  open.behind = behind;
  opens = extents = resizes = deepest = scrolls = 0;
  memset(redraws, 0, sizeof redraws);
  layoutOpen(&open);
  assert(wimp.openblock.behind == behind);
}

static void checkOpen(void)
{
  ref->win.main = MAIN;
  ref->win.search_title = SEARCHTITLE;
  ref->win.search = SEARCHPANE;
  ref->win.upload_title = UPTITLE;
  ref->win.upload = UPPANE;
  ref->win.viewing = ICON_SEARCH;
  ref->gnet.searchicons = 20;
  layoutOpen(NULL);

  /* The corner grip starts the Wimp's own resize drag, and only the grip. */
  {
    event_pollblock click;
    memset(&click, 0, sizeof click);
    click.data.mouse.window = MAIN;
    click.data.mouse.icon = GRIP;
    click.data.mouse.button.data.select = 1;
    assert(layoutClick(&click) && dragged.window == MAIN && dragged.type == drag_RESIZEWINDOW);
    dragged.type = 0;
    click.data.mouse.icon = ICON_STATUS;
    assert(!layoutClick(&click) && !dragged.type);
  }
  searchRows = 5000;
  layoutExtent(SEARCHPANE, searchRows * 40);

  /* Moves and stacking changes leave everything but the position alone. */
  request(100, 1200, box.width, box.height, 77);
  assert(box.x == 100 && box.top == 1200);
  assert(!opens && !extents && !resizes && !scrolls && !redraws[MAIN] && !redraws[SEARCHPANE]);

  /* The Wimp redraws what a change of height exposes in the list. */
  request(100, 1200, box.width, box.height - 200, -1);
  assert(opens == 1 && scrolls == 1 && !extents);
  assert(redraws[MAIN] == 1 && !redraws[SEARCHPANE] && !redraws[SEARCHTITLE]);

  /* A change of width moves the columns, down to the very last row. */
  request(100, 1200, 1300, box.height, -1);
  assert(redraws[SEARCHPANE] == 1 && redraws[SEARCHTITLE] == 1 && scrolls == 1);
  assert(deepest == -searchRows * 40);

  /* The grip follows the corner, clear of the status strip. */
  assert(gripBox[0] == 1300-44 && gripBox[2] == 1300);
  assert(gripBox[1] == -box.height && gripBox[3] == 44-box.height);

  /* Clearing the list redraws it all before the extent shrinks. */
  deepest = 0;
  layoutRedraw(SEARCHPANE);
  assert(deepest == -searchRows * 40);

  layoutRemove();
  ref->win.viewing = ICON_UPLOADS;
  layoutOpen(NULL);
  request(100, 1200, 1600, 800, -1);
  assert(!strcmp(headings[UPTITLE], "Uploads: Filename"));
  assert(!strncmp(sharingLine, "Sharing nothing", 15));
  ref->gnet.settings.dirs = 1;
  ref->gnet.filestore.entries = 3;
  layoutShared();
  assert(!strcmp(sharingLine, "Sharing 3 files from 1 folder"));
  ref->gnet.filestore.entries = 2;
  moveEdge(2, 1, 240);
  request(100, 1200, 960, 448, -1);
  assert(box.width == NARROWEST);
  assert(!strcmp(headings[UPTITLE], "Uploads"));
  assert(!strcmp(sharingLine, "Sharing 2 files from 1 folder"));
  layoutRemove();
}

int main(void)
{
  struct geometry original = box, initial = box;
  FILE *file;
  int i, j, width;
  fit(1920, 1280);
  checkWidths();
  assert(edges[1][1] > 536 && edges[2][1] > 356);
  assert(visible(0, 5000) > 16);
  /* A wider window shows more of the vendor, not more space after the host. */
  i = edges[0][1];
  j = edges[0][3] - edges[0][2];
  box.width += 400;
  checkWidths();
  assert(edges[0][1] == i && edges[0][3] - edges[0][2] == j + 400);
  box.width -= 400;
  checkWidths();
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
  assert(queueHeight() >= 120 && layoutHeight()-180-queueHeight() >= 120);
  assert(visible(0, 5000) == 7 && visible(-20, 5000) == 7);
  assert(visible(-40000, 5000) == 7 && visible(-199740, 5000) == 7);
  assert(visible(0, 0) == 0 && visible(0, 3) == 3);
  for (box.height = 448; box.height <= LIMIT; box.height++)
  {
    int bottom = logoBottom();
    if (box.height < 1052)
      assert(bottom == 0);
    else
      assert(bottom >= 72 - box.height && bottom + LOGO_HEIGHT <= -288);
  }
  /* Columns saved by a version with narrower minimums are widened. */
  original.right[1][1] = 120;
  file = tmpfile();
  assert(file && fwrite(&original, sizeof original, 1, file) == 1);
  rewind(file);
  restore(file);
  fclose(file);
  assert(box.right[1][1] == minimum[1][2]);
  original.right[1][0] = INT_MAX;
  file = tmpfile();
  assert(file && fwrite(&original, sizeof original, 1, file) == 1);
  rewind(file);
  restore(file);
  assert(box.right[1][0] != INT_MAX);
  restore(file); /* Truncated file also leaves the current layout alone. */
  fclose(file);
  for (width = NARROWEST; width <= LIMIT; width += 2)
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
  box = initial;
  checkOpen();
  return 0;
}
