/* Deterministic Wimp polls, including centisecond wrap and repeated polls. */
#include <assert.h>
#include <stdio.h>
#include "bandwidth.h"

int main(void)
{
  unsigned int now = 0xfffffed8u; // Exact second just before wrap
  struct meter files[64] = {{0}}, peers[8] = {{0}};
  struct shares split = {0};
  unsigned long long before;
  int i, j, k, grant, n;

  bandwidthPoll(now, 0, 0);
  assert(bandwidthGrant(BW_DOWN, 65536) == 65536);
  bandwidthSet(1, 2);
  assert(bandwidthLimit(BW_DOWN) == 1 && bandwidthLimit(BW_UP) == 2);
  for (i = 0; i < 500; i++) {
    bandwidthPoll(++now, 64, 1);
    assert(bandwidthWait(1) == 1 && !bandwidthWait(0));
    for (j = 0; j < 64; j++) {
      grant = bandwidthGrant(BW_DOWN, 65536);
      assert(grant == 0 || grant == 1);
      if (!j) {
        bandwidthSplit(&split, grant, 8);
        for (k = 0; k < 8; k++) {
          n = bandwidthNext(&split);
          if (n)
            bandwidthUsed(BW_DOWN, &files[j], &peers[k], n);
        }
      } else if (grant)
        bandwidthUsed(BW_DOWN, &files[j], NULL, grant);
    }
    grant = bandwidthGrant(BW_UP, 32768);
    bandwidthUsed(BW_UP, NULL, NULL, grant);
    bandwidthPoll(now, 64, 1);
    assert(!bandwidthGrant(BW_DOWN, 8192) && !bandwidthGrant(BW_UP, 8192));
  }
  assert(bandwidthTotal(BW_DOWN)->bytes == 5120 && bandwidthTotal(BW_UP)->bytes == 10240);
  for (j = 0; j < 64; j++)
    assert(files[j].bytes == 80);
  for (k = 0; k < 8; k++)
    assert(peers[k].bytes == 10);
  assert(bandwidthRate(bandwidthTotal(BW_DOWN)) == 1024);

  // A short write leaves bytes for another poll, not an unbounded burst.
  bandwidthPoll(now += 300, 0, 1);
  assert(!bandwidthRate(bandwidthTotal(BW_DOWN)));
  assert(bandwidthGrant(BW_UP, 32768) == 2048);
  bandwidthUsed(BW_UP, NULL, NULL, 3);
  bandwidthPoll(now, 0, 1);
  assert(bandwidthGrant(BW_UP, 32768) == 2045);
  bandwidthSet(0, 1);
  bandwidthPoll(now, 1, 1);
  assert(!bandwidthGrant(BW_UP, 32768) && bandwidthGrant(BW_DOWN, 65536) == 65536);

  bandwidthSet(1048576, 0);
  before = bandwidthTotal(BW_DOWN)->bytes;
  for (i = 0; i < 5; i++) {
    bandwidthPoll(now += 100, 1, 0);
    assert(bandwidthGrant(BW_DOWN, 1073741824) == 1073741824);
    bandwidthUsed(BW_DOWN, NULL, NULL, 1073741824);
  }
  assert(bandwidthTotal(BW_DOWN)->bytes - before == 5ULL * 1073741824);
  assert(bandwidthRate(bandwidthTotal(BW_DOWN)) == 1073741824);
  puts("Bandwidth tests passed");
  return 0;
}
