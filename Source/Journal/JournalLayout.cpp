// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

#include "JournalLayout.h"
#include "JournalExpression.h"
#include "JournalHighlighter.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>
#include <sys/stat.h>

#include <fstream>
#include <sstream>
#include <algorithm>

// Keys of the source fields in the order of JOURNAL_FIELD_*
static const char* const fields[] = { "unit", "identifier", "command", "transport", "boot", "user", "machine" };

// Column names in the order of the JOURNAL_COLUMN_* bits
static const char* const columns[] = { "date", "time", "level", "host", "unit", "identifier", "pid", "utc", "millisecond", "wrap", "headless", "reverse" };

#define COLUMN_COUNT  12

static const char letters[] = "EACRWNID";

static std::string Trim(const std::string& text)
{
  size_t first;
  size_t last;

  first = text.find_first_not_of(" \t\r");
  last  = text.find_last_not_of(" \t\r");

  return (first != std::string::npos) ? text.substr(first, last - first + 1) : std::string();
}

// A layout is a line per key: a value with a line break, of a multiline MESSAGE from Hide or Show in the entry,
// would come back as a broken line and the whole layout would be lost with it. Such a value stays in the window,
// the file tells in a comment which one it has left out; blanks at an end are trimmed on reading as before
static bool Storable(std::ostream& file, const char* key, const std::string& value)
{
  size_t end;

  end = value.find_first_of("\r\n");

  if (end == std::string::npos)
  {
    return true;
  }

  file << "# " << key << " = " << value.substr(0, end) << " ... is left out, its value has a line break\n";
  return false;
}

static bool ParseNumber(const std::string& text, long minimum, long maximum, long* value)
{
  char* end;

  errno  = 0;
  *value = strtol(text.c_str(), &end, 10);

  // Digits only, the whole text and within the range
  return (!text.empty()) && (*end == '\0') && (errno == 0) && (*value >= minimum) && (*value <= maximum);
}

static bool ParseSwitch(const std::string& text, uint16_t flag, uint16_t* mode)
{
  *mode = (text == "yes") ? (*mode | flag) : (*mode & ~flag);

  return (text == "yes") || (text == "no");
}

static const char* SetValue(JournalLayout& window, const std::string& key, const std::string& value)
{
  int index;
  int found;
  long number;
  size_t start;
  size_t end;
  uint64_t stamp;
  uint16_t* mode;
  struct stat status;
  std::string name;

  if (key == "bounds")
  {
    for (index = 0, start = 0; index < 4; index ++)
    {
      // Four numbers apart by spaces, nothing else
      start = value.find_first_not_of(' ', start);
      end   = std::min(value.find(' ', start), value.size());

      if ((start == std::string::npos) ||
          (!ParseNumber(value.substr(start, end - start), SHRT_MIN, SHRT_MAX, &number)))
      {
        return "bounds takes four numbers: left, top, right and bottom";
      }

      window.bounds[index] = number;
      start = end;
    }

    return (value.find_first_not_of(' ', start) == std::string::npos) ? nullptr : "bounds takes four numbers: left, top, right and bottom";
  }

  if (window.watches != 0)
  {
    // A window of watches is told by its place and, for the lines, by the name of its watch
    if ((window.watches == LAYOUT_WATCH_LINES) && (key == "plugin")) return (window.plugin = value, nullptr);
    if ((window.watches == LAYOUT_WATCH_LINES) && (key == "title"))  return (window.title = value, nullptr);
    if ((window.watches == LAYOUT_WATCH_LINES) && (key == "index"))  return ParseNumber(value, 0, INT_MAX, &number) ? (window.index = number, nullptr) : "index takes a number";
    if ((window.watches == LAYOUT_WATCH_LINES) && (key == "key"))    return (window.key = value, nullptr);
    return (window.watches == LAYOUT_WATCH_LINES) ? "[watchlines] takes bounds, plugin, key, title and index" : "[watchlist] takes bounds";
  }

  for (index = 0; index < JOURNAL_FIELD_COUNT; index ++)
  {
    if (key == fields[index])
    {
      // Source field, the journal tells about a value it does not know by an empty window
      window.filter.values[index] = value;
      return nullptr;
    }
  }

  if (key == "directory")
  {
    window.filter.directory = value;
    return ((stat(value.c_str(), &status) == 0) && S_ISDIR(status.st_mode)) ? nullptr : "directory takes a directory of journal files";
  }

  if (key == "merge")
  {
    window.filter.merge = (value == "yes");
    return ((value == "yes") || (value == "no")) ? nullptr : "merge takes yes or no";
  }

  if (key == "pid")
  {
    if (!ParseNumber(value, 0, INT_MAX, &number))
    {
      return "pid takes a process number";
    }

    window.filter.pid = number;
    return nullptr;
  }

  if (key == "match")
  {
    window.filter.matches.push_back(value);
    return CheckJournalMatch(value) ? nullptr : "match takes FIELD=VALUE or FIELD!=VALUE, FIELD of A-Z, 0-9 and _";
  }

  if (key == "text")
  {
    // One more text of the chain, the options before the first one are its own
    window.filter.texts.push_back(JournalText { value, (uint16_t)(window.filter.texts.empty() ? window.mode : 0) });
    return nullptr;
  }

  // The options of a text follow it; a layout of one text may have them before it
  mode = window.filter.texts.empty() ? &window.mode : &window.filter.texts.back().mode;

  if (key == "regex")    return ParseSwitch(value, JOURNAL_TEXT_EXPRESSION, mode) ? nullptr : "regex takes yes or no";
  if (key == "exclude")  return ParseSwitch(value, JOURNAL_TEXT_EXCLUDE,    mode) ? nullptr : "exclude takes yes or no";
  if (key == "case")     return ParseSwitch(value, JOURNAL_TEXT_SENSITIVE,  mode) ? nullptr : "case takes yes or no";

  if ((key == "since") ||
      (key == "until"))
  {
    ((key == "since") ? window.filter.since : window.filter.until) = value;
    return ParseJournalTime(value, &stamp) ? nullptr : "since and until take a time the way the command line does";
  }

  if (key == "highlight")
  {
    window.filter.highlight = value;
    return ((value == JOURNAL_HIGHLIGHT_OFF) || (JournalHighlighter::get(value) != nullptr)) ? nullptr : "highlight takes builtin, off or a rule file of grc";
  }

  if (window.timeline &&
      (key == "step"))
  {
    return ParseNumber(value, 0, 604800, &number) ? (window.step = number, nullptr) : "step takes seconds of an interval, 0 for the window to choose";
  }

  if (window.timeline &&
      (key == "scale"))
  {
    window.logarithmic = (value == "log");
    return ((value == "log") || (value == "linear")) ? nullptr : "scale takes linear or log";
  }

  if (window.timeline &&
      (key == "utc"))
  {
    // Hours and days of UTC, the UTC column of a journal window
    return ParseSwitch(value, JOURNAL_COLUMN_UTC, &window.filter.columns) ? nullptr : "utc takes yes or no";
  }

  if (window.timeline &&
      (key == "bars"))
  {
    window.braille = (value == "braille");
    return ((value == "braille") || (value == "blocks")) ? nullptr : "bars takes blocks or braille";
  }

  if (key == "levels")
  {
    // Letter of a shown level, dash of a hidden one, the way the window title shows them
    window.filter.levels = 0;

    for (index = 0; (index < 8) && (index < (int)value.size()); index ++)
    {
      if ((value[index] != letters[index]) &&
          (value[index] != '-'))
      {
        break;
      }

      window.filter.levels |= (value[index] != '-') << index;
    }

    return ((index == 8) && (value.size() == 8)) ? nullptr : "levels takes EACRWNID with dashes for hidden levels";
  }

  if (key == "columns")
  {
    // Comma separated names, none at all leaves the message alone
    window.filter.columns = 0;

    for (start = 0; (!value.empty()) && (start <= value.size()); start = end + 1)
    {
      end   = std::min(value.find(',', start), value.size());
      name  = Trim(value.substr(start, end - start));
      found = std::find(columns, columns + COLUMN_COUNT, name) - columns;

      if (found == COLUMN_COUNT)
      {
        return "columns takes date, time, level, host, unit, identifier, pid, utc, millisecond, wrap, headless and reverse";
      }

      window.filter.columns |= 1 << found;
    }

    return nullptr;
  }

  return "unknown key";
}

static bool CheckExpression(const JournalFilter& filter)
{
  JournalExpression expression;

  for (const JournalText& text : filter.texts)
  {
    if ((text.mode & JOURNAL_TEXT_EXPRESSION) &&
        (!expression.compile(text.text, !(text.mode & JOURNAL_TEXT_SENSITIVE))))
    {
      // The window would take a broken one as plain text
      return false;
    }
  }

  return true;
}

bool LoadJournalLayout(const std::string& path, std::vector<JournalLayout>& windows, std::vector<std::string>& watches, bool& utc, std::string& error)
{
  int number;
  bool watching;
  size_t index;
  size_t equal;
  std::string line;
  std::vector<int> sections;
  std::ifstream file(path);
  const char* problem;
  char buffer[160];

  if (!file.is_open())
  {
    error = strerror(errno);
    return false;
  }

  windows.clear();
  watches.clear();
  watching = false;
  utc      = false;

  for (number = 1; std::getline(file, line); number ++)
  {
    line = Trim(line);

    if (line.empty() || (line[0] == '#') || (line[0] == ';'))
    {
      // Blank line or comment
      continue;
    }

    if (line == "[watches]")
    {
      // Watches of plugins after the windows, a line each
      watching = true;
      continue;
    }

    if ((watching) &&
        (line[0] != '['))
    {
      equal   = line.find('=');
      problem =
        (equal == std::string::npos)               ? "neither a section nor key = value" :
        ((Trim(line.substr(0, equal)) == "utc") && (Trim(line.substr(equal + 1)) != "yes") && (Trim(line.substr(equal + 1)) != "no")) ? "utc takes yes or no" :
        ((Trim(line.substr(0, equal)) != "watch") && (Trim(line.substr(0, equal)) != "utc")) ? "a [watches] section takes watch and utc" :
        nullptr;

      if (problem != nullptr)
      {
        snprintf(buffer, sizeof(buffer), "line %d: %s", number, problem);
        error = buffer;
        return false;
      }

      if (Trim(line.substr(0, equal)) == "utc")
      {
        // The zone of the times of the watches
        utc = (Trim(line.substr(equal + 1)) == "yes");
        continue;
      }

      watches.push_back(Trim(line.substr(equal + 1)));
      continue;
    }

    watching = false;

    if ((line == "[journal]") ||
        (line == "[window]")  ||
        (line == "[timeline]"))
    {
      // Defaults of a window that the file does not mention, [window] is what older layouts call a journal
      windows.emplace_back();
      sections.push_back(number);
      memset(windows.back().bounds, 0, sizeof(windows.back().bounds));
      windows.back().timeline         = (line == "[timeline]");
      windows.back().watches          = 0;
      windows.back().index            = 0;
      windows.back().step             = 0;
      windows.back().logarithmic      = false;
      windows.back().braille          = false;
      windows.back().filter.merge     = false;
      windows.back().filter.pid       = 0;
      windows.back().mode             = 0;
      windows.back().filter.levels    = 0xff;
      windows.back().filter.columns   = JOURNAL_COLUMN_DEFAULT;
      windows.back().filter.highlight = JOURNAL_HIGHLIGHT_BUILTIN;
      continue;
    }

    if ((line == "[watchlist]") ||
        (line == "[watchlines]"))
    {
      windows.emplace_back();
      sections.push_back(number);
      memset(windows.back().bounds, 0, sizeof(windows.back().bounds));
      windows.back().timeline    = false;
      windows.back().step        = 0;
      windows.back().logarithmic = false;
      windows.back().braille     = false;
      windows.back().watches     = (line == "[watchlist]") ? LAYOUT_WATCH_LIST : LAYOUT_WATCH_LINES;
      windows.back().index       = 0;
      continue;
    }

    // Only the first equal sign separates, a raw match has one of its own
    equal   = line.find('=');
    problem =
      (line[0] == '[')               ? "unknown section" :
      (equal == std::string::npos)   ? "neither a section nor key = value" :
      windows.empty()                ? "key = value outside of a [journal] or [timeline] section" :
      SetValue(windows.back(), Trim(line.substr(0, equal)), Trim(line.substr(equal + 1)));

    if (problem != nullptr)
    {
      snprintf(buffer, sizeof(buffer), "line %d: %s", number, problem);
      error = buffer;
      return false;
    }
  }

  for (index = 0; index < windows.size(); index ++)
  {
    if (!CheckExpression(windows[index].filter))
    {
      // Keys of a section come in any order, the text is checked once all of them are there
      snprintf(buffer, sizeof(buffer), "line %d: broken regular expression in text", sections[index]);
      error = buffer;
      return false;
    }
  }

  error = windows.empty() ? LAYOUT_EMPTY : "";
  return !windows.empty();
}

// Over the file at once: a full disk or a stop halfway leaves the layout there was whole
static bool ReplaceFile(const std::string& path, const std::string& text)
{
  char* real;
  int handle;
  bool there;
  bool written;
  struct stat status;
  std::string target;
  std::string temporary;
  std::ofstream file;

  // A link stays, the file it points to is the one replaced
  target = path;

  if ((real = realpath(path.c_str(), nullptr)) != nullptr)
  {
    target = real;
    free(real);
  }

  temporary = target + "." + std::to_string(getpid()) + ".new";

  there     = (stat(target.c_str(), &status) == 0);
  handle    = ((there) && (!S_ISREG(status.st_mode))) ? -1 : open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);

  if ((handle >= 0) &&
      (there) &&
      ((fchown(handle, status.st_uid, status.st_gid) != 0) || (fchmod(handle, status.st_mode & 0777) != 0)))
  {
    // It would change hands: root under sudo saves into the home of the user, a group shares a file
    close(handle);
    unlink(temporary.c_str());
    handle = -1;
  }

  if (handle < 0)
  {
    // No such file may be made there, the one there is may still be written
    file.open(path);
    file << text;
    file.close();
    return file.good();
  }

  written = (write(handle, text.data(), text.size()) == (ssize_t)text.size());
  written = (close(handle) == 0) && written;

  if ((!written) ||
      (rename(temporary.c_str(), target.c_str()) != 0))
  {
    unlink(temporary.c_str());
    return false;
  }

  return true;
}

bool SaveJournalLayout(const std::string& path, const std::vector<JournalLayout>& windows, const std::vector<std::string>& watches, bool utc)
{
  int index;
  bool first;
  std::ostringstream file;

  for (const JournalLayout& window : windows)
  {
    if (window.watches != 0)
    {
      // Its place, and the watch of the lines by its plugin and title
      file << ((window.watches == LAYOUT_WATCH_LIST) ? "[watchlist]\n" : "[watchlines]\n");
      file << "bounds = " << window.bounds[0] << ' ' << window.bounds[1] << ' ' << window.bounds[2] << ' ' << window.bounds[3] << '\n';

      if (window.watches == LAYOUT_WATCH_LINES)
      {
        file << "plugin = " << window.plugin << '\n';

        if (!window.key.empty())
        {
          // What finds the watch, the title only tells a reader which one it is
          file << "key = " << window.key << '\n';
        }

        file << "title = " << window.title << '\n';

        if ((window.key.empty()) &&
            (window.index > 0))
        {
          // One of several of the same name
          file << "index = " << window.index << '\n';
        }
      }

      file << '\n';
      continue;
    }

    file << (window.timeline ? "[timeline]\n" : "[journal]\n");
    file << "bounds = " << window.bounds[0] << ' ' << window.bounds[1] << ' ' << window.bounds[2] << ' ' << window.bounds[3] << '\n';

    if (!window.filter.directory.empty())  file << "directory = " << window.filter.directory << '\n';
    if (window.filter.merge)               file << "merge = yes\n";

    for (index = 0; index < JOURNAL_FIELD_COUNT; index ++)
    {
      if ((!window.filter.values[index].empty()) &&
          (Storable(file, fields[index], window.filter.values[index])))
      {
        // Empty stands for any
        file << fields[index] << " = " << window.filter.values[index] << '\n';
      }
    }

    if (window.filter.pid != 0)        file << "pid = " << window.filter.pid << '\n';

    for (const JournalText& text : window.filter.texts)
    {
      if (!Storable(file, "text", text.text))
      {
        // Its options go with it
        continue;
      }

      // Each text of the chain with its options after it
      file << "text = " << text.text << '\n';
      if (text.mode & JOURNAL_TEXT_EXPRESSION)  file << "regex = yes\n";
      if (text.mode & JOURNAL_TEXT_EXCLUDE)     file << "exclude = yes\n";
      if (text.mode & JOURNAL_TEXT_SENSITIVE)   file << "case = yes\n";
    }

    if (!window.filter.since.empty())  file << "since = " << window.filter.since << '\n';
    if (!window.filter.until.empty())  file << "until = " << window.filter.until << '\n';

    for (const std::string& match : window.filter.matches)
    {
      if (Storable(file, "match", match))
      {
        // Raw FIELD=VALUE
        file << "match = " << match << '\n';
      }
    }

    file << "levels = ";

    for (index = 0; index < 8; index ++)
    {
      file << ((window.filter.levels & (1 << index)) ? letters[index] : '-');
    }

    if (window.timeline)
    {
      // Neither colors nor columns of the lines
      file << "\nstep = " << window.step;
      file << "\nscale = " << (window.logarithmic ? "log" : "linear");
      file << "\nbars = " << (window.braille ? "braille" : "blocks");
      file << ((window.filter.columns & JOURNAL_COLUMN_UTC) ? "\nutc = yes" : "");
      file << "\n\n";
      continue;
    }

    file << "\nhighlight = " << window.filter.highlight;
    file << "\ncolumns = ";

    for (index = 0, first = true; index < COLUMN_COUNT; index ++)
    {
      if (window.filter.columns & (1 << index))
      {
        file << (first ? "" : ",") << columns[index];
        first = false;
      }
    }

    file << "\n\n";
  }

  if ((!watches.empty()) || (utc))
  {
    // The engine of the plugins has written them, the plugins read them back
    file << "[watches]\n";

    if (utc)
    {
      file << "utc = yes\n";
    }

    for (const std::string& watch : watches)
    {
      file << "watch = " << watch << '\n';
    }
  }

  return ReplaceFile(path, file.str());
}
