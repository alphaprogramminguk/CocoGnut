// Exercise delivery after the RISC OS sender and buffer checks.
#include <assert.h>
#include <string.h>
#include "magnet.h"

#define LINK "magnet:?xt=urn:sha1:PLSTHIPQGSSZTS5FJUPAKUZWUGYQYPFB&xl=530"
enum { FALSE, TRUE };
typedef int icon_handle;
typedef struct { struct { int words[1]; } data; } message_block;
static struct { struct { struct { int setup; } settings; } gnet; } state, *ref = &state;
static void (*onExit)(void);
static int failReply, replies, opened, errors;
static char sender[] = LINK;

static int registerExit(void (*fn)(void))
{
  assert(!onExit);
  onExit = fn;
  return 0;
}

static int reply(message_block *msg, int action, int size, int recorded)
{
  assert(msg && action == 0x4E384 && size == 32 && !recorded);
  replies++;
  if (failReply)
    return FALSE;
  memset(sender, 0, sizeof(sender));
  return TRUE;
}

static int openMagnet(char *text)
{
  assert(state.gnet.settings.setup && !strcmp(text, LINK));
  opened++;
  return TRUE;
}

static void errorReport(int number, const char *message)
{
  assert(!number && strstr(message, "Reopen") && strstr(message, "after setup"));
  errors++;
}

#define atexit registerExit
#include "magnetio-code.h"

int main(void)
{
  message_block msg = {{{1}}};
  assert(acceptURI(&msg, sender, sizeof(sender))); // Enquiry only.
  assert(!onExit && !opened && replies == 1);

  msg.data.words[0] = 0;
  strcpy(sender, LINK);
  failReply = TRUE;
  assert(!acceptURI(&msg, sender, sizeof(sender)));
  assert(onExit && replies == 2);
  onExit();
  assert(!errors && !opened);

  failReply = FALSE;
  assert(acceptURI(&msg, sender, sizeof(sender)));
  assert(!sender[0] && !opened && replies == 3);
  state.gnet.settings.setup = TRUE;
  magnetStartup(5, 1, NULL);
  magnetStartup(5, 1, NULL);
  onExit();
  assert(opened == 1 && !errors);

  // First run: Choices setup exits before the search table exists.
  state.gnet.settings.setup = FALSE;
  strcpy(sender, LINK);
  assert(acceptURI(&msg, sender, sizeof(sender)));
  onExit();
  assert(errors == 1 && opened == 1);
  return 0;
}
