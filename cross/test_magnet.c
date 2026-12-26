#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "magnet.h"

#define SHA "PLSTHIPQGSSZTS5FJUPAKUZWUGYQYPFB"
#define ROOT "AEBAGBAFAYDQQCIKBMGA2DQPCAIREEYUCULBOGA"
#define LINK "magnet:?xt=urn:sha1:" SHA
#define BP "magnet:?xt=urn:bitprint:" SHA "." ROOT

int main(void)
{
  struct magnet m;
  struct wireWriter w;
  struct wireReader r;
  struct wireQuery q;
  struct wireHit hit = {0};
  char saved[MAGNET_CANONICAL], again[MAGNET_CANONICAL], buf[MAGNET_MAX + 2];
  int i;
  static const char *invalid[] = {
    "magnet:", "magnet:?dn=word", "magnet:?xt=urn:btih:" SHA,
    "magnet:?xt=urn:tree:tiger:" ROOT, "magnet:?xt=urn%253Asha1:" SHA,
    LINK "&xt.2=urn:sha1:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA",
    LINK "&xt.=urn:sha1:" SHA, LINK "&xt.1=urn:sha1:bad", LINK "&xt=",
    LINK "&xl=-1", LINK "&xl=9223372036854775808", LINK "&xl=12&xl=13",
    LINK "&xl=1.2", LINK "&xl=+1", LINK "&dn=%", LINK "&dn=%a",
    LINK "&dn=%00", LINK "&xs=%7f", LINK "&dn=bad\n", LINK "&dn=%0D",
    BP "&xt=urn:tree:tiger:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA",
    BP "x", LINK "#fragment", LINK "&xl=", LINK "&dn=%xx",
    "\t" LINK, " " LINK, LINK "&%78t.3=urn:sha1:bad", NULL
  };
  for (i = 0; invalid[i]; i++)
    assert(magnetParse(invalid[i], &m, saved) == -1);

  assert(magnetParse("song", &m, saved) == 0 && magnetMatches(&m, &hit));
  assert(magnetParse("MAGNET:?%78t.1=URN%3asha1%3Aplsthipqgsszts5fjupakuzwugyqypfb"
                     "&xt.2=urn:tree:tiger:" ROOT "&xl=00042&xl=42"
                     "&xs=http%3A%2F%2Fhost&dn=%26xt%3Dignored", &m, saved) == 1);
  assert(!strcmp(saved, BP "&xl=42"));
  assert(magnetParse(saved, &m, again) == 1 && !strcmp(again, saved));
  assert(m.root.present == 2 && m.size == 42 && !strcmp(m.sha1, SHA));
  hit.size = 42;
  assert(!magnetMatches(&m, &hit));
  strcpy(hit.sha1, SHA);
  assert(magnetMatches(&m, &hit));
  hit.sha1[0] = 'A';
  assert(!magnetMatches(&m, &hit));
  strcpy(hit.sha1, SHA);
  hit.root = m.root;
  hit.root.present = 1;
  assert(magnetMatches(&m, &hit));
  hit.root.bytes[2]++;
  assert(!magnetMatches(&m, &hit));
  hit.root.present = 0;
  hit.size++;
  assert(!magnetMatches(&m, &hit));

  wireWriterInit(&w, buf, sizeof(buf));
  wireWrite16(&w, 0xC0);
  magnetQuery(&w, &m);
  assert(!w.bad && w.length == 45 && !memcmp(buf, "\xC0\0\\\0urn:sha1:" SHA, 45));
  wireReaderInit(&r, buf, w.length);
  assert(wireReadQuery(&r, &q) && !strcmp(q.text, "\\") && !strcmp(q.sha1, SHA));
  assert(magnetParse(BP "&xl=9223372036854775807", &m, saved) == 1);
  assert(!strcmp(saved, BP "&xl=9223372036854775807"));
  assert(magnetParse(LINK "&xl=0", &m, saved) == 1 && !m.root.present && !m.size);
  strcpy(buf, LINK "&dn=");
  memset(buf + strlen(buf), 'x', sizeof(buf) - strlen(buf));
  buf[MAGNET_MAX + 1] = 0;
  assert(magnetParse(buf, &m, saved) == -1);
  buf[MAGNET_MAX] = 0;
  assert(magnetParse(buf, &m, saved) == 1 && !strcmp(saved, LINK));
  assert(!magnetInline(buf, 256));
  strcpy(buf, LINK);
  assert(magnetInline(buf, 76) && !magnetInline(buf, 72));
  assert(!magnetInline(buf, 75) && !magnetInline(buf, 260) && !magnetInline(buf, -4));
  buf[0] = 0;
  assert(!magnetInline(buf, 256));
  assert(!magnetInline("https://url", 32));
  assert(magnetFormat(SHA, NULL, 4294967295LL, saved));
  assert(!strcmp(saved, LINK "&xl=4294967295"));
  assert(!magnetFormat("*", NULL, 1, saved));
  assert(!magnetFormat(SHA, NULL, -2, saved));
  assert(magnetParse(BP, &m, saved) == 1);
  assert(magnetFormat(m.sha1, &m.root, 0, again) && !strcmp(again, BP "&xl=0"));
  strcpy(buf, "# comment\r\nURI\r100\n" BP "\r\nTitle\n");
  assert(!strcmp(magnetDrop(buf, strlen(buf), 1), BP));
  strcpy(buf, LINK "\r\n");
  assert(!strcmp(magnetDrop(buf, strlen(buf), 0), LINK));
  strcpy(buf, LINK "\n" BP);
  assert(!magnetDrop(buf, strlen(buf), 0));
  strcpy(buf, "URI\n101\n" LINK);
  assert(!magnetDrop(buf, strlen(buf), 1));
  strcpy(buf, LINK);
  assert(!magnetDrop(buf, sizeof(LINK), 0));
  assert(!magnetDrop(buf, -1, 0) && !magnetDrop(buf, MAGNET_MAX + 1, 1));
  puts("Magnet tests OK");
  return 0;
}
