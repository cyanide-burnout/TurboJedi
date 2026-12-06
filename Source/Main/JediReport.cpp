// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026

#include "JediReport.h"
#include "JediScript.h"
#include "JournalWatch.h"

#include <time.h>
#include <poll.h>
#include <ctype.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <termios.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

// https://www.superlogical.com/rex/docs/build/program-status
// https://sw.kovidgoyal.net/kitty/desktop-notifications/
// https://ghostty.org/docs/vt/osc/9
// https://iterm2.com/documentation-escape-codes.html

#define REPORT_APPLICATION  "turbojedi"
#define REPORT_TEXT         2048  // Bytes of a text, msg of OSC 7501 and the body of OSC 99 decoded
#define REPORT_TITLE        192   // Of a title
#define REPORT_MESSAGE      1024  // Of the text of a notification of OSC 9 or OSC 777
#define REPORT_USER         "turbojedi_watches"  // The user variable of iTerm2 and WezTerm, the count of the watches told
#define REPORT_WAIT         1000  // Milliseconds the terminal has to answer at the start, a round trip of SSH included
#define REPORT_ANSWER       1024  // Bytes of its answers read at most

// What the terminal is told, the first one it takes of the protocols that have a question, else by its name
enum
{
  REPORT_STATUS    = 1 << 0,  // Records of OSC 7501 on the tab, Rex
  REPORT_KITTY     = 1 << 1,  // Notifications of OSC 99 replaced and closed with the watch, kitty and the ones that answer
  REPORT_ITERM     = 1 << 2,  // Notifications of OSC 9 of iTerm2: iTerm2, Ghostty, WezTerm, an older kitty
  REPORT_RXVT      = 1 << 3,  // Notifications of OSC 777 with a title: foot, VTE with the patch of Fedora and Ubuntu
  REPORT_ATTENTION = 1 << 4,  // RequestAttention and a badge with the count, OSC 1337 of iTerm2
  REPORT_VARIABLE  = 1 << 5   // SetUserVar with the count for the scripts of the user, OSC 1337 of iTerm2 and WezTerm
};

// Terminals by the beginning of their answer to XTVERSION: OSC 9 and OSC 777 have no question of their own, and ConEmu
// takes OSC 9 for something else
struct ReportTerminal
{
  const char* name;
  int mode;
};

static const ReportTerminal terminals[] =
{
  { "iTerm2",  REPORT_ITERM | REPORT_ATTENTION | REPORT_VARIABLE },
  { "WezTerm", REPORT_ITERM | REPORT_VARIABLE                    },
  { "ghostty", REPORT_ITERM                                      },
  { "kitty",   REPORT_ITERM                                      },
  { "foot",    REPORT_RXVT                                       },
  { nullptr,   0                                                 }
};

// A watch that calls for the user: raised, or failed with number zero
struct ReportItem
{
  std::string title;
  std::string text;
  uint64_t number;  // Of the line told, a new one goes again though its text is the same
  bool failed;
};

static int mode = 0;
static size_t told = 0;                             // Watches the badge and the variable count
static std::map<std::string, std::string> records;  // Told by the ids of the watches, what has been told of each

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

// The beginning of the name of the terminal in its answer to XTVERSION, DCS > | name ST, VTE by its answer to the
// secondary attributes, CSI > 65 ; version ; 1 c
static int GetTerminalMode(const char* data, size_t size)
{
  const char* name;
  const char* end;
  const ReportTerminal* known;

  end = data + size;

  if ((name = (const char*)memmem(data, size, "\x1bP>|", 4)) != nullptr)
  {
    name += 4;

    for (known = terminals; known->name != nullptr; known ++)
    {
      if (((size_t)(end - name) >= strlen(known->name)) &&
          (strncasecmp(name, known->name, strlen(known->name)) == 0))
      {
        return known->mode;
      }
    }
  }

  if (memmem(data, size, "\x1b[>65;", 6) != nullptr)
  {
    // GNOME Terminal, Ptyxis and the others of VTE: shown by the patch of Fedora and Ubuntu, ignored without it
    return REPORT_RXVT;
  }

  return 0;
}

bool DetectReports()
{
  int left;
  size_t size;
  ssize_t count;
  int64_t deadline;
  const char* attributes;
  struct pollfd descriptor;
  struct termios saved;
  struct termios raw;
  char answer[REPORT_ANSWER];

  static const char notifications[] = "\x1b]99;i=" REPORT_APPLICATION ":p=?;";

  // The questions of OSC 7501 and OSC 99, the name, the secondary attributes, then the question every terminal answers:
  // the answers to the others come before its one or not at all, nobody waits for them. tmux and screen answer the last
  // three themselves and drop the first two
  static const char question[] =
    "\x1b]7501;?\x1b\\"
    "\x1b]99;i=" REPORT_APPLICATION ":p=?;\x1b\\"
    "\x1b[>0q"
    "\x1b[>c"
    "\x1b[c";

  if ((!isatty(STDIN_FILENO)) ||
      (!isatty(STDOUT_FILENO)) ||
      (tcgetattr(STDIN_FILENO, &saved) < 0))
  {
    return false;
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
  deadline   = GetMilliseconds() + REPORT_WAIT;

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
  size = (attributes != nullptr) ? (attributes - answer) : size;

  if (memmem(answer, size, "\x1b]7501;?", 8) != nullptr)
  {
    // A state that goes once it is read, nothing else is needed
    mode = REPORT_STATUS;
  }
  else
  {
    mode = GetTerminalMode(answer, size);

    if (memmem(answer, size, notifications, sizeof(notifications) - 1) != nullptr)
    {
      // Notifications of their own in place of the ones by the name
      mode = (mode & ~(REPORT_ITERM | REPORT_RXVT)) | REPORT_KITTY;
    }
  }

  return mode != 0;
}

// One line the protocol takes: a control of C0 or C1 is a space, the text is cut before a character that goes past the
// limit
static std::string MakeLine(const std::string& text, size_t limit)
{
  size_t index;
  uint8_t byte;
  std::string line;

  line.reserve(text.size());

  for (index = 0; index < text.size(); index ++)
  {
    byte = text[index];

    if ((byte < 0x20) ||
        (byte == 0x7f))
    {
      line += ' ';
      continue;
    }

    if ((byte == 0xc2) &&
        (index + 1 < text.size()) &&
        ((uint8_t)text[index + 1] >= 0x80) &&
        ((uint8_t)text[index + 1] <= 0x9f))
    {
      // U+0080 to U+009F
      line += ' ';
      index ++;
      continue;
    }

    line += (char)byte;
  }

  if (line.size() > limit)
  {
    index = limit;

    while ((index > 0) &&
           (((uint8_t)line[index] & 0xc0) == 0x80))
    {
      // Back to the first byte of the character
      index --;
    }

    line.resize(index);
  }

  return line;
}

static std::string EncodeBase64(const std::string& text)
{
  static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

  size_t index;
  uint32_t value;
  std::string result;

  result.reserve((text.size() + 2) / 3 * 4);

  for (index = 0; index + 2 < text.size(); index += 3)
  {
    value   = ((uint8_t)text[index] << 16) | ((uint8_t)text[index + 1] << 8) | (uint8_t)text[index + 2];
    result += alphabet[(value >> 18) & 0x3f];
    result += alphabet[(value >> 12) & 0x3f];
    result += alphabet[(value >> 6) & 0x3f];
    result += alphabet[value & 0x3f];
  }

  if (index + 1 == text.size())
  {
    value   = (uint8_t)text[index] << 16;
    result += alphabet[(value >> 18) & 0x3f];
    result += alphabet[(value >> 12) & 0x3f];
    result += "==";
  }

  if (index + 2 == text.size())
  {
    value   = ((uint8_t)text[index] << 16) | ((uint8_t)text[index + 1] << 8);
    result += alphabet[(value >> 18) & 0x3f];
    result += alphabet[(value >> 12) & 0x3f];
    result += alphabet[(value >> 6) & 0x3f];
    result += '=';
  }

  return result;
}

static void WriteTerminal(const std::string& sequence)
{
  ssize_t length;

  // Straight to the terminal between the frames of Turbo Vision, as the title goes; a report is not worth an error
  length = write(STDOUT_FILENO, sequence.data(), sequence.size());
  (void)length;
}

// The newest line not read, the one that has raised the list or came after it; nullptr without one
static const JournalWatchLine* GetUnreadLine(const JournalWatch* watch)
{
  std::deque<JournalWatchLine>::const_reverse_iterator line;

  for (line = watch->lines.rbegin(); line != watch->lines.rend(); ++ line)
  {
    if (line->unread)
    {
      return &(*line);
    }
  }

  return nullptr;
}

// This run among the ones on every host the terminal shows: the boot ID of the host and the pid, a pid alone is not
// unique among hosts
static std::string GetRunID()
{
  int handle;
  ssize_t index;
  ssize_t length;
  std::string boot;
  char buffer[64];

  if ((handle = open("/proc/sys/kernel/random/boot_id", O_RDONLY | O_CLOEXEC)) >= 0)
  {
    length = read(handle, buffer, sizeof(buffer));
    close(handle);

    // Its hex digits, the dashes are the separators of the id
    for (index = 0; index < length; index ++)
    {
      if (isxdigit((unsigned char)buffer[index]))
      {
        boot += buffer[index];
      }
    }
  }

  return boot.empty() ? std::to_string(getpid()) : (boot + "-" + std::to_string(getpid()));
}

// The id of OSC 99 of a watch: of this run, a notification of another run of TurboJedi is not replaced
static std::string GetNotificationID(const std::string& id)
{
  std::string result;

  static const std::string run = GetRunID();

  result = REPORT_APPLICATION "-" + run + "-" + id;
  std::replace(result.begin(), result.end(), '/', '-');
  return result;
}

// A watch calls for the user, or calls again with a new line
static void Announce(const std::string& id, const ReportItem& item)
{
  std::string title;
  std::string text;
  std::string notification;

  if (mode & REPORT_STATUS)
  {
    WriteTerminal(
      std::string("\x1b]7501;state=") + (item.failed ? "error" : "done") + ":id=" + id + ":app=" REPORT_APPLICATION +
      ":title=" + EncodeBase64(MakeLine(item.title, REPORT_TITLE)) +
      ":msg=" + EncodeBase64(MakeLine(item.text, REPORT_TEXT)) + "\x1b\\");
    return;
  }

  title = "TurboJedi: " + item.title;
  text  = item.failed ? ("failed: " + item.text) : item.text;

  if (mode & REPORT_KITTY)
  {
    // Replaces the one of the watch, only while the user looks elsewhere; the title first, then the body that shows it
    notification = GetNotificationID(id);
    WriteTerminal(
      "\x1b]99;i=" + notification + ":d=0:e=1:o=unfocused:u=" + (item.failed ? "2" : "1") +
      ":f=" + EncodeBase64(REPORT_APPLICATION) + ";" + EncodeBase64(MakeLine(title, REPORT_TITLE)) + "\x1b\\"
      "\x1b]99;i=" + notification + ":p=body:e=1;" + EncodeBase64(MakeLine(text, REPORT_TEXT)) + "\x1b\\");
  }

  if (mode & REPORT_ITERM)
  {
    // Of a letter first, not of a number and a semicolon of ConEmu
    WriteTerminal("\x1b]9;" + MakeLine(title + (item.failed ? " failed: " : ": ") + item.text, REPORT_MESSAGE) + "\x1b\\");
  }

  if (mode & REPORT_RXVT)
  {
    // The title ends at a semicolon
    title = MakeLine(title, REPORT_TITLE);
    std::replace(title.begin(), title.end(), ';', ',');
    WriteTerminal("\x1b]777;notify;" + title + ";" + MakeLine(text, REPORT_MESSAGE) + "\x1b\\");
  }

  if (mode & REPORT_ATTENTION)
  {
    // The icon in the dock jumps while iTerm2 is not in front
    WriteTerminal("\x1b]1337;RequestAttention=yes\x1b\\");
  }
}

// It does not call anymore: read, removed, or going on again
static void Withdraw(const std::string& id)
{
  if (mode & REPORT_STATUS)
  {
    WriteTerminal("\x1b]7501;state=clear:id=" + id + "\x1b\\");
  }

  if (mode & REPORT_KITTY)
  {
    WriteTerminal("\x1b]99;i=" + GetNotificationID(id) + ":p=close;\x1b\\");
  }
}

// The count of the watches that call, in the badge and the variable
static void Count(size_t count)
{
  std::string text;

  if (count == told)
  {
    return;
  }

  told = count;

  if (mode & REPORT_ATTENTION)
  {
    text = (count == 0) ? std::string() : (count == 1) ? std::string("1 watch") : (std::to_string(count) + " watches");
    WriteTerminal("\x1b]1337;SetBadgeFormat=" + EncodeBase64(text) + "\x1b\\");
  }

  if (mode & REPORT_VARIABLE)
  {
    text = (count == 0) ? std::string() : std::to_string(count);
    WriteTerminal("\x1b]1337;SetUserVar=" REPORT_USER "=" + EncodeBase64(text) + "\x1b\\");
  }
}

void ReportWatches()
{
  std::string id;
  std::string signature;
  ReportItem item;
  const JournalWatchLine* line;
  std::map<std::string, ReportItem> wanted;
  std::map<std::string, std::string>::iterator record;

  if (mode == 0)
  {
    return;
  }

  for (JournalWatch* watch : ListPluginWatches())
  {
    if ((watch->state == WATCH_FAILED) ||
        ((watch->state == WATCH_STOPPED) && (watch->saved.empty())))
    {
      // A watch of a layout whose plugin is not there is not news
      item.text   = watch->reason;
      item.number = 0;
      item.failed = true;
    }
    else if ((watch->state != WATCH_REMOVED) &&
             (watch->raised))
    {
      line        = GetUnreadLine(watch);
      item.text   = (line != nullptr) ? line->text : watch->status;
      item.number = (line != nullptr) ? line->number : 0;
      item.failed = false;
    }
    else
    {
      continue;
    }

    item.title = watch->title;
    id         = "watch/" + std::to_string(watch->number);
    wanted[id] = item;
  }

  record = records.begin();

  while (record != records.end())
  {
    if (wanted.count(record->first) == 0)
    {
      Withdraw(record->first);
      record = records.erase(record);
      continue;
    }

    ++ record;
  }

  for (const std::pair<const std::string, ReportItem>& entry : wanted)
  {
    // Rex drops a record done once the user is back in the tab and presses a key, TurboJedi is not told; a notification
    // is shown once: a new line goes again though its text is the same
    signature =
      std::to_string(entry.second.number) + (entry.second.failed ? "!" : ";") +
      entry.second.title + "\n" + entry.second.text;

    std::string& last = records[entry.first];

    if (last != signature)
    {
      Announce(entry.first, entry.second);
      last = signature;
    }
  }

  Count(wanted.size());
}

void ClearReports()
{
  for (const std::pair<const std::string, std::string>& record : records)
  {
    Withdraw(record.first);
  }

  records.clear();
  Count(0);
}
