// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

#include "JediTerminal.h"

#include <grp.h>
#include <pwd.h>
#include <time.h>
#include <poll.h>
#include <fcntl.h>
#include <spawn.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <termios.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <algorithm>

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

// Through tmux to the terminal itself: DCS tmux ; the sequence with every ESC doubled ST
static std::string Wrap(const std::string& sequence)
{
  std::string result;

  result = "\x1bPtmux;";

  for (char character : sequence)
  {
    result += (character == '\x1b') ? "\x1b\x1b" : std::string(1, character);
  }

  return result + "\x1b\\";
}

// The questions, the last one CSI c every terminal answers: the answers to the others come before its one or not at all,
// nobody waits for them. The bytes before the answer to CSI c, what has come after it is not an answer to the questions
static size_t Ask(const std::string& question, char* answer, size_t size)
{
  int left;
  size_t length;
  ssize_t count;
  int64_t deadline;
  const char* attributes;
  struct pollfd descriptor;

  count      = write(STDOUT_FILENO, question.data(), question.size());
  length     = 0;
  attributes = nullptr;
  deadline   = GetMilliseconds() + TERMINAL_WAIT;

  descriptor.fd     = STDIN_FILENO;
  descriptor.events = POLLIN;

  while ((count > 0) &&
         (attributes == nullptr) &&
         (length < size) &&
         ((left = deadline - GetMilliseconds()) > 0) &&
         (poll(&descriptor, 1, left) > 0) &&
         ((count = read(STDIN_FILENO, answer + length, size - length)) > 0))
  {
    length    += count;
    attributes = FindAttributes(answer, length);
  }

  return (attributes != nullptr) ? (attributes - answer) : length;
}

// Whose tmux answers at a socket root is about to ask: root itself, or the user of sudo it goes as then. A directory of
// /tmp may have been made by anybody, a client of tmux does what its server tells it, so no other one is asked
static bool FindSocketOwner(const std::string& socket, uid_t* owner)
{
  char* end;
  uid_t user;
  const char* variable;
  struct stat status;
  std::string directory;

  directory = socket.substr(0, socket.rfind('/'));
  variable  = getenv("SUDO_UID");
  user      = (variable != nullptr) ? strtoul(variable, &end, 10) : 0;

  if ((variable != nullptr) &&
      ((*variable == '\0') || (*end != '\0')))
  {
    return false;
  }

  if ((lstat(socket.c_str(), &status) < 0) ||
      (!S_ISSOCK(status.st_mode)) ||
      ((status.st_uid != 0) && (status.st_uid != user)))
  {
    return false;
  }

  *owner = status.st_uid;

  // Nobody else may put another one in its place
  return (lstat(directory.c_str(), &status) == 0) && S_ISDIR(status.st_mode) && ((status.st_uid == 0) || (status.st_uid == *owner));
}

// The command as the user, false when it cannot be started; nothing of root goes along
static bool StartAsUser(pid_t* process, uid_t user, char* const arguments[], int output)
{
  int null;
  gid_t group;
  std::string path;
  struct passwd* record;

  if ((record = getpwuid(user)) == nullptr)
  {
    return false;
  }

  group = record->pw_gid;
  path  = std::string("PATH=") + ((getenv("PATH") != nullptr) ? getenv("PATH") : "/usr/local/bin:/usr/bin:/bin");

  char* const environment[] = { (char*)path.c_str(), nullptr };

  if ((*process = fork()) != 0)
  {
    return *process > 0;
  }

  if (((null = open("/dev/null", O_RDWR)) < 0) ||
      (dup2(null, STDIN_FILENO) < 0) ||
      (dup2(output, STDOUT_FILENO) < 0) ||
      (dup2(null, STDERR_FILENO) < 0) ||
      (setgroups(1, &group) < 0) ||
      (setgid(group) < 0) ||
      (setuid(user) < 0) ||
      (setuid(0) == 0))
  {
    _exit(127);
  }

  execvpe(arguments[0], arguments, environment);
  _exit(127);
}

// Whether tmux passes the sequences of this pane on to the terminal, allow-passthrough on, or all for a pane not seen
// too. Asked of tmux by the tty of the pane: its socket from TMUX, under sudo that drops it the default one of the user
// of sudo
static bool IsPassing()
{
  int left;
  int status;
  int handles[2];
  bool root;
  uid_t owner;
  pid_t process;
  ssize_t count;
  int64_t deadline;
  size_t start;
  size_t end;
  const char* name;
  const char* variable;
  std::string socket;
  std::string output;
  struct pollfd descriptor;
  posix_spawn_file_actions_t actions;
  char buffer[1024];

  if ((variable = getenv("TMUX")) != nullptr)
  {
    socket = std::string(variable).substr(0, std::string(variable).find(','));
  }
  else if ((variable = getenv("SUDO_UID")) != nullptr)
  {
    socket = std::string("/tmp/tmux-") + variable + "/default";
  }

  root  = (geteuid() == 0);
  owner = 0;

  if ((socket.empty()) ||
      ((root) && (!FindSocketOwner(socket, &owner))) ||
      ((name = ttyname(STDIN_FILENO)) == nullptr) ||
      (pipe2(handles, O_CLOEXEC) < 0))
  {
    return false;
  }

  char* const arguments[] =
  {
    (char*)"tmux", (char*)"-S", (char*)socket.c_str(),
    (char*)"list-panes", (char*)"-a", (char*)"-F", (char*)"#{pane_tty} #{allow-passthrough}",
    nullptr
  };

  if (owner != 0)
  {
    status = StartAsUser(&process, owner, arguments, handles[1]) ? 0 : errno;
  }
  else
  {
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&actions, handles[1], STDOUT_FILENO);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    status = posix_spawnp(&process, "tmux", &actions, nullptr, arguments, environ);
    posix_spawn_file_actions_destroy(&actions);
  }

  close(handles[1]);

  if (status != 0)
  {
    close(handles[0]);
    return false;
  }

  deadline          = GetMilliseconds() + TERMINAL_WAIT;
  descriptor.fd     = handles[0];
  descriptor.events = POLLIN;

  while (((left = deadline - GetMilliseconds()) > 0) &&
         (poll(&descriptor, 1, left) > 0) &&
         ((count = read(handles[0], buffer, sizeof(buffer))) > 0))
  {
    output.append(buffer, count);
  }

  close(handles[0]);
  kill(process, SIGKILL);
  waitpid(process, &status, 0);

  for (start = 0; start < output.size(); start = end + 1)
  {
    end = std::min(output.find('\n', start), output.size());

    if ((output.compare(start, end - start, std::string(name) + " on") == 0) ||
        (output.compare(start, end - start, std::string(name) + " all") == 0))
    {
      return true;
    }
  }

  return false;
}

void DetectTerminal()
{
  size_t size;
  struct termios saved;
  struct termios raw;
  std::string question;
  char answer[TERMINAL_ANSWER];

  static const char notifications[] = "\x1b]99;i=turbojedi:p=?;";

  // The questions of OSC 7501 and OSC 99, the name, the secondary attributes, then CSI c. tmux and screen answer the
  // last three themselves and drop the first two
  static const char* const questions[] =
  {
    "\x1b]7501;?\x1b\\",
    "\x1b]99;i=turbojedi:p=?;\x1b\\",
    "\x1b[>0q",
    "\x1b[>c",
    "\x1b[c"
  };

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

  for (const char* item : questions)
  {
    question += item;
  }

  size = Ask(question, answer, sizeof(answer));

  if ((memmem(answer, size, "\x1bP>|tmux ", 9) != nullptr) &&
      (IsPassing()))
  {
    // The same questions once more to the terminal behind tmux, which answers CSI c itself before the terminal does
    question.clear();

    for (const char* item : questions)
    {
      question += Wrap(item);
    }

    size     = Ask(question, answer, sizeof(answer));
    features = TERMINAL_TMUX;
  }

  tcsetattr(STDIN_FILENO, TCSANOW, &saved);

  features |= GetNameFeatures(answer, size);

  if (memmem(answer, size, "\x1b]7501;?", 8) != nullptr)
  {
    features |= TERMINAL_STATUS;
  }

  if (memmem(answer, size, notifications, sizeof(notifications) - 1) != nullptr)
  {
    features |= TERMINAL_NOTIFICATION;
  }

  if (features & TERMINAL_TMUX)
  {
    // One badge and one variable of the terminal for all the panes of tmux, the count of one of them would be wrong
    features &= ~(TERMINAL_ATTENTION | TERMINAL_VARIABLE);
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

void PassTerminal(const std::string& sequence)
{
  WriteTerminal((features & TERMINAL_TMUX) ? Wrap(sequence) : sequence);
}
