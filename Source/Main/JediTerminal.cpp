// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026

#include "JediTerminal.h"

#include <time.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <termios.h>

// https://www.superlogical.com/rex/docs/build/program-status
// https://sw.kovidgoyal.net/kitty/desktop-notifications/
// https://ghostty.org/docs/vt/osc/conemu
// https://iterm2.com/documentation-escape-codes.html

#define TERMINAL_WAIT    1000  // Milliseconds the terminal has to answer at the start, a round trip of SSH included
#define TERMINAL_ANSWER  1024  // Bytes of its answers read at most

// Terminals by the beginning of their answer to XTVERSION: OSC 9 and OSC 777 have no question of their own, and ConEmu
// takes OSC 9 for something else. Before the version of the progress bar OSC 9;4 is a notification of OSC 9
struct TerminalName
{
  const char* name;
  int features;
  const char* progress;  // The first version with the progress bar, nullptr for none
};

static const TerminalName terminals[] =
{
  { "iTerm2",  TERMINAL_MESSAGE | TERMINAL_ATTENTION | TERMINAL_VARIABLE, "3.6.6"  },
  { "WezTerm", TERMINAL_MESSAGE | TERMINAL_VARIABLE,                      nullptr  },
  { "ghostty", TERMINAL_MESSAGE,                                          "1.2.0"  },
  { "kitty",   TERMINAL_MESSAGE,                                          "0.47.0" },
  { "foot",    TERMINAL_TITLED,                                           nullptr  },
  { nullptr,   0,                                                         nullptr  }
};

static int features = 0;

static int64_t GetMilliseconds()
{
  struct timespec now;

  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec * 1000LL + now.tv_nsec / 1000000;
}

// The end of the answer to CSI c in the bytes read, ESC [ ? digits and semicolons c; nullptr before it has come whole
static const char* FindAttributes(const char* data, size_t size)
{
  const char* start;
  const char* end;

  end = data + size;

  for (start = data; (start = (const char*)memmem(start, end - start, "\x1b[?", 3)) != nullptr; start += 3)
  {
    const char* cursor = start + 3;

    while ((cursor < end) &&
           (((*cursor >= '0') && (*cursor <= '9')) || (*cursor == ';')))
    {
      cursor ++;
    }

    if ((cursor < end) &&
        (*cursor == 'c'))
    {
      return cursor;
    }
  }

  return nullptr;
}

// Whether the version after the name, as kitty(0.47.0) or ghostty 1.2.0, is the given one or later
static bool IsVersionAtLeast(const char* version, const char* end, const char* least)
{
  long have;
  long want;
  char* next;

  while ((version < end) &&
         ((*version == ' ') || (*version == '(')))
  {
    version ++;
  }

  if ((version >= end) ||
      (*version < '0') ||
      (*version > '9'))
  {
    // No version, an old one
    return false;
  }

  while (*least != '\0')
  {
    have = 0;

    while ((version < end) &&
           (*version >= '0') &&
           (*version <= '9'))
    {
      have = have * 10 + (*version - '0');
      version ++;
    }

    want  = strtol(least, &next, 10);
    least = next + ((*next == '.') ? 1 : 0);

    if (have != want)
    {
      return have > want;
    }

    // The next numbers, a missing one is zero
    version += ((version < end) && (*version == '.')) ? 1 : 0;
  }

  return true;
}

// By the name of the terminal in its answer to XTVERSION, DCS > | name ST, VTE by its answer to the secondary
// attributes, CSI > 65 ; version ; 1 c
static int GetNameFeatures(const char* data, size_t size)
{
  const char* name;
  const char* end;
  const TerminalName* known;

  end = data + size;

  if ((name = (const char*)memmem(data, size, "\x1bP>|", 4)) != nullptr)
  {
    name += 4;

    for (known = terminals; known->name != nullptr; known ++)
    {
      if (((size_t)(end - name) >= strlen(known->name)) &&
          (strncasecmp(name, known->name, strlen(known->name)) == 0))
      {
        return known->features |
          (((known->progress != nullptr) && IsVersionAtLeast(name + strlen(known->name), end, known->progress)) ? TERMINAL_PROGRESS : 0);
      }
    }
  }

  if (memmem(data, size, "\x1b[>65;", 6) != nullptr)
  {
    // GNOME Terminal, Ptyxis and the others of VTE: shown by the patch of Fedora and Ubuntu, ignored without it
    return TERMINAL_TITLED;
  }

  return 0;
}

void DetectTerminal()
{
  int left;
  size_t size;
  ssize_t count;
  int64_t deadline;
  const char* attributes;
  struct pollfd descriptor;
  struct termios saved;
  struct termios raw;
  char answer[TERMINAL_ANSWER];

  static const char notifications[] = "\x1b]99;i=turbojedi:p=?;";

  // The questions of OSC 7501 and OSC 99, the name, the secondary attributes, then the question every terminal answers:
  // the answers to the others come before its one or not at all, nobody waits for them. tmux and screen answer the last
  // three themselves and drop the first two
  static const char question[] =
    "\x1b]7501;?\x1b\\"
    "\x1b]99;i=turbojedi:p=?;\x1b\\"
    "\x1b[>0q"
    "\x1b[>c"
    "\x1b[c";

  if ((!isatty(STDIN_FILENO)) ||
      (!isatty(STDOUT_FILENO)) ||
      (tcgetattr(STDIN_FILENO, &saved) < 0))
  {
    return;
  }

  // The answers are read as they come, nothing of them shown. Keys pressed meanwhile are read with them and lost: Turbo
  // Vision takes no bytes read before it, and TIOCSTI that would give them back to the terminal is off since Linux 6.2.
  // It is one round trip to the terminal, the whole wait only when the terminal does not answer at all
  raw              = saved;
  raw.c_lflag     &= ~(ICANON | ECHO);
  raw.c_cc[VMIN]   = 0;
  raw.c_cc[VTIME]  = 0;
  tcsetattr(STDIN_FILENO, TCSANOW, &raw);

  count      = write(STDOUT_FILENO, question, sizeof(question) - 1);
  size       = 0;
  attributes = nullptr;
  deadline   = GetMilliseconds() + TERMINAL_WAIT;

  descriptor.fd     = STDIN_FILENO;
  descriptor.events = POLLIN;

  while ((count > 0) &&
         (attributes == nullptr) &&
         (size < sizeof(answer)) &&
         ((left = deadline - GetMilliseconds()) > 0) &&
         (poll(&descriptor, 1, left) > 0) &&
         ((count = read(STDIN_FILENO, answer + size, sizeof(answer) - size)) > 0))
  {
    size      += count;
    attributes = FindAttributes(answer, size);
  }

  tcsetattr(STDIN_FILENO, TCSANOW, &saved);

  // What has come after the primary attributes is not an answer to the questions
  size     = (attributes != nullptr) ? (attributes - answer) : size;
  features = GetNameFeatures(answer, size);

  if (memmem(answer, size, "\x1b]7501;?", 8) != nullptr)
  {
    features |= TERMINAL_STATUS;
  }

  if (memmem(answer, size, notifications, sizeof(notifications) - 1) != nullptr)
  {
    features |= TERMINAL_NOTIFICATION;
  }
}

int GetTerminalFeatures()
{
  return features;
}

void WriteTerminal(const std::string& sequence)
{
  ssize_t length;

  // A title, a report or a progress bar is not worth an error
  length = write(STDOUT_FILENO, sequence.data(), sequence.size());
  (void)length;
}
