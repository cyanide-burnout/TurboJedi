// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026

#include "Version.h"
#include "JediApplication.h"
#include "JournalLayout.h"
#include "JournalTools.h"
#include "JournalHighlighter.h"
#include "JournalExpression.h"
#include "JediClipboard.h"
#include "JediScript.h"
#include "JediService.h"
#include "JediShadow.h"
#include "JediSettings.h"
#include "JediReport.h"

#include <time.h>
#include <errno.h>
#include <pwd.h>
#include <stdio.h>
#include <locale.h>
#include <langinfo.h>
#include <stdlib.h>
#include <string.h>
#include <getopt.h>
#include <unistd.h>
#include <syslog.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/resource.h>

#include <systemd/sd-id128.h>

#define DEFAULT_HISTORY  1000
#define LAST_LAYOUT      "last.jedi"
#define CONFIG_FOLDER    "/.config"       // Of the home, by XDG without XDG_CONFIG_HOME
#define DATA_FOLDER      "/.local/share"  // Without XDG_DATA_HOME, the bookmarks of the user
#define STATE_FOLDER     "/.local/state"  // Without XDG_STATE_HOME, the last layout
#define UPDATE_SETTINGS  "update.conf"
#define SCREEN_SETTINGS  "screen.conf"
#define CLIPBOARD_FILE   "clipboard.conf"
#define ALLOW_SETTINGS   "allow.conf"
#define PLUGIN_DIRECTORY "plugins"
#define FILE_LIMIT        65536  // Open files the soft limit is raised to at most

static int GetPriorityLevel(const char* value)
{
  static const char* const names[] = { "emerg", "alert", "crit", "err", "warning", "notice", "info", "debug" };

  int level;

  if ((value[0] >= '0') &&
      (value[0] <= '7') &&
      (value[1] == '\0'))
  {
    // Numeric form
    return value[0] - '0';
  }

  for (level = 0; level < 8; level ++)
  {
    if (strcasecmp(value, names[level]) == 0)
    {
      // Symbolic form
      return level;
    }
  }

  return -1;
}

static void SetFilterValue(JournalFilter& filter, int field, const char* name, const std::string& value)
{
  if (filter.values[field].empty())
  {
    // The first one is shown and changed in the Source dialog
    filter.values[field] = value;
    return;
  }

  // Further ones of the same field are joined by OR as raw matches
  filter.matches.push_back(std::string(name) + "=" + value);
}

static void SetTextLocale()
{
  // Messages of the journal are UTF-8 whatever the locale, while Turbo Vision asks the C library for the width
  // of a character and shows the ones it does not know as U+FFFD; sudo leaves the locale out, plain C knows ASCII only
  if ((setlocale(LC_ALL, "") != nullptr) &&
      (strcmp(nl_langinfo(CODESET), "UTF-8") == 0))
  {
    return;
  }

  // Turbo Vision sets the locale from the environment once more, the rest of it stays as given
  setenv((getenv("LC_ALL") != nullptr) ? "LC_ALL" : "LC_CTYPE", "C.UTF-8", 1);
  setlocale(LC_CTYPE, "C.UTF-8");
}

static void WriteTerminal(const char* sequence)
{
  ssize_t length;

  // Straight to the terminal as Turbo Vision writes its own sequences, a title is not worth an error
  length = write(STDOUT_FILENO, sequence, strlen(sequence));
  (void)length;
}

static void RestoreTitle()
{
  // Turbo Vision turns its extensions off when its statics go, that is one more title for tmux, the kept one comes back over it
  WriteTerminal("\x1b[23;2t");
}

// Every window and every watch keeps every file of its journal open, the archives included: a dozen of them over a few
// hundred files go past the usual soft limit of 1024, and sd-journal leaves the files past it out without a word. The
// soft limit goes up to the hard one, not past FILE_LIMIT, which the commands of the plugins take along
static void RaiseFileLimit()
{
  struct rlimit limit;

  if ((getrlimit(RLIMIT_NOFILE, &limit) == 0) &&
      (limit.rlim_cur < std::min<rlim_t>(limit.rlim_max, FILE_LIMIT)))
  {
    limit.rlim_cur = std::min<rlim_t>(limit.rlim_max, FILE_LIMIT);
    setrlimit(RLIMIT_NOFILE, &limit);
  }
}

// The user who has run TurboJedi as root by sudo and the file of theirs in a folder of the home, false without sudo
static bool GetSudoPath(const char* folder, const char* name, uid_t& user, std::string& path)
{
  char* end;
  char buffer[4096];
  const char* value;
  unsigned long number;
  struct passwd entry;
  struct passwd* found;

  value = getenv("SUDO_UID");

  if ((getuid() != 0) ||
      (value == nullptr) ||
      (*value == '\0') ||
      (strspn(value, "0123456789") != strlen(value)))
  {
    return false;
  }

  errno  = 0;
  number = strtoul(value, &end, 10);

  if ((errno != 0) ||
      (number == 0) ||
      (number >= (unsigned long)(uid_t)-1) ||
      (getpwuid_r((uid_t)number, &entry, buffer, sizeof(buffer), &found) != 0) ||
      (found == nullptr))
  {
    return false;
  }

  user = found->pw_uid;
  path = std::string(found->pw_dir) + folder + "/turbojedi/" + name;
  return true;
}

// A file of the process in the directory of XDG by its variable, or in the folder of the home without it; the
// directories made when asked
static std::string GetHomePath(const char* variable, const char* folder, const char* name, bool make)
{
  size_t position;
  const char* home;
  std::string path;

  if ((home = getenv(variable)) != nullptr)    path = std::string(home) + "/turbojedi/";
  else if ((home = getenv("HOME")) != nullptr) path = std::string(home) + folder + "/turbojedi/";
  else                                          return std::string();

  for (position = path.find('/', 1); make && (position != std::string::npos); position = path.find('/', position + 1))
  {
    // Like mkdir -p, existing ones fail harmlessly
    mkdir(path.substr(0, position).c_str(), 0755);
  }

  return path + name;
}

static std::string GetConfigPath(const char* name)
{
  return GetHomePath("XDG_CONFIG_HOME", CONFIG_FOLDER, name, true);
}

// The last layout in the directory of state, moved there from the one of settings, where TurboJedi 0.18 has kept it;
// where it is when it cannot be moved, on another file system for one
static std::string GetLastPath()
{
  std::string path;
  std::string from;
  struct stat status;

  path = GetHomePath("XDG_STATE_HOME", STATE_FOLDER, LAST_LAYOUT, true);
  from = GetHomePath("XDG_CONFIG_HOME", CONFIG_FOLDER, LAST_LAYOUT, false);

  if ((!path.empty()) &&
      (!from.empty()) &&
      (lstat(path.c_str(), &status) != 0) &&
      (errno == ENOENT) &&
      (lstat(from.c_str(), &status) == 0) &&
      (rename(from.c_str(), path.c_str()) != 0) &&
      (lstat(path.c_str(), &status) != 0) &&
      (lstat(from.c_str(), &status) == 0))
  {
    // Not moved, and not by another TurboJedi starting at the same time either
    return from;
  }

  return path;
}

static void PrintUsage(const char* name)
{
  printf("TurboJedi %s, Turbo Journald Interface\n", VERSION);
  printf((REPOSITORY[0] != '\0') ? "Artem Prilutskiy, 2026, " REPOSITORY "\n" : "Artem Prilutskiy, 2026\n");
  printf("\n");
  printf("Usage: %s [options] [FIELD=VALUE ...]\n", name);
  printf("Shows the system journal and follows it, every window asks the journal with a filter of its own\n");
  printf("\n");
  printf("  -t, --identifier ID   entries of SYSLOG_IDENTIFIER (repeatable)\n");
  printf("  -u, --unit UNIT       entries of systemd unit, .service is assumed without a suffix (repeatable)\n");
  printf("  -U, --user USER       entries of user, by name or number (repeatable)\n");
  printf("  -p, --priority LEVEL  entries up to LEVEL: emerg, alert, crit, err, warning, notice, info, debug or 0..7\n");
  printf("  -k, --kernel          kernel messages only\n");
  printf("  -S, --since TIME      entries from TIME on instead of the last ones\n");
  printf("      --until TIME      entries up to TIME, the window stops following then\n");
  printf("  -b, --boot            entries of the current boot only\n");
  printf("  -D, --directory DIR   journal files of DIR instead of the local journal\n");
  printf("  -m, --merge           journals of every machine there are, like journalctl --merge, instead of this one\n");
  printf("  -n, --lines N         history to start with (default %d)\n", DEFAULT_HISTORY);
  printf("  -r, --reverse         newest entries on top, like journalctl --reverse\n");
  printf("  -H, --highlight NAME  rules that paint messages: builtin (default), off, a rule file of grc\n");
  printf("                        such as conf.log, or a path to one\n");
  printf("  -c, --layout FILE     windows of a layout saved by File, Save layout, options are left for new windows then\n");
  printf("      --clipboard-copy COMMAND\n");
  printf("                        command of sh that takes copied lines on its standard input, such as remote-copy.sh\n");
  printf("                        of RemoteClipboard, over $TURBOJEDI_CLIPBOARD_COPY and copy = of clipboard.conf, which\n");
  printf("                        sudo takes of its user and runs as that user; the clipboard of the terminal takes them\n");
  printf("                        when the command fails or does not finish in 3 seconds\n");
  printf("\n");
  printf("The layout of all windows is kept on exit in $XDG_STATE_HOME/turbojedi/%s and comes back on the next start\n", LAST_LAYOUT);
  printf("without a layout and filter options\n");
  printf("\n");
  printf("FIELD=VALUE matches any journal field. Matches of the same field are joined by OR, of different fields by AND\n");
  printf("FIELD!=VALUE leaves out the entries with the value, FIELD=* takes the ones that have the field, FIELD!=* the\n");
  printf("ones that have it not: EXIT_CODE='*' EXIT_CODE!=exited is there and not equal. /text/ shows the entries with the text in\n");
  printf("\"identifier[pid]: message\", !/text/ leaves them out, r after it makes the text a regular expression, c makes\n");
  printf("the case matter: UNIT=foo.service /start/ '!/restart/' _PID!=123, an entry has to pass all of them\n");
  printf("TIME is 2026-10-23 19:00[:00], 2026-10-23, 19:00 (today), now, today, yesterday, tomorrow or relative as\n");
  printf("journalctl takes it: -1h, +30m, \"-1h 30min\", \"5min ago\" (us, ms, s, min, h, d, w, M, y and their longer names)\n");
  printf("Options set the filter of the first window, F4 changes the filter of a window, F7 its journals,\n");
  printf("Ctrl-T its time range, F1 shows all the keys\n");
}

int main(int count, char* const* arguments)
{
  int index;
  int level;
  int result;
  int history;
  bool custom;
  uint64_t stamp;
  std::string value;
  std::string layout;
  std::string clipboard;
  std::string path;
  std::string data;
  std::string kept;
  std::string last;
  std::string screen;
  std::string update;
  bool chosen;
  uid_t runner;
  std::string error;
  JournalText text;
  std::vector<JournalLayout> windows;
  std::vector<std::string> watches;
  bool universal;
  std::vector<std::string> problems;
  sd_id128_t boot;
  JournalFilter filter;
  JediApplication* application;
  char identifier[SD_ID128_STRING_MAX];

  struct option options[] =
  {
    { "identifier",     required_argument, nullptr, 't' },
    { "unit",           required_argument, nullptr, 'u' },
    { "user",           required_argument, nullptr, 'U' },
    { "priority",       required_argument, nullptr, 'p' },
    { "kernel",         no_argument,       nullptr, 'k' },
    { "since",          required_argument, nullptr, 'S' },
    { "until",          required_argument, nullptr, 'T' },
    { "boot",           no_argument,       nullptr, 'b' },
    { "directory",      required_argument, nullptr, 'D' },
    { "layout",         required_argument, nullptr, 'c' },
    { "lines",          required_argument, nullptr, 'n' },
    { "merge",          no_argument,       nullptr, 'm' },
    { "reverse",        no_argument,       nullptr, 'r' },
    { "highlight",      required_argument, nullptr, 'H' },
    { "clipboard-copy", required_argument, nullptr, 'C' },
    { "help",           no_argument,       nullptr, 'h' },
    { nullptr,          0,                 nullptr, 0   }
  };

  history          = DEFAULT_HISTORY;
  custom           = false;
  filter.merge     = false;
  filter.pid       = 0;
  filter.levels    = 0xff;
  filter.columns   = JOURNAL_COLUMN_DEFAULT;
  filter.highlight = JOURNAL_HIGHLIGHT_BUILTIN;

  // The option goes over the environment, an empty one leaves the clipboard of Turbo Vision; clipboard.conf without both
  chosen    = getenv("TURBOJEDI_CLIPBOARD_COPY") != nullptr;
  clipboard = chosen ? getenv("TURBOJEDI_CLIPBOARD_COPY") : "";

  while ((result = getopt_long(count, arguments, "t:u:U:p:kS:bD:c:n:mrH:h", options, nullptr)) > 0)
  {
    // Only the history, the journals to read and the clipboard keep the last layout
    custom |= (result != 'n') && (result != 'D') && (result != 'm') && (result != 'C');

    switch (result)
    {
      case 't':
        SetFilterValue(filter, JOURNAL_FIELD_IDENTIFIER, "SYSLOG_IDENTIFIER", optarg);
        break;

      case 'u':
        value = optarg;
        value = (value.find('.') == std::string::npos) ? (value + ".service") : value;
        SetFilterValue(filter, JOURNAL_FIELD_UNIT, "_SYSTEMD_UNIT", value);
        break;

      case 'U':
        // The first one stays a name for the Source dialog, further ones become raw matches that need the number
        value = filter.values[JOURNAL_FIELD_USER].empty() ? std::string(optarg) : GetJournalUserIdentifier(optarg);
        SetFilterValue(filter, JOURNAL_FIELD_USER, "_UID", value.empty() ? std::string("-") : value);
        break;

      case 'S':
      case 'T':
        if (!ParseJournalTime(optarg, &stamp))
        {
          fprintf(stderr, "Unknown time %s\n", optarg);
          return EXIT_FAILURE;
        }
        ((result == 'S') ? filter.since : filter.until) = optarg;
        break;

      case 'p':
        if ((level = GetPriorityLevel(optarg)) < 0)
        {
          fprintf(stderr, "Unknown priority %s\n", optarg);
          return EXIT_FAILURE;
        }
        filter.levels = (2 << level) - 1;
        break;

      case 'k':
        SetFilterValue(filter, JOURNAL_FIELD_TRANSPORT, "_TRANSPORT", "kernel");
        break;

      case 'b':
        if (sd_id128_get_boot(&boot) >= 0)
        {
          sd_id128_to_string(boot, identifier);
          SetFilterValue(filter, JOURNAL_FIELD_BOOT, "_BOOT_ID", identifier);
        }
        break;

      case 'D':
        filter.directory = optarg;
        break;

      case 'c':
        layout = optarg;
        break;

      case 'm':
        filter.merge = true;
        break;

      case 'r':
        filter.columns |= JOURNAL_COLUMN_REVERSE;
        break;

      case 'n':
        history = atoi(optarg);
        break;

      case 'C':
        clipboard = optarg;
        chosen    = true;
        break;

      case 'H':
        if ((strcmp(optarg, JOURNAL_HIGHLIGHT_OFF) != 0) &&
            (JournalHighlighter::get(optarg, &error) == nullptr))
        {
          fprintf(stderr, "Cannot read the rules, %s\n", error.c_str());
          return EXIT_FAILURE;
        }
        filter.highlight = optarg;
        break;

      default:
        PrintUsage(arguments[0]);
        return (result == 'h') ? EXIT_SUCCESS : EXIT_FAILURE;
    }
  }

  for (index = optind; index < count; index ++)
  {
    if (ParseJournalText(arguments[index], text))
    {
      // /text/ and !/text/ the way a title writes them
      if ((text.mode & JOURNAL_TEXT_EXPRESSION) &&
          (!JournalExpression().compile(text.text, !(text.mode & JOURNAL_TEXT_SENSITIVE), &error)))
      {
        fprintf(stderr, "%s is a broken regular expression: %s\n", arguments[index], error.c_str());
        return EXIT_FAILURE;
      }

      filter.texts.push_back(text);
      custom = true;
      continue;
    }

    if (!CheckJournalMatch(arguments[index]))
    {
      fprintf(stderr, "%s is not a FIELD=VALUE, FIELD!=VALUE, /text/ or !/text/\n", arguments[index]);
      return EXIT_FAILURE;
    }

    filter.matches.push_back(arguments[index]);
    custom = true;
  }

  if ((!layout.empty()) &&
      (!LoadJournalLayout(layout, windows, watches, universal, error)))
  {
    // The last layout falls back to a window of the options, a given one has to be right
    fprintf(stderr, "Cannot read a layout from %s, %s\n", layout.c_str(), error.c_str());
    return EXIT_FAILURE;
  }

  if ((isatty(STDIN_FILENO)  == 0) ||
      (isatty(STDOUT_FILENO) == 0))
  {
    fprintf(stderr, "TurboJedi needs a terminal\n");
    return EXIT_FAILURE;
  }

  last   = GetLastPath();
  layout = (layout.empty() && !custom) ? last : layout;

  if ((!layout.empty()) &&
      (layout == last) &&
      (access(last.c_str(), R_OK) == 0) &&
      (!LoadJournalLayout(last, windows, watches, universal, error)) &&
      (error != LAYOUT_EMPTY))
  {
    // The exit would write over a last layout that cannot be read, it is kept beside for the user to mend
    path = last + ".bad";
    problems.push_back((rename(last.c_str(), path.c_str()) == 0) ?
      "The last layout cannot be read, " + error + ", it is kept in " + path :
      "The last layout cannot be read, " + error + ", the exit writes over it");
    layout.clear();
  }

  SetTextLocale();
  RaiseFileLimit();

  runner = 0;

  if ((!chosen) &&
      (GetSudoPath(CONFIG_FOLDER, CLIPBOARD_FILE, runner, path)) &&
      (ReadClipboardCommand(path, runner, clipboard)))
  {
    // The command of the user of sudo runs as that user, root never runs what a user has written
    chosen = true;
  }
  else if (!chosen)
  {
    runner = 0;
    ReadClipboardCommand(GetConfigPath(CLIPBOARD_FILE), getuid(), clipboard);
  }

  SetClipboardCommand(clipboard, runner);

  // Whether the terminal takes the states of the watches, asked while its answers are not keys of Turbo Vision yet
  DetectReports();

  // The title of the terminal is kept to be given back after the statics of Turbo Vision made with the application
  WriteTerminal("\x1b[22;2t");
  atexit(RestoreTitle);

  // What TurboJedi and its plugins write by themselves is of the user of sudo, root asks nothing that user has answered
  // already; known before the plugins load, settings() of theirs reads it then
  if (GetSudoPath(CONFIG_FOLDER, SCREEN_SETTINGS, runner, screen) &&
      GetSudoPath(CONFIG_FOLDER, UPDATE_SETTINGS, runner, update) &&
      GetSudoPath(CONFIG_FOLDER, "", runner, path) &&
      GetSudoPath(DATA_FOLDER, "", runner, data) &&
      GetSudoPath(STATE_FOLDER, "", runner, kept))
  {
    SetSettingsUser(runner);
    SetSettingsDirectory(path, data, kept);
  }
  else
  {
    screen = GetConfigPath(SCREEN_SETTINGS);
    update = GetConfigPath(UPDATE_SETTINGS);
    SetSettingsDirectory(GetConfigPath(""),
      GetHomePath("XDG_DATA_HOME", DATA_FOLDER, "", false),
      GetHomePath("XDG_STATE_HOME", STATE_FOLDER, "", false));
  }

  // Plugins are run before the windows, their problems are told once the windows are up
  LoadPlugins(GetConfigPath(PLUGIN_DIRECTORY), problems);

  // Shadows of the windows are the user's, whatever layout or command line comes
  LoadJediShadow(screen);

  application = new JediApplication(filter, history, layout, update);

  // The programming interface on the system bus, for agents through turbojedi-mcp.py; without the bus or its policy none
  OpenService(GetConfigPath(ALLOW_SETTINGS), problems);
  application->tell(problems);

  // Journals of sshfs and NFS may lose their files under the mapping, the windows open them again instead of a crash;
  // after Turbo Vision has set its handlers, other faults go on to them
  SetJournalFaultHandler();

  // Turbo Vision has probed the terminal for far2l extensions, tmux takes the probe for a title, ours goes after it
  WriteTerminal("\x1b]2;TurboJedi\x07");

  application->run();

  // Rex keeps the watches done and failed after the end of a program, they are of this run alone
  ClearReports();

  if (!last.empty())
  {
    // Next start goes on from here
    application->save(last);
  }

  CloseService();
  TObject::destroy(application);
  ClosePlugins();

  return EXIT_SUCCESS;
}
