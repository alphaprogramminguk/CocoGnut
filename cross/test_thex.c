#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "thex.h"
#include "tth.h"

#define TYPE "http://open-content.net/spec/thex/breadthfirst"
#define ID "uuid:42"

static unsigned char body[THEX_MAX + 1], nodes[4095][24];
static unsigned int second, binary, length;

static void put32(unsigned char *p, unsigned int n)
{
  p[0] = n >> 24;
  p[1] = n >> 16;
  p[2] = n >> 8;
  p[3] = n;
}

static void fixture(unsigned int size, unsigned int depth, unsigned int count)
{
  unsigned int len;
  unsigned char *p;
  memset(body, 0, sizeof body);
  body[0] = 0x0c;
  body[1] = 0x10;
  body[7] = 8;
  memcpy(body + 12, "text/xml", 8);
  len = sprintf((char *)body + 20,
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n"
    "<!DOCTYPE hashtree SYSTEM 'http://open-content.net/spec/thex/thex.dtd'>\n"
    "<hashtree><file segmentsize='1024' size = \"%u\" />\n"
    "<digest algorithm='http://open-content.net/spec/digest/tiger' outputsize='24'/>"
    "<serializedtree uri='" ID "' type='" TYPE "' depth='%u'/></hashtree>\n",
    size, depth);
  put32(body + 8, len);
  second = 20 + ((len + 3) & ~3u);
  p = body + second;
  p[0] = 0x0a;
  p[1] = 0x20;
  p[5] = strlen(ID);
  p[7] = strlen(TYPE);
  put32(p + 8, 24 * count);
  memcpy(p + 12, ID, strlen(ID));
  memcpy(p + 20, TYPE, strlen(TYPE));
  binary = second + 20 + ((strlen(TYPE) + 3) & ~3u);
  length = binary + count * 24;
  assert(length <= THEX_MAX);
  memcpy(body + binary, nodes, count * 24);
}

static void check(unsigned int size, unsigned long long span, unsigned int count)
{
  struct thex *t = thexParse(body, length, size, nodes[0]);
  assert(t && t->span == span && t->count == count);
  assert(!memcmp(t->hashes, body + length - count * 24, count * 24));
  free(t);
}

static void corrupt(unsigned int offset)
{
  body[offset] ^= 1;
  assert(!thexParse(body, length, 4097, nodes[0]));
  body[offset] ^= 1;
}

static void hash(const unsigned char *data, unsigned int n, unsigned char out[24])
{
  struct tth ctx;
  tthInit(&ctx);
  tthUpdate(&ctx, data, n);
  tthFinal(&ctx, out);
}

int main(void)
{
  unsigned char data[4097];
  unsigned int i;
  const char *fields[] = {"SYSTEM", "hashtree", "1024", "4097", "tiger",
                          "24'", ID, "breadthfirst", "depth", "</hashtree>"};
  for (i = 0; i < sizeof data; i++) data[i] = i % 251;
  /* Five leaves, with the last promoted twice. Hash the file independently. */
  hash(data, sizeof data, nodes[0]);
  hash(data, 4096, nodes[1]);
  hash(data + 4096, 1, nodes[2]);
  hash(data, 2048, nodes[3]);
  hash(data + 2048, 2048, nodes[4]);
  memcpy(nodes[5], nodes[2], 24);
  for (i = 0; i < 5; i++)
    hash(data + i * 1024, i == 4 ? 1 : 1024, nodes[6 + i]);
  fixture(4097, 2, 6);
  check(4097, 2048, 3);
  fixture(4097, 3, 11);
  check(4097, 1024, 5);
  for (i = 0; i < length; i++) assert(!thexParse(body, i, 4097, nodes[0]));
  assert(!thexParse(body, length + 1, 4097, nodes[0]));
  assert(!thexParse(body, THEX_MAX + 1, 4097, nodes[0]));
  assert(!thexParse(body, length, 4096, nodes[0]));
  assert(!thexParse(body, length, 4097, nodes[1]));
  for (i = binary; i < length; i++) corrupt(i);
  for (i = 0; i < 12; i++) {
    corrupt(i);
    corrupt(second + i);
  }
  corrupt(12);
  corrupt(second + 12);
  corrupt(second + 19); /* ID padding */
  corrupt(second + 20);
  for (i = 0; i < sizeof fields / sizeof fields[0]; i++) {
    char *p = strstr((char *)body + 20, fields[i]);
    assert(p);
    corrupt(p - (char *)body);
  }
  body[20] = 0;
  assert(!thexParse(body, length, 4097, nodes[0]));
  fixture(4097, 3, 11);
  memcpy(strstr((char *)body + 20, "depth"), "uri  ", 5);
  assert(!thexParse(body, length, 4097, nodes[0]));
  fixture(4097, 3, 11);
  memcpy(strstr((char *)body + 20, ID), "&amp;42", 7);
  memcpy(body + second + 12, "&amp;42", 7);
  assert(!thexParse(body, length, 4097, nodes[0]));
  fixture(4097, 3, 11);
  put32(body + second + 8, UINT_MAX);
  assert(!thexParse(body, length, 4097, nodes[0]));
  fixture(4097, 3, 12);
  assert(!thexParse(body, length, 4097, nodes[0]));
  fixture(4097, 4, 11);
  assert(!thexParse(body, length, 4097, nodes[0]));
  fixture(UINT_MAX, 0, 1);
  check(UINT_MAX, 4294967296ULL, 1);
  memcpy(strstr((char *)body + 20, "4294967295"), "4294967297", 10);
  assert(!thexParse(body, length, 1, nodes[0]));
  fixture(UINT_MAX, 12, 1);
  assert(!thexParse(body, length, UINT_MAX, nodes[0]));
  for (i = 2047; i < 4095; i++) memset(nodes[i], i, 24);
  for (i = 2047; i; i--) tthParent(nodes[2*i-1], nodes[2*i], nodes[i-1]);
  fixture(UINT_MAX, 11, 4095);
  check(UINT_MAX, 2097152, 2048);
  puts("THEX tests passed");
  return 0;
}
