/* Independent vectors: libgcrypt TIGER1 (306), recursively splitting
   before the last non-empty part at the largest power of two < length.
   Input byte i is i % 251. Empty TTH starts LWPNACQDBZRYXW3V in base32. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "tth.h"

static const struct {
  size_t len;
  const char *hex;
} vectors[] = {
  {0, "5d9ed00a030e638bdb753a6a24fb900e5a63b8e73e6c25b6"},
  {1, "aabbcca084acecd0511d1f6232a17bfaefa441b2982e5548"},
  {54, "a4afabda4a5176eb49bd224d6810653f16c56211ab41bb4c"},
  {55, "3c7d4adde3cd5bdf0c950c831f666f98641d37f7a88d1d2a"},
  {63, "a4b0bf845265e2aee66c51e0038e63fe9e11882bca26986b"},
  {64, "c0cd1f9b543e69c57248d38f50e743c637991621cc588147"},
  {1023, "acb7af362c6030301f42215e27126cf96dd8a501947caf50"},
  {1024, "83dce52272d3285da8caf865f91288a27afcec44920a350f"},
  {1025, "50022ffc86303f02a18b0b954fe64f2696fdbe834f6156cc"},
  {2048, "3183841fa1d89793c50acac4aad19cbe34766d01ff6962e8"},
  {2049, "77834b439eebd93044a7710cd6187834c580bd6363868d5a"},
  {3072, "ad3cefcc5b0cb4646c78df19d070556258ce6e6128af7e8d"},
  {4096, "88b90538652d7f948fa15945c5a5c149a95677d0bee35033"},
  {13383, "daa1c7726867a4983866cd1188b69f6ba8837cc5e3c72814"}
};

static void check(const unsigned char *hash, const char *expected)
{
  char hex[49];
  int i;
  for (i = 0; i < 24; i++)
    sprintf(hex + 2 * i, "%02x", (unsigned int)hash[i]);
  assert(strcmp(hex, expected) == 0);
}

int main(void)
{
  static const size_t chunks[] = {1, 61, 1024, 1031, 13383};
  unsigned char data[13384], hash[25], right[24];
  struct tth ctx;
  size_t i, j, pos;
  for (i = 0; i < sizeof data - 1; i++)
    data[i + 1] = i % 251;
  for (i = 0; i < sizeof vectors / sizeof vectors[0]; i++) {
    for (j = 0; j < sizeof chunks / sizeof chunks[0]; j++) {
      tthInit(&ctx);
      for (pos = 0; pos < vectors[i].len; pos += chunks[j]) {
        size_t n = vectors[i].len - pos;
        tthUpdate(&ctx, data + 1 + pos, n < chunks[j] ? n : chunks[j]);
      }
      tthUpdate(&ctx, NULL, 0);
      tthFinal(&ctx, hash + 1);
      check(hash + 1, vectors[i].hex);
    }
  }

  tthInit(&ctx);
  tthUpdate(&ctx, data + 1, 1024);
  tthFinal(&ctx, hash);
  tthInit(&ctx);
  tthUpdate(&ctx, data + 1025, 1024);
  tthFinal(&ctx, right);
  tthParent(hash, right, hash);
  check(hash, "3183841fa1d89793c50acac4aad19cbe34766d01ff6962e8");

#ifdef TTH_LONG_TEST
  /* 4 GiB minus one byte, all zeroes, then the exact boundary. */
  memset(data, 0, 8192);
  tthInit(&ctx);
  for (i = 0; i < 524287; i++)
    tthUpdate(&ctx, data, 8192);
  tthUpdate(&ctx, data, 8191);
  tthFinal(&ctx, hash);
  check(hash, "a0eb98b3655ef74e791f7939e8c78e534dae8582e9e25c7a");
  tthUpdate(&ctx, data, 1);
  tthFinal(&ctx, hash);
  check(hash, "e684ca0e3d759457f3f2b4183a0889b25c49f70ab5b5ad8e");
#endif
  puts("Tiger Tree Hash tests passed");
  return 0;
}
