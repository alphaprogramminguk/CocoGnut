#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "resultview.h"

static struct result r[5000];
static int rows[5000];
static struct resultFilter filter = { "", "", 0, -1, 0 };

static void add(int n, char *name, const char *hash, long long size)
{
  struct wireHits host = { 0 };
  struct wireHit hit = { 0 };
  host.ip = n + 1;
  hit.name = name;
  hit.size = size;
  strcpy(hit.sha1, hash);
  r[n].group = resultGroup(r, n, &host, &hit);
  r[n].ip = host.ip;
  r[n].filename = r[n].localname = name;
  strcpy(r[n].sha1, hash);
  strcpy(r[n].info, "-");
  strcpy(r[n].statusLabel, "-");
  r[n].size = size;
  assert(resultGroup(r, n + 1, &host, &hit) == -1);
}

// Compare every packet with a fresh view, including the scratch state used by
// selection, group toggles and the next packet.
static void packets(void)
{
  static struct result full[160];
  int expected[160], i, sort, group, n, count, end, j;
  for (group = 0; group <= 1; group++)
    for (sort = -4; sort <= 4; sort++)
    {
      count = 0;
      for (n = 0; n < 160; n = end)
      {
        end = n + 1 + n % 9;
        if (end > 160)
          end = 160;
        for (i = n; i < end; i++)
        {
          struct result *hit = r + i;
          memset(hit, 0, sizeof(*hit));
          hit->group = i == 7 || i == 8 ? 1 : i % 11 == 10 ? 0 : i;
          hit->expanded = i == 1;
          hit->selected = 1;
          hit->flagBusy = i % 13 == 0;
          hit->size = hit->group % 7;
          hit->ip = i * 53;
          hit->filename = hit->localname = i % 3 ? "Bee" : "Ant";
          strcpy(hit->statusLabel, i % 5 ? "-" : "Shared");
          full[i] = *hit;
        }
        count = resultAppend(r, end, &filter, group, sort, rows, n, count);
        assert(count == resultRows(full, end, &filter, group, sort, expected));
        assert(!memcmp(rows, expected, count * sizeof(*rows)));
        for (j = 0; j < end; j++)
          assert(r[j].row == full[j].row && r[j].first == full[j].first &&
                 r[j].count == full[j].count && r[j].selected == full[j].selected);
      }
    }
}

// Optional host profile: identical 10-hit packets, rebuilding or appending.
static void profile(void)
{
  int i, n, count, append, sort;
  static char names[5000][24];
  for (i = 0; i < 5000; i++)
  {
    sprintf(names[i], "File %04d", i * 193 % 5000);
    r[i].filename = r[i].localname = names[i];
    r[i].group = i % 4 ? i : 0;
  }
  for (sort = 0; sort <= 1; sort++)
    for (append = 0; append <= 1; append++)
    {
      clock_t start = clock();
      count = 0;
      for (n = 0; n < 5000; n += 10)
        count = append ? resultAppend(r, n + 10, &filter, 1, sort, rows, n, count)
                       : resultRows(r, n + 10, &filter, 1, sort, rows);
      assert(count == 3751);
      printf("%s %s: %.3f ms\n", sort ? "Name" : "Arrival", append ? "append" : "rebuild",
             1000.0 * (clock() - start) / CLOCKS_PER_SEC);
    }
}

int main(int argc, char **argv)
{
  long long size;
  int i, j;
  if (argc == 2 && !strcmp(argv[1], "--profile"))
  {
    profile();
    return 0;
  }
  assert(resultRows(NULL, 0, &filter, 1, 1, rows) == 0);
  resultNames(r, "same", "same");
  assert(r->filename && r->filename == r->localname && !strcmp(r->filename, "same"));
  free(r->filename);
  resultNames(r, "caf\xc3\xa9", "caf\xe9");
  assert(r->filename && !strcmp(r->filename, "caf\xc3\xa9"));
  assert(!strcmp(r->localname, "caf\xe9"));
  free(r->filename);
  add(0, "Zoo.mp3", "A", 50);
  add(1, "Apple", "A", 40000000000LL);
  add(2, "Bird.MP3", "A", 50);
  add(3, "Bird.MP3", "", 50);
  add(4, "Bird.MP3", "", 50);
  add(5, "Bee.mp3", "B", 50);
  assert(resultRows(r, 6, &filter, 1, 1, rows) == 5);
  assert(rows[0] == 1 && rows[4] == 0 && r[0].count == 2);
  assert(r[2].row == -1);
  r[0].expanded = 1;
  assert(resultRows(r, 6, &filter, 1, -2, rows) == 6);
  assert(rows[0] == 1 && rows[1] == 0 && rows[2] == 2);
  r[2].selected = 1;
  add(6, "Bee.mp3", "A", 50);
  assert(resultRows(r, 7, &filter, 1, 3, rows) == 7);
  assert(rows[5] == 2 && r[2].selected && rows[6] == 6);
  r[0].expanded = 0;
  assert(resultRows(r, 7, &filter, 1, 0, rows) == 5 && !r[2].selected);
  // Info sorts the labels that people see, not just the wire flags.
  strcpy(r[0].statusLabel, "Shared");
  strcpy(r[1].statusLabel, "Downloading");
  strcpy(r[3].statusLabel, "P");
  strcpy(r[4].statusLabel, "Queued B");
  strcpy(r[5].statusLabel, "Downloaded");
  assert(resultRows(r, 7, &filter, 1, 4, rows) == 5);
  assert(rows[0] == 5 && rows[1] == 1 && rows[2] == 3 && rows[3] == 4 && rows[4] == 0);
  assert(resultRows(r, 7, &filter, 1, -4, rows) == 5);
  assert(rows[0] == 0 && rows[1] == 4 && rows[2] == 3 && rows[3] == 1 && rows[4] == 5);
  strcpy(r[1].statusLabel, "-");
  assert(resultRows(r, 7, &filter, 1, 4, rows) == 5 && rows[0] == 1);
  r[0].flagBusy = r[3].flagPush = filter.available = 1;
  r[0].selected = 1;
  filter.minimum = filter.maximum = 50;
  strcpy(filter.extension, ".mp3");
  strcpy(filter.name, "b");
  assert(resultRows(r, 7, &filter, 1, 0, rows) == 3 && !r[0].selected);
  assert(rows[0] == 2 && r[2].count == 2 && rows[1] == 4 && rows[2] == 5);
  assert(resultRows(r, 7, &filter, 0, 0, rows) == 4 && r[2].count == 1);
  r[0].expanded = 1;
  for (i = 7; i < 5000; i++)
    add(i, "Bee.mp3", i % 2 ? "B" : "A", 50);
  for (j = -4; j <= 4; j++)
  {
    int n = resultRows(r, 5000, &filter, 1, j, rows);
    assert(n == 2500);
    for (i = 0; i < n; i++)
      assert(r[rows[i]].row == i);
  }
  filter = (struct resultFilter){ "", "", 0, -1, 0 };
  for (i = 0; i < 5000; i++)
    r[i].group = 0;
  assert(resultRows(r, 5000, &filter, 1, 0, rows) == 5000);
  assert(r[0].count == 5000 && r[4999].row == 4999);
  assert(resultSize("", &size, -1) && size == -1);
  assert(resultSize("9223372036854775807", &size, 0) && size == LLONG_MAX);
  assert(!resultSize("9223372036854775808", &size, 0));
  assert(!resultSize("-1", &size, 0) && !resultSize("2x", &size, 0));
  filter.available = 1;
  packets();
  puts("Search result view passed");
  return 0;
}
