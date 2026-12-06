// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026

#include "JediReport.h"
#include "JediScript.h"
#include "JournalWatch.h"

#include <time.h>
#include <poll.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <termios.h>

#include <map>
#include <string>
#include <vector>

// https://www.superlogical.com/rex/docs/build/program-status
// https://ghostty.org/docs/vt/osc/9

#define REPORT_APPLICATION  "turbojedi"
#define REPORT_TEXT         2048  // Bytes of msg decoded, the limit of the protocol
#define REPORT_TITLE        192   // Of title
#define REPORT_MESSAGE      1024  // Bytes of the text of a notification
#define REPORT_WAIT         1000  // Milliseconds the terminal has to answer at the start, a round trip of SSH included
#define REPORT_ANSWER       512   // Bytes of its answers read at most

enum ReportMode
{
  REPORT_NONE,    // Nothing told
  REPORT_STATUS,  // Records of OSC 7501, the terminal has said it takes them
  REPORT_NOTICE   // Notifications of OSC 9 of iTerm2, the terminal is one known to show them
};

// Terminals that show a notification of OSC 9, by the beginning of their answer to XTVERSION: OSC 9 has no question of
// its own, and ConEmu takes it for something else
static const char* const notifying[] = { "iTerm2", "ghostty", "WezTerm", "kitty", nullptr };

static ReportMode mode = REPORT_NONE;
static std::map<std::string, std::string> records;  // Reported by their ids: the line told, then the sequence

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

// The name of the terminal in its answer to XTVERSION, DCS > | name ST: one of the ones that show notifications
static bool IsNotifying(const char* data, size_t size)
{
  const char* name;
  const char* end;
  const char* const* known;

  if ((name = (const char*)memmem(data, size, "\x1bP>|", 4)) == nullptr)
  {
    return false;
  }

  name += 4;
  end   = data + size;

  for (known = notifying; *known != nullptr; known ++)
  {
    if (((size_t)(end - name) >= strlen(*known)) &&
        (strncasecmp(name, *known, strlen(*known)) == 0))
    {
      return true;
    }
  }

  return false;
}

bool DetectReports()
{
  int left;
  size_t size;
  ssize_t count;
  int64_t deadline;
  const char* found;
  const char* attributes;
  struct pollfd descriptor;
  struct termios saved;
  struct termios raw;
  char answer[REPORT_ANSWER];

  static const char question[] = "\x1b]7501;?\x1b\\\x1b[>0q\x1b[c";

  if ((!isatty(STDIN_FILENO)) ||
      (!isatty(STDOUT_FILENO)) ||
      (tcgetattr(STDIN_FILENO, &saved) < 0))
  {
    return false;
  }

  // The answers are read as they come, nothing of them shown
  raw              = saved;
  raw.c_lflag     &= ~(ICANON | ECHO);
  raw.c_cc[VMIN]   = 0;
  raw.c_cc[VTIME]  = 0;
  tcsetattr(STDIN_FILENO, TCSANOW, &raw);

  // The question of the protocol, the name of the terminal, then the question every terminal answers: the answers to
  // the other two come before its one or not at all, nobody waits for them. tmux and screen answer the last two
  // themselves and drop the first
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

  found = (const char*)memmem(answer, size, "\x1b]7501;?", 8);
  size  = (attributes != nullptr) ? (attributes - answer) : size;

  if ((found != nullptr) &&
      (found < answer + size))
  {
    // OSC 7501 first: a state that goes once it is read
    mode = REPORT_STATUS;
  }
  else if (IsNotifying(answer, size))
  {
    mode = REPORT_NOTICE;
  }

  return mode != REPORT_NONE;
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

static std::string MakeStatus(const std::string& body)
{
  return "\x1b]7501;" + body + "\x1b\\";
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

void ReportWatches()
{
  std::string id;
  std::string text;
  std::string sequence;
  const char* state;
  uint64_t number;
  const JournalWatchLine* line;
  std::map<std::string, std::string> wanted;
  std::map<std::string, std::string>::iterator record;

  if (mode == REPORT_NONE)
  {
    return;
  }

  for (JournalWatch* watch : ListPluginWatches())
  {
    if ((watch->state == WATCH_FAILED) ||
        ((watch->state == WATCH_STOPPED) && (watch->saved.empty())))
    {
      // A watch of a layout whose plugin is not there is not news
      state  = "error";
      text   = watch->reason;
      number = 0;
    }
    else if ((watch->state != WATCH_REMOVED) &&
             (watch->raised))
    {
      line   = GetUnreadLine(watch);
      state  = "done";
      text   = (line != nullptr) ? line->text : watch->status;
      number = (line != nullptr) ? line->number : 0;
    }
    else
    {
      continue;
    }

    id = "watch/" + std::to_string(watch->number);

    if (mode == REPORT_STATUS)
    {
      sequence = MakeStatus(
        std::string("state=") + state + ":id=" + id + ":app=" REPORT_APPLICATION +
        ":title=" + EncodeBase64(MakeLine(watch->title, REPORT_TITLE)) +
        ":msg=" + EncodeBase64(MakeLine(text, REPORT_TEXT)));
    }
    else
    {
      // Of a letter first, not of a number and a semicolon of ConEmu
      sequence = "\x1b]9;" +
        MakeLine("TurboJedi: " + watch->title + ((strcmp(state, "error") == 0) ? " failed: " : ": ") + text, REPORT_MESSAGE) + "\x1b\\";
    }

    // Rex drops a record done once the user is back in the tab and presses a key, TurboJedi is not told; a notification
    // is shown once: a new line goes again though its text is the same
    wanted[id] = std::to_string(number) + ";" + sequence;
  }

  record = records.begin();

  while (record != records.end())
  {
    if (wanted.count(record->first) == 0)
    {
      // Read, removed, or going on again; a notification shown stays as it is
      if (mode == REPORT_STATUS) WriteTerminal(MakeStatus("state=clear:id=" + record->first));
      record = records.erase(record);
      continue;
    }

    ++ record;
  }

  for (const std::pair<const std::string, std::string>& item : wanted)
  {
    std::string& last = records[item.first];

    if (last != item.second)
    {
      // Each report replaces its record whole; the number of the line goes before it
      WriteTerminal(item.second.substr(item.second.find(';') + 1));
      last = item.second;
    }
  }
}

void ClearReports()
{
  for (const std::pair<const std::string, std::string>& record : records)
  {
    if (mode == REPORT_STATUS) WriteTerminal(MakeStatus("state=clear:id=" + record.first));
  }

  records.clear();
}
