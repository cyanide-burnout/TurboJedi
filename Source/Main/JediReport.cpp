// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

#include "JediReport.h"
#include "JediScript.h"
#include "JournalWatch.h"
#include "JediTerminal.h"

#include <ctype.h>
#include <fcntl.h>
#include <stdint.h>
#include <unistd.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

// https://www.superlogical.com/rex/docs/build/program-status
// https://sw.kovidgoyal.net/kitty/desktop-notifications/
// https://iterm2.com/documentation-escape-codes.html

#define REPORT_APPLICATION  "turbojedi"
#define REPORT_TEXT         2048  // Bytes of a text, msg of OSC 7501 and the body of OSC 99 decoded
#define REPORT_TITLE        192   // Of a title
#define REPORT_MESSAGE      1024  // Of the text of a notification of OSC 9 or OSC 777
#define REPORT_USER         "turbojedi_watches"  // The user variable of iTerm2 and WezTerm, the count of the watches told

// A watch that calls for the user: raised, or failed with number zero
struct ReportItem
{
  std::string title;
  std::string text;
  uint64_t number;  // Of the line told, a new one goes again though its text is the same
  bool failed;
};

static size_t told = 0;                             // Watches the badge and the variable count
static std::map<std::string, std::string> records;  // Told by the ids of the watches, what has been told of each

// How the terminal is told: by records alone when it takes them, a state that goes once it is read needs nothing else;
// by the notifications of its own in place of the ones by its name
static int GetReportMode()
{
  int features;

  features = GetTerminalFeatures();

  if (features & TERMINAL_STATUS)
  {
    return TERMINAL_STATUS;
  }

  if (features & TERMINAL_NOTIFICATION)
  {
    features &= ~(TERMINAL_MESSAGE | TERMINAL_TITLED);
  }

  return features & (TERMINAL_NOTIFICATION | TERMINAL_MESSAGE | TERMINAL_TITLED | TERMINAL_ATTENTION | TERMINAL_VARIABLE);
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

// The id of a record of OSC 7501 of a watch: the panes of tmux share one tab of Rex, the records of each run apart
static std::string GetRecordID(const std::string& id)
{
  return (GetTerminalFeatures() & TERMINAL_TMUX) ? (std::to_string(getpid()) + "/" + id) : id;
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
  int mode;
  std::string title;
  std::string text;
  std::string notification;

  mode = GetReportMode();

  if (mode & TERMINAL_STATUS)
  {
    PassTerminal(
      std::string("\x1b]7501;state=") + (item.failed ? "error" : "done") + ":id=" + GetRecordID(id) + ":app=" REPORT_APPLICATION +
      ":title=" + EncodeBase64(MakeLine(item.title, REPORT_TITLE)) +
      ":msg=" + EncodeBase64(MakeLine(item.text, REPORT_TEXT)) + "\x1b\\");
    return;
  }

  title = "TurboJedi: " + item.title;
  text  = item.failed ? ("failed: " + item.text) : item.text;

  if (mode & TERMINAL_NOTIFICATION)
  {
    // Replaces the one of the watch, only while the user looks elsewhere; the title first, then the body that shows it
    notification = GetNotificationID(id);
    PassTerminal(
      "\x1b]99;i=" + notification + ":d=0:e=1:o=unfocused:u=" + (item.failed ? "2" : "1") +
      ":f=" + EncodeBase64(REPORT_APPLICATION) + ";" + EncodeBase64(MakeLine(title, REPORT_TITLE)) + "\x1b\\"
      "\x1b]99;i=" + notification + ":p=body:e=1;" + EncodeBase64(MakeLine(text, REPORT_TEXT)) + "\x1b\\");
  }

  if (mode & TERMINAL_MESSAGE)
  {
    // Of a letter first, not of a number and a semicolon of ConEmu
    PassTerminal("\x1b]9;" + MakeLine(title + (item.failed ? " failed: " : ": ") + item.text, REPORT_MESSAGE) + "\x1b\\");
  }

  if (mode & TERMINAL_TITLED)
  {
    // The title ends at a semicolon
    title = MakeLine(title, REPORT_TITLE);
    std::replace(title.begin(), title.end(), ';', ',');
    PassTerminal("\x1b]777;notify;" + title + ";" + MakeLine(text, REPORT_MESSAGE) + "\x1b\\");
  }

  if (mode & TERMINAL_ATTENTION)
  {
    // The icon in the dock jumps while iTerm2 is not in front
    PassTerminal("\x1b]1337;RequestAttention=yes\x1b\\");
  }
}

// It does not call anymore: read, removed, or going on again
static void Withdraw(const std::string& id)
{
  int mode;

  mode = GetReportMode();

  if (mode & TERMINAL_STATUS)
  {
    PassTerminal("\x1b]7501;state=clear:id=" + GetRecordID(id) + "\x1b\\");
  }

  if (mode & TERMINAL_NOTIFICATION)
  {
    PassTerminal("\x1b]99;i=" + GetNotificationID(id) + ":p=close;\x1b\\");
  }
}

// The count of the watches that call: in the title of the window in every terminal, the ones that tell nothing else
// and tmux included; in the badge and the variable
static void Count(size_t count)
{
  int mode;
  std::string text;

  if (count == told)
  {
    return;
  }

  told = count;
  mode = GetReportMode();
  text = (count == 0) ? std::string("TurboJedi") : ("TurboJedi (" + std::to_string(count) + ")");

  WriteTerminal("\x1b]2;" + text + "\x07");

  if (mode & TERMINAL_ATTENTION)
  {
    text = (count == 0) ? std::string() : (count == 1) ? std::string("1 watch") : (std::to_string(count) + " watches");
    PassTerminal("\x1b]1337;SetBadgeFormat=" + EncodeBase64(text) + "\x1b\\");
  }

  if (mode & TERMINAL_VARIABLE)
  {
    text = (count == 0) ? std::string() : std::to_string(count);
    PassTerminal("\x1b]1337;SetUserVar=" REPORT_USER "=" + EncodeBase64(text) + "\x1b\\");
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
