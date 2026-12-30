#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include "options.h"

static void writeFile(const char *path, const char *text)
{
  FILE *f = fopen(path, "wb");
  assert(f && fputs(text, f) >= 0 && !fclose(f));
}

static void checkFile(const char *path, const char *text)
{
  FILE *f = fopen(path, "rb");
  char data[2048];
  assert(f && fread(data, 1, sizeof(data), f) == strlen(text));
  assert(!memcmp(text, data, strlen(text)) && !fclose(f));
}

static void load(void)
{
  FILE *f = fopen(CHOICES_FILE, "rb");
  assert(f && optionsLoad(f) && !fclose(f));
}

static int indexOf(int *field)
{
  int i;
  for (i = 0; i < OPTION_COUNT; i++)
    if (fields[i].value == field)
      return i;
  abort();
}

int main(void)
{
  char dir[] = "/tmp/opencode-choices-XXXXXX";
  const char *old = "Version=122\r\nMaxUploadsSingleHost=2\r\nMaxUploads=1\r\n"
                    "MaxDownloads=32\r\nMaxSingleHost=1\r\n";
  const char *edited = "Version=122\r\nMaxUploadsSingleHost=2\r\nMaxUploads=1\r\n"
                       "| MaxUploads=9\r\nDirUpload=A\r\nDirUpload=B\r\n"
                       "MaxDownloads=24\r\nMaxSingleHost=1\r\nUnrelated=edit";
  const char *saved = "Version=122\r\nMaxUploadsSingleHost=2\r\nMaxUploads=4\r\n"
                      "| MaxUploads=9\r\nDirUpload=A\r\nDirUpload=B\r\n"
                      "MaxDownloads=24\r\nMaxSingleHost=1\r\nUnrelated=edit\r\n"
                      "DownloadTimeout=120\r\nUseTigerTrees=0\r\nFindMoreSources=1\r\n";
  int values[OPTION_COUNT], i;
  assert(mkdtemp(dir) && chdir(dir) == 0);
  writeFile(CHOICES_FILE, old);
  load();
  assert(options.uploads == 1 && options.uploadSingle == 2 && options.sources == 3);
  assert(options.tls == 1 && optionNumber(indexOf(&options.tls), "2") == 2);
  assert(optionNumber(indexOf(&options.tls), "3") == -1);
  assert(options.tiger && options.timeout == 60 && !options.downloadSpeed &&
         !options.uploadSpeed && !options.autoClear && options.group &&
         !options.hideUnavailable && options.rememberSearches &&
         options.rememberWindow && options.sprites && options.progress && !options.discovery);
  for (i = 0; i < OPTION_COUNT; i++)
  {
    values[i] = *fields[i].value;
    assert(optionNumber(i, "") == -1 && optionNumber(i, "1a") == -1);
    assert(optionNumber(i, "99999999999999999999999") == -1);
  }
  writeFile(CHOICES_FILE, edited);
  values[indexOf(&options.uploads)] = 4;
  values[indexOf(&options.tiger)] = 0;
  values[indexOf(&options.discovery)] = 1;
  values[indexOf(&options.timeout)] = 4;
  assert(!optionsSave(values));
  checkFile(CHOICES_FILE, edited);
  values[indexOf(&options.timeout)] = 120;
  values[indexOf(&options.downloads)] = 16;
  assert(!optionsSave(values)); // Concurrent text edit to the same limit.
  values[indexOf(&options.downloads)] = 32;
  writeFile(CHOICES_OLD, "recovery");
  assert(!optionsSave(values));
  checkFile(CHOICES_OLD, "recovery");
  assert(!remove(CHOICES_OLD));
  writeFile(CHOICES_NEW, "pending");
  assert(!optionsSave(values));
  checkFile(CHOICES_NEW, "pending");
  assert(!remove(CHOICES_NEW));
  assert(!mkdir(CHOICES_NEW, 0700));
  assert(!optionsSave(values));
  assert(!rmdir(CHOICES_NEW));
  assert(!optionsCommit()); // No staged replacement: restore the original.
  checkFile(CHOICES_FILE, edited);
  assert(options.tiger && options.timeout == 60 && options.uploads == 1);
  assert(optionsSave(values));
  assert(options.discovery);
  checkFile(CHOICES_FILE, saved);
  assert(!options.tiger && options.timeout == 120 && options.uploads == 4);
  load();
  assert(!options.tiger && options.downloads == 24 && options.uploads == 4);
  // Sharing a folder keeps the rest of the file and its line endings.
  writeFile(CHOICES_FILE, "DirUpload=A\r\n|DirUpload=B\r\nLast=1");
  assert(optionsShare("SCSI::Disc.$.B") && optionsShare("scsi::disc.$.b"));
  checkFile(CHOICES_FILE, "DirUpload=A\r\n|DirUpload=B\r\nLast=1\r\nDirUpload=SCSI::Disc.$.B\r\n");
  writeFile(CHOICES_NEW, "pending");
  assert(!optionsShare("SCSI::Disc.$.C") && !optionsUnshare("A"));
  checkFile(CHOICES_NEW, "pending");
  assert(!remove(CHOICES_NEW));
  // Only its own lines go, wherever they are, and comments stay.
  assert(optionsUnshare("scsi::disc.$.B"));
  checkFile(CHOICES_FILE, "DirUpload=A\r\n|DirUpload=B\r\nLast=1\r\n");
  assert(optionsUnshare("B") && optionsUnshare("DirUpload"));
  checkFile(CHOICES_FILE, "DirUpload=A\r\n|DirUpload=B\r\nLast=1\r\n");
  writeFile(CHOICES_FILE, "DirUpload=A\nDirUpload=AB\nDirUpload=a");
  assert(optionsUnshare("A"));
  checkFile(CHOICES_FILE, "DirUpload=AB\n");

  writeFile(CHOICES_FILE, "MaxDownloads=0\nMaxUploads=0\nMaxSingleHost=0\n"
            "MaxSourcesPerDownload=9\nUseTigerTrees=invalid\nDownloadTimeout=3601\n"
            "MaxDownloadSpeed=1048576\nMaxUploadSpeed=-1\nShowProgressBars=0");
  load();
  assert(options.downloads == 64 && !options.uploads && options.single == 1 &&
         options.sources == 3 && options.tiger && options.timeout == 60 &&
         options.downloadSpeed == 1048576 && !options.uploadSpeed && !options.progress);
  assert(!remove(CHOICES_FILE) && !chdir("/") && !rmdir(dir));
  puts("Choices tests passed");
  return 0;
}
