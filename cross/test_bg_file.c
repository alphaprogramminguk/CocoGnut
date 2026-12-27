// Host stand-ins: only Complete.Song/mp3 exists, and Complete is on another disc.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

enum { FALSE, TRUE, MAX_DOWNLOADS = 3 };
enum { STATUS_DOINGSODALL, STATUS_RESERVED, STATUS_COMPLETED };
struct download {
  char *filename_riscos, *pathname, *destination;
  char moved;
  int status;
  unsigned int size;
};
static struct {
  struct {
    struct download download[MAX_DOWNLOADS];
    struct { char *dir_complete; } settings;
    struct { char *dir_download; } config;
  } gnet;
  struct {
    struct {
      char *directory, *directory_to, *selection;
      int searching, operation, options;
    } filerAction;
  } gui;
} state, *ref = &state;

typedef struct {
  struct { int size, sender, action; } header;
  union { int words[59]; char bytes[236]; } data;
} message_block;
typedef struct { struct { message_block message; } data; } event_pollblock;
typedef int task_handle;
#define message_FILEROPENDIR 1024
#define Wimp_SendMessage(...) 0
#define Wimp_StartTask(command) NULL
#define bigSize(path, size) (*(size) = 0, 0)
#define errorReport(...) abort()
#define E(call) ((void)taskhandle)
#define filing_NOTFOUND 0
#define Filing_GetObjType(path) (!strcasecmp(path, "Complete.Song/mp3"))
static void *Filing_CanonicalisePath(const char *path, char *out, int size, int *spare)
{
  if (out)
    snprintf(out, size, "%s", path);
  else
    *spare = -(int)strlen(path);
  return NULL;
}

static int renames;
static void *move(const char *from, const char *to)
{
  assert(!strcmp(from, "Downloading.Song/mp3"));
  if (!strcmp(to, "Complete.Song-2/mp3"))
    return "Cross-disc";
  assert(!strcmp(to, "Downloading.Song-2/mp3"));
  renames++;
  return NULL;
}
#define SWI(in, out, swi, reason, from, to) move(from, to)
#define BG_FILE_TEST
#include "../!CocoGnut/c/bg_file"

int main(void)
{
  struct download *d = ref->gnet.download;
  event_pollblock event = {0};
  ref->gnet.settings.dir_complete = "Complete";
  d->status = STATUS_COMPLETED;
  d->filename_riscos = "Song/mp3";
  d->pathname = strdup("Downloading.Song/mp3");
  d[2].status = STATUS_RESERVED; // Paused before the first write
  d[2].pathname = "downloading.SONG-2/mp3";
  assert(!filerActionMove(0));
  assert(!renames && !ref->gui.filerAction.searching && !d->destination);
  assert(!strcmp(d->pathname, "Downloading.Song/mp3"));

  // Once released, the same collision can be resolved normally.
  d[2].status = STATUS_COMPLETED;
  assert(filerActionMove(0));
  assert(renames == 1 && ref->gui.filerAction.searching);
  assert(!strcmp(d->pathname, "Downloading.Song-2/mp3"));
  assert(!strcmp(d->destination, "Complete.Song-2/mp3"));
  filerActionReply(&event);
  free(d->pathname);
  free(d->destination);
  return 0;
}
