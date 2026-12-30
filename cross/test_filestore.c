// Scan shared directories against a fake OS_GBPB, counting directory reads.
#pragma GCC diagnostic ignored "-Wunused-parameter" // In the fakes
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct { int errnum; char errmess[252]; } os_error;
typedef struct
{
  int loadaddr, execaddr, length, attrib, objtype, SIN;
  char date[5], name[256];
} filing_fulldirentry;
typedef int sqlite_vm;
typedef enum { filing_FILE = 1, filing_DIRECTORY = 2 } filing_objtype;
enum { FALSE, TRUE };
enum { SQLITE_OK = 0, SQLITE_ROW = 100, SQLITE_DONE = 101 };

struct dir { char *location; };
struct file
{
  int num;
  char *filename_lower, *filename, sha1[33];
  struct dir *dir;
  unsigned int size;
};
struct filestore
{
  struct file *array;
  int entries, arraysize;
  unsigned int shared_kbytes;
};
#define FILESTORE_DIR_DEFAULT 32
static struct
{
  struct
  {
    struct filestore filestore;
    struct { struct dir dir_shared[FILESTORE_DIR_DEFAULT]; } config;
    struct
    {
      struct dir dir_shared[FILESTORE_DIR_DEFAULT];
      int dirs;
      char *dir_download;
    } settings;
  } gnet;
  struct { struct { int id; } fileHash; } gui;
} state, *ref = &state;

#define ENABLE_DATABASE
#define debug(...) ((void)0)
#define E(a) assert((a) == NULL)
#define splashText(...) ((void)0)
#define errorReport(...) (reports++)
#define errorReportFatal(...) (assert(full), reports++)

// Root, Root.Dir and Root.Dir.Dir each have FILES files, and all but the last
// have the next directory in the middle
#define LEVELS 3
#define FILES 100
#define TOTAL (LEVELS * FILES)

static int calls, inserted, empty, oom, fail, lie, stall, noPath, full, errors, reports;
static char seen[TOTAL];

static void *allocate(size_t n)
{
  // Paths are the only small allocations made by the scan itself
  if ((oom && n == 2048) || (noPath && n < 64))
    return NULL;
  return malloc(n);
}

static void leaf(int level, int i, char *name)
{
  // Every length of padding, and one name of the longest length (255)
  if (level < LEVELS - 1 && i == FILES / 2)
    strcpy(name, "Dir");
  else
  {
    int n = sprintf(name, "%c%d", 'r' + level, i > FILES / 2 &&
                    level < LEVELS - 1 ? i - 1 : i);
    int pad = i == 7 ? 255 - n : i % 4;
    memset(name + n, '_', pad);
    name[n + pad] = 0;
  }
}

static os_error *Filing_ReadFullDirEntry(const char *dir,
    filing_fulldirentry *buf, int *number, int *offset, int size, char *match)
{
  static os_error broken;
  int level = (strlen(dir) - 4) / 4;
  int total = level < LEVELS - 1 ? FILES + 1 : FILES;
  int used = 0, n = 0, wanted = *number;
  char name[256], *out = (char *)buf;

  assert(!strcmp(match, "*") && *offset >= 0 && wanted > 0);
  calls++;
  if (calls == fail)
    return &broken; // Leaves the counts alone, as the real one may
  if (stall)
  {
    *number = 0; // And the offset stays where it is
    return NULL;
  }
  // RISC OS may return nothing without having reached the end. The offset
  // is its own business: here 1000 marks that it has done so
  if (empty && *offset < 1000)
  {
    *number = 0;
    *offset += 1000;
    return NULL;
  }
  *offset %= 1000;
  while (n < wanted && *offset < total)
  {
    size_t length;
    filing_fulldirentry e = {0};
    leaf(level, *offset, name);
    length = (offsetof(filing_fulldirentry, name) + strlen(name) + 4) & ~3u;
    if (used + length > (size_t)size)
      break;
    e.objtype = strcmp(name, "Dir") ? filing_FILE : filing_DIRECTORY;
    e.length = 2048;
    memcpy(out + used, &e, offsetof(filing_fulldirentry, name));
    strcpy(out + used + offsetof(filing_fulldirentry, name), name);
    used += length;
    n++;
    ++*offset;
  }
  assert(n || *offset >= total);
  *number = n;
  if (lie == 2 && calls == 1)
  {
    // A name too long for its field, though it ends inside the buffer
    memset(out, 0, size);
    memset(out + offsetof(filing_fulldirentry, name), 'r', 300);
    *number = 1;
  }
  if (lie == 1 && calls == 1)
  {
    // More entries than there are, and no end to the last name
    memset(out + used, 'x', size - used);
    *number = 1000;
  }
  if (*offset >= total)
    *offset = -1;
  return NULL;
}

static void swiError(os_error *e) { assert(e); errors++; }

static int filestoreInsertFile(filing_fulldirentry *entry, int dirnum, int *num)
{
  int level = entry->name[0] - 'r', i = atoi(entry->name + 1);
  char name[256];
  assert(dirnum == 1 && level >= 0 && level < LEVELS && i >= 0 && i < FILES);
  leaf(level, level < LEVELS - 1 && i >= FILES / 2 ? i + 1 : i, name);
  assert(!strcmp(name, entry->name));
  i += level * FILES;
  assert(!seen[i]);
  seen[i] = 1;
  *num = ++inserted;
  return SQLITE_OK;
}

static int databaseEscape(char *s, char **out) { *out = strdup(s); return 0; }
static int databaseQueryReportPrintf(char *sql, sqlite_vm **vm, ...)
{
  return SQLITE_OK;
}
static int databaseStep(sqlite_vm *vm, int *cols, const char ***data,
                        const char ***names)
{
  static const char *row[] = {"1", "x", "1", "1", "*"};
  *data = row;
  return SQLITE_ROW;
}
static char *place; // Where the database says a file is
static struct dir *filestoreDirInfo(int index)
{
  struct dir *dir = calloc(1, sizeof(*dir));
  dir->location = strdup(place);
  return dir;
}
static void filestoreFreeFile(struct file *file)
{
  free(file->filename);
  free(file->filename_lower);
  free(file->dir->location);
  free(file->dir);
  free(file);
}
static void copyText(char *to, size_t size, const char *from) { snprintf(to, size, "%s", from); }
static int databaseFinaliseReport(sqlite_vm *vm) { return SQLITE_OK; }
static int databaseLastInsertRowID(void) { return 1; }
static int vectorExtend(void *p, int size, int *entries, int *array)
{
  assert(full);
  return 0;
}
static char *filestoreFoldName(char *name) { return strdup(name); }

// Sharing a folder dropped on us
static int answer, asked, saveFails, saved, told;
static const char *event_taskname = "CocoGnut";
static char *fullPath(const char *name)
{
  if (!strcmp(name, "<Gone>"))
    return NULL;
  return strdup(strcmp(name, "<Obey>.^.Complete") ? name : "SCSI::D.$.App.Complete");
}
static os_error *Filing_ReadCatalogue(char *name, filing_objtype *type, void *a, void *b,
                                      void *c, void *d, void *e)
{
  *type = strstr(name, "File") ? filing_FILE : filing_DIRECTORY;
  return NULL;
}
static int Wimp_ReportErrorR(os_error *e, int flags, const char *name)
{
  assert(strlen(e->errmess) < sizeof(e->errmess) - 1 && strchr(e->errmess, '?'));
  asked++;
  return answer;
}
static int optionsShare(const char *path) { return saveFails ? 0 : ++saved; }
static int unsaved;
static int optionsUnshare(const char *path) { return !unsaved; }
static int databaseQueryReportAndFinalise(char *sql) { return SQLITE_OK; }
static void hashStop(void) { ref->gui.fileHash.id = -1; }
static void searchStatusChanged(void) {}
static void sharesRefresh(void) {}
static void setupQRP(void) { told++; }
static void queryQueueShared(void) { assert(told); told++; }
static void hashScanAndStart(void) { told++; }
static void updateStatusIconShare(int on) { told++; }
static void layoutShared(void) { told++; }
#define Hourglass_On() ((void)0)
#define Hourglass_Off() ((void)0)

#define malloc allocate
#include "filestore-code.h"
#undef malloc

static int scan(void)
{
  static struct file files[TOTAL];
  int i;

  for (i = 0; i < ref->gnet.filestore.entries; i++)
    free(files[i].filename_lower);
  ref->gnet.filestore = (struct filestore){files, 0, full ? full : TOTAL, 0};
  calls = inserted = errors = reports = 0;
  memset(seen, 0, sizeof(seen));
  filestoreScanDir("Root");
  return calls;
}

int main(void)
{
  int batched, single;

  batched = scan();
  assert(inserted == TOTAL && ref->gnet.filestore.entries == TOTAL);
  assert(ref->gnet.filestore.shared_kbytes == 2u * TOTAL && !reports);

  empty = 1;
  scan();
  assert(inserted == TOTAL && !reports);
  empty = 0;

  oom = 1;
  single = scan();
  assert(inserted == TOTAL && !reports);
  oom = 0;

  // A failed read ends that directory only, and does not loop
  fail = 1;
  assert(scan() == 1 && errors == 1 && !inserted);
  fail = 3; // Inside Root.Dir or below
  scan();
  assert(errors == 1 && inserted >= FILES / 2 && inserted < TOTAL);
  fail = 0;

  // So does a record that runs off the end of the buffer, or a name that
  // overflows its field
  lie = 1;
  scan();
  assert(reports == 1 && inserted < TOTAL);
  lie = 2;
  assert(scan() == 1 && reports == 1 && !inserted);
  lie = 0;

  // No entries and no progress must not loop
  stall = 1;
  assert(scan() == 1 && reports == 1 && !inserted);
  stall = 0;

  // With no memory for the subdirectory's name, the rest is still read
  noPath = 1;
  scan();
  assert(reports == 1 && inserted == FILES);
  noPath = 0;

  // The file list cannot grow, inside a subdirectory. The leak check sees
  // that the buffers are freed
  full = FILES / 2 + 10;
  scan();
  assert(reports >= 2 && inserted == full);
  full = 0;

  printf("filestore: %d files in %d directories, %d directory reads "
         "(%d one at a time)\n", TOTAL, LEVELS, batched, single);
  assert(batched * 10 < single);

  // Never the unfinished downloads, nor anything twice, however it is named
  {
    static const char *refused[] = {"<Gone>", "SCSI::D.$.File",
      "SCSI::D.$.App.Downloading", "scsi::d.$.app", "SCSI::D.$.App.Downloading.X",
      "SCSI::D.$.App.complete.Music"};
    char name[256];
    int i;
    ref->gnet.settings.dir_download = "SCSI::D.$.App.Downloading";
    ref->gnet.settings.dir_shared[0].location = "<Obey>.^.Complete";
    ref->gnet.settings.dirs = 1;
    ref->gui.fileHash.id = -1;
    answer = 1;
    reports = 0;
    for (i = 0; i < 6; i++)
      filestoreShare(refused[i]);
    memset(name, 'x', 212);
    name[212] = 0;
    filestoreShare(name);
    assert(reports == 7 && !asked && !saved && ref->gnet.settings.dirs == 1);
    // A longer name that starts the same is another folder. Cancel shares nothing
    answer = 2;
    filestoreShare("SCSI::D.$.App.Complete2");
    name[211] = 0;
    filestoreShare(name);
    assert(asked == 2 && !saved && !told && reports == 7);
    answer = saveFails = 1;
    filestoreShare("SCSI::D.$.App.Complete2");
    assert(asked == 3 && !told && reports == 8 && ref->gnet.settings.dirs == 1);
    saveFails = 0;
    scan();
    while (ref->gnet.filestore.entries)
      free(ref->gnet.filestore.array[--ref->gnet.filestore.entries].filename_lower);
    inserted = 0;
    memset(seen, 0, sizeof(seen));
    filestoreShare("Root");
    assert(saved == 1 && told == 5 && ref->gnet.settings.dirs == 2);
    assert(inserted == TOTAL && ref->gnet.filestore.entries == TOTAL);
    assert(!strcmp(ref->gnet.settings.dir_shared[1].location, "Root"));
    filestoreShare("Root");
    assert(saved == 1 && ref->gnet.settings.dirs == 2);
    // Looking again finds the same files once, even in the middle of a hash
    ref->gnet.settings.dirs = 2;
    ref->gnet.settings.dir_shared[0] = ref->gnet.settings.dir_shared[1];
    ref->gnet.config.dir_shared[0] = ref->gnet.config.dir_shared[1];
    ref->gnet.settings.dirs = 1;
    ref->gui.fileHash.id = 5;
    memset(seen, 0, sizeof(seen));
    told = 0;
    filestoreRescan();
    assert(told == 5 && ref->gnet.filestore.entries == TOTAL);
    assert(ref->gnet.filestore.shared_kbytes == 2u * TOTAL);
    // Stopping changes nothing if Choices cannot be saved. Copies go too
    unsaved = 1;
    reports = 0;
    filestoreUnshare(0);
    assert(reports == 1 && ref->gnet.settings.dirs == 1 && ref->gnet.filestore.entries == TOTAL);
    unsaved = 0;
    ref->gnet.settings.dirs = 3;
    for (i = 1; i < 3; i++)
    {
      ref->gnet.settings.dir_shared[i].location = strdup(i == 1 ? "Root.Dir.Dir" : "root");
      ref->gnet.config.dir_shared[i].location = strdup(i == 1 ? "Root.Dir.Dir" : "root");
    }
    memset(seen, 0, sizeof(seen));
    reports = 0;
    filestoreUnshare(0);
    assert(ref->gnet.settings.dirs == 1 && ref->gnet.filestore.entries == FILES);
    assert(reports == 1); // It says that Root.Dir.Dir is still shared
    // A row left behind by a failed write is not served
    {
      static char *where[] = {"Root.Dir.Dir", "root.dir.dir.X", "Root.Dir", "Root.Dir.Dir2"};
      for (i = 0; i < 4; i++)
      {
        struct file *file;
        place = where[i];
        file = filestoreFileInfo(1);
        assert(!file == (i > 1));
        if (file)
          filestoreFreeFile(file);
      }
    }
    filestoreUnshare(0);
    assert(reports == 1);
    assert(!ref->gnet.settings.dirs && !ref->gnet.filestore.entries && !ref->gnet.filestore.shared_kbytes);
    ref->gnet.settings.dirs = FILESTORE_DIR_DEFAULT;
    filestoreShare("SCSI::D.$.Other");
    assert(saved == 1 && asked == 4);
  }

  fail = -1;
  scan();
  while (ref->gnet.filestore.entries)
    free(ref->gnet.filestore.array[--ref->gnet.filestore.entries].filename_lower);
  return 0;
}
