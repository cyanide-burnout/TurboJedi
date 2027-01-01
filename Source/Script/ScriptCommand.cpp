// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

// Interface of Lua: execute(), log(), append(), regex(), matches(), which(), quote(), settings(), where(), lock(), sudo()
// and date()

#include "ScriptPrivate.h"

#define CAPTURE_TIMEOUT    30   // Seconds execute() of mode capture waits by default
#define EXPRESSION_LIMIT   64   // Compiled patterns kept for the next calls
#define LOCK_ATTEMPTS      8    // Times lock() takes a file anew that has been replaced meanwhile

std::map<std::string, JournalExpression> expressions;

static JournalExpression* GetExpression(lua_State* state, int index, int options, std::string& error)
{
  bool caseless;
  std::string key;
  std::string pattern;
  std::string flags;
  JournalExpression expression;
  std::map<std::string, JournalExpression>::iterator place;

  if (!GetString(state, index, pattern))
  {
    error = "the pattern is not a string";
    return nullptr;
  }

  GetString(state, options, flags);

  caseless = (flags.find('i') != std::string::npos);
  key      = (caseless ? "i:" : "-:") + pattern;
  place    = expressions.find(key);

  if (place != expressions.end())
  {
    return &place->second;
  }

  if (!expression.compile(pattern, caseless, &error))
  {
    return nullptr;
  }

  if (expressions.size() >= EXPRESSION_LIMIT)
  {
    // Patterns are few, made anew they cost a compilation
    expressions.clear();
  }

  return &expressions.emplace(key, std::move(expression)).first->second;
}

// Groups of a match: [0] the match, [1] and on the groups, named ones under their names as well
static void PushMatch(lua_State* state, const std::string& text, const std::vector<std::pair<size_t, size_t>>& groups, const std::vector<std::string>& names)
{
  size_t index;

  lua_createtable(state, groups.size(), names.size());

  for (index = 0; index < groups.size(); index ++)
  {
    if (groups[index].first == std::string::npos)
    {
      // Has not taken part
      continue;
    }

    lua_pushlstring(state, text.data() + groups[index].first, groups[index].second - groups[index].first);

    if ((index < names.size()) &&
        (!names[index].empty()))
    {
      lua_pushvalue(state, -1);
      lua_setfield(state, -3, names[index].c_str());
    }

    lua_rawseti(state, -2, index);
  }
}

// log(text, options): a line of the console with the plugin; { problem = true } leaves it unread
int LogText(lua_State* state)
{
  std::string text;

  if (!GetString(state, 1, text))
  {
    return Fail(state, "log() takes a text");
  }

  LogConsole(plugin.empty() ? std::string("lua") : plugin, text, GetFlag(state, 2, "problem"));
  return 0;
}

// append(path, text): the text at the end of a file of the process alone, made with 0600; nil and why when it is not
// one: a link, not a file, of another owner, or readable or writable by others. What a plugin keeps of the journal stays
// with its user, root included
int AppendText(lua_State* state)
{
  int handle;
  size_t length;
  ssize_t written;
  const char* text;
  std::string path;
  std::string reason;
  struct stat status;

  if ((!GetString(state, 1, path)) ||
      (lua_type(state, 2) != LUA_TSTRING))
  {
    return Fail(state, "append() takes a path and a text");
  }

  text = lua_tolstring(state, 2, &length);

  if ((handle = open(path.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600)) < 0)
  {
    reason = strerror(errno);
  }
  else if ((fstat(handle, &status) < 0) ||
           (!S_ISREG(status.st_mode)))
  {
    reason = "not a regular file";
  }
  else if (status.st_uid != geteuid())
  {
    reason = "of another owner";
  }
  else if ((status.st_mode & 077) != 0)
  {
    reason = "open to others, chmod 600 it";
  }
  else
  {
    for (size_t done = 0; done < length; )
    {
      if (((written = write(handle, text + done, length - done)) < 0) &&
          (errno == EINTR))
      {
        // A signal has come before anything has been written
        continue;
      }

      if (written <= 0)
      {
        // Nothing written would be written forever
        reason = (written < 0) ? strerror(errno) : "nothing could be written";
        break;
      }

      done += written;
    }
  }

  if (handle >= 0)
  {
    close(handle);
  }

  if (!reason.empty())
  {
    lua_pushnil(state);
    lua_pushstring(state, reason.c_str());
    return 2;
  }

  lua_pushboolean(state, 1);
  return 1;
}

static void PushOutcome(lua_State* state, const JediOutcome& outcome)
{
  lua_pushstring(state, outcome.how.c_str());

  if (outcome.how == "error") lua_pushlstring(state, outcome.text.data(), outcome.text.size());
  else if (outcome.how == "cancel") lua_pushnil(state);
  else lua_pushinteger(state, outcome.code);
}

// execute(argv, options): mode tells where the output goes and whether the plugin waits, how and code come first in
// every one, 'error' and the reason when the command has not started
int Execute(lua_State* state)
{
  int timeout;
  double seconds;
  std::string mode;
  std::string output;
  std::string errors;
  std::string failure;
  JediOutcome outcome;
  std::vector<std::string> arguments;

  if (!GetArguments(state, 1, arguments))
  {
    return Fail(state, "execute() takes a list of the command and its arguments");
  }

  if ((lua_gettop(state) >= 2) &&
      (!lua_isnil(state, 2)) &&
      (lua_type(state, 2) != LUA_TTABLE))
  {
    return Fail(state, "execute() takes a table of options after the command");
  }

  if (!GetOption(state, 2, "mode", mode))
  {
    // Nothing shown, nothing waited for
    mode = "background";
  }

  if ((mode == "background") ||
      (mode == "window"))
  {
    // Started and left: background tells only an end other than exit 0, window shows the output as it comes
    if (!((mode == "background") ? RunBackground(arguments, failure) : OpenOutput(arguments, failure)))
    {
      lua_pushliteral(state, "error");
      lua_pushlstring(state, failure.data(), failure.size());
      return 2;
    }

    lua_pushliteral(state, "started");
    return 1;
  }

  if (mode == "terminal")
  {
    PushOutcome(state, RunTerminal(arguments));
    return 2;
  }

  if (mode != "capture")
  {
    return Fail(state, "mode of execute() is background, window, terminal or capture");
  }

  timeout = CAPTURE_TIMEOUT;

  if (lua_type(state, 2) == LUA_TTABLE)
  {
    lua_pushliteral(state, "timeout");

    if (lua_rawget(state, 2) == LUA_TNUMBER)
    {
      // Seconds, zero waits for as long as it takes, a part of one is a whole one
      seconds = ceil(lua_tonumber(state, -1));
      timeout = (seconds > 0) ? (int)std::min<double>(seconds, INT_MAX) : 0;
    }

    lua_pop(state, 1);
  }

  outcome = CaptureCommand(arguments, timeout, output, errors);

  PushOutcome(state, outcome);

  if (outcome.how == "error") lua_pushnil(state);
  else                        lua_pushlstring(state, output.data(), output.size());

  if (errors.empty()) lua_pushnil(state);
  else                lua_pushlstring(state, errors.data(), errors.size());

  return 4;
}

int Quote(lua_State* state)
{
  std::string line;
  std::vector<std::string> arguments;

  if (!GetArguments(state, 1, arguments))
  {
    return Fail(state, "quote() takes a list of the command and its arguments");
  }

  line = QuoteArguments(arguments);
  lua_pushlstring(state, line.data(), line.size());
  return 1;
}

int Match(lua_State* state)
{
  std::string text;
  std::string error;
  JournalExpression* expression;
  std::vector<std::pair<size_t, size_t>> groups;

  if (!GetString(state, 1, text))
  {
    // A field the entry does not have
    lua_pushnil(state);
    return 1;
  }

  if ((expression = GetExpression(state, 2, 3, error)) == nullptr)
  {
    return Fail(state, "regex(): %s", error.c_str());
  }

  if (!expression->search(text, 0, groups))
  {
    lua_pushnil(state);
    return 1;
  }

  PushMatch(state, text, groups, expression->names());
  return 1;
}

static int NextMatch(lua_State* state)
{
  size_t offset;
  std::string text;
  std::string error;
  JournalExpression* expression;
  std::vector<std::pair<size_t, size_t>> groups;

  // Up values: the text, the pattern, the flags and where the search goes on
  if ((!GetString(state, lua_upvalueindex(1), text)) ||
      (lua_type(state, lua_upvalueindex(4)) != LUA_TNUMBER))
  {
    lua_pushnil(state);
    return 1;
  }

  offset = lua_tointeger(state, lua_upvalueindex(4));

  if ((expression = GetExpression(state, lua_upvalueindex(2), lua_upvalueindex(3), error)) == nullptr)
  {
    return Fail(state, "matches(): %s", error.c_str());
  }

  if ((offset > text.size()) ||
      (!expression->search(text, offset, groups)))
  {
    // Over, the next call says so again
    lua_pushnil(state);
    lua_replace(state, lua_upvalueindex(4));
    lua_pushnil(state);
    return 1;
  }

  lua_pushinteger(state, JournalExpression::advance(text, groups[0].first, groups[0].second));
  lua_replace(state, lua_upvalueindex(4));
  PushMatch(state, text, groups, expression->names());
  return 1;
}

int Matches(lua_State* state)
{
  std::string error;

  // The flags may be left out, what is pushed must not take their place
  lua_settop(state, 3);

  if (GetExpression(state, 2, 3, error) == nullptr)
  {
    return Fail(state, "matches(): %s", error.c_str());
  }

  // Without a text the loop goes round no time
  lua_pushvalue(state, 1);
  lua_pushvalue(state, 2);
  lua_pushvalue(state, 3);
  lua_pushinteger(state, 0);
  lua_pushcclosure(state, Call<NextMatch, PHASE_ANY>, 4);
  return 1;
}

int Which(lua_State* state)
{
  size_t start;
  size_t end;
  std::string name;
  std::string path;
  std::string list;
  struct stat status;

  if ((!GetString(state, 1, name)) ||
      (name.empty()))
  {
    return Fail(state, "which() takes the name of a program");
  }

  list = (getenv("PATH") != nullptr) ? getenv("PATH") : "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin";

  for (start = 0; start <= list.size(); start = end + 1)
  {
    end  = std::min(list.find(':', start), list.size());
    path = (name.find('/') != std::string::npos) ? name : (((end > start) ? list.substr(start, end - start) : std::string(".")) + "/" + name);

    if ((stat(path.c_str(), &status) == 0) &&
        (S_ISREG(status.st_mode)) &&
        (access(path.c_str(), X_OK) == 0))
    {
      lua_pushlstring(state, path.data(), path.size());
      return 1;
    }

    if (name.find('/') != std::string::npos)
    {
      // A path is not looked for
      break;
    }
  }

  lua_pushnil(state);
  return 1;
}

// Time

// utc(): whether the user wants the times of the watches in UTC
int GetUniversal(lua_State* state)
{
  lua_pushboolean(state, universal);
  return 1;
}

// settings(name, text, options): a file of the plugin among the ones TurboJedi writes by itself, ~/.config/turbojedi/name,
// with { data = true } ~/.local/share/turbojedi/name, with { state = true } ~/.local/state/turbojedi/name, under sudo the one of the user of sudo, read and written as that
// user. Without the text, its text or nil; with it, the file replaced whole, true or nil and why
int Settings(lua_State* state)
{
  FILE* file;
  size_t length;
  std::string text;
  std::string path;
  char buffer[4096];

  if ((!lua_isnoneornil(state, 2)) &&
      (!GetString(state, 2, text)))
  {
    return Fail(state, "settings() takes a text after the name");
  }

  if ((!lua_isnoneornil(state, 3)) &&
      (lua_type(state, 3) != LUA_TTABLE))
  {
    return Fail(state, "settings() takes a table of options after the text");
  }

  if (GetPluginPath(state, 1, 3, "settings()", path) < 0)
  {
    return -1;
  }

  if (lua_isnoneornil(state, 2))
  {
    if ((path.empty()) ||
        ((file = OpenSettings(path)) == nullptr))
    {
      lua_pushnil(state);
      return 1;
    }

    while ((length = fread(buffer, 1, sizeof(buffer), file)) > 0)
    {
      text.append(buffer, length);
    }

    fclose(file);
    lua_pushlstring(state, text.data(), text.size());
    return 1;
  }

  // { private = true }: the file of the user alone, 0600, a base of the bookmarks for one
  if (!SaveSettings(path, text, GetFlag(state, 3, "private") ? 0600 : 0644))
  {
    lua_pushnil(state);
    lua_pushstring(state, path.empty() ? "there is no directory of settings, HOME is not set" : (path + " cannot be written").c_str());
    return 2;
  }

  lua_pushboolean(state, true);
  return 1;
}

// The path of the file of a plugin by its name and options, as settings() takes them: ~/.config/turbojedi/name, with
// { data = true } ~/.local/share/turbojedi/name, with { state = true } ~/.local/state/turbojedi/name, under sudo the
// ones of the user of sudo; empty without a directory, -1 with the error on the stack for a name that is not one
int GetPluginPath(lua_State* state, int index, int options, const char* function, std::string& path)
{
  std::string name;

  if ((!GetString(state, index, name)) ||
      (name.empty()) ||
      (name[0] == '.') ||
      (name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") != std::string::npos))
  {
    return Fail(state, "%s takes the name of a file, letters, digits, dots, dashes and underscores", function);
  }

  path = GetFlag(state, options, "data") ? GetDataPath(name) : (GetFlag(state, options, "state") ? GetStatePath(name) : GetSettingsPath(name));
  return 0;
}

// where(name, options): the path of the file settings() reads and writes by that name and options, under sudo the one of
// the user of sudo, nil without a directory; for a plugin that keeps a file of its own another way, a base of SQLite
int Where(lua_State* state)
{
  std::string path;

  if ((!lua_isnoneornil(state, 2)) &&
      (lua_type(state, 2) != LUA_TTABLE))
  {
    return Fail(state, "where() takes a table of options after the name");
  }

  if (GetPluginPath(state, 1, 2, "where()", path) < 0)
  {
    return -1;
  }

  if (path.empty()) lua_pushnil(state);
  else              lua_pushlstring(state, path.data(), path.size());

  return 1;
}

// lock(name, options): the file settings() reads and writes by that name and options taken by this process alone, as
// flock() takes it, for a file several runs of TurboJedi keep up to date, tokens of a service that change when they are
// renewed: a lock, or nil and 'busy' while another process holds it, nil and why when it cannot be taken. The file has to
// be there; one replaced meanwhile, as settings() writes it, is taken anew. lock:unlock() lets it go, so do the end of the
// plugins and the lock forgotten by the plugin. It waits for nothing, a plugin that finds it busy tries again later or
// waits for the file by notify()
std::map<int, int> locks;

int Lock(lua_State* state)
{
  int handle;
  int error;
  std::string path;
  struct stat held;
  struct stat named;

  if ((!lua_isnoneornil(state, 2)) &&
      (lua_type(state, 2) != LUA_TTABLE))
  {
    return Fail(state, "lock() takes a table of options after the name");
  }

  if (GetPluginPath(state, 1, 2, "lock()", path) < 0)
  {
    return -1;
  }

  for (int attempt = 0; attempt < LOCK_ATTEMPTS; attempt ++)
  {
    if (path.empty() ||
        ((handle = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC)) < 0))
    {
      lua_pushnil(state);
      lua_pushstring(state, path.empty() ? "there is no directory of settings, HOME is not set" : (path + " cannot be opened, " + strerror(errno)).c_str());
      return 2;
    }

    if (flock(handle, LOCK_EX | LOCK_NB) != 0)
    {
      error = errno;
      close(handle);
      lua_pushnil(state);
      lua_pushstring(state, ((error == EWOULDBLOCK) || (error == EAGAIN)) ? "busy" : (path + " cannot be locked, " + strerror(error)).c_str());
      return 2;
    }

    if ((fstat(handle, &held) == 0) &&
        (stat(path.c_str(), &named) == 0) &&
        (held.st_dev == named.st_dev) &&
        (held.st_ino == named.st_ino))
    {
      locks[++ serial] = handle;
      PushHandle(state, serial, LOCK);
      return 1;
    }

    // Replaced by the one that has held it: the lock of the file gone guards nothing
    close(handle);
  }

  lua_pushnil(state);
  lua_pushstring(state, (path + " keeps being replaced").c_str());
  return 2;
}

int Unlock(lua_State* state)
{
  std::map<int, int>::iterator lock;

  if ((lock = locks.find(GetHandle(state))) != locks.end())
  {
    close(lock->second);
    locks.erase(lock);
  }

  return 0;
}

void CloseLocks()
{
  for (const std::pair<const int, int>& lock : locks)
  {
    close(lock.second);
  }

  locks.clear();
}

// list(path, pattern): the names of the files of a directory, sorted, the ones a pattern of the shell takes when it is
// given, *.conf for one; neither folders nor names beginning with a dot. Empty when there is no such directory, nil and
// why when it cannot be read; for files of settings a package or an installer drops beside the one of the user
int ListFiles(lua_State* state)
{
  int index;
  DIR* folder;
  std::string path;
  std::string pattern;
  struct dirent* item;
  struct stat status;
  std::vector<std::string> names;

  if ((!GetString(state, 1, path)) ||
      (path.empty()))
  {
    return Fail(state, "list() takes the path of a directory");
  }

  if ((!lua_isnoneornil(state, 2)) &&
      (!GetString(state, 2, pattern)))
  {
    return Fail(state, "list() takes a pattern of the shell after the path, *.conf for one");
  }

  if ((folder = opendir(path.c_str())) == nullptr)
  {
    if (errno == ENOENT)
    {
      // Nothing dropped there
      lua_createtable(state, 0, 0);
      return 1;
    }

    lua_pushnil(state);
    lua_pushfstring(state, "%s cannot be read, %s", path.c_str(), strerror(errno));
    return 2;
  }

  while ((item = readdir(folder)) != nullptr)
  {
    if ((item->d_name[0] != '.') &&
        ((pattern.empty()) || (fnmatch(pattern.c_str(), item->d_name, 0) == 0)) &&
        (stat((path + "/" + item->d_name).c_str(), &status) == 0) &&
        (S_ISREG(status.st_mode)))
    {
      // A file, or a link to one
      names.push_back(item->d_name);
    }
  }

  closedir(folder);
  std::sort(names.begin(), names.end());
  lua_createtable(state, (int)names.size(), 0);

  for (index = 0; index < (int)names.size(); index ++)
  {
    lua_pushlstring(state, names[index].data(), names[index].size());
    lua_rawseti(state, -2, index + 1);
  }

  return 1;
}

// sudo(): the user who has run TurboJedi as root by sudo, { name, uid, home }, nil otherwise; the system tells the home,
// the passwd file or a directory service, for a plugin to read a file of settings of that user
int GetSudoUser(lua_State* state)
{
  char* end;
  char buffer[4096];
  const char* value;
  unsigned long uid;
  struct passwd entry;
  struct passwd* user;

  value = getenv("SUDO_UID");

  if ((getuid() != 0) ||
      (value == nullptr) ||
      (*value == '\0') ||
      (strspn(value, "0123456789") != strlen(value)))
  {
    lua_pushnil(state);
    return 1;
  }

  errno = 0;
  uid   = strtoul(value, &end, 10);

  if ((errno != 0) ||
      (uid == 0) ||
      (uid >= (unsigned long)(uid_t)-1) ||
      (getpwuid_r((uid_t)uid, &entry, buffer, sizeof(buffer), &user) != 0) ||
      (user == nullptr))
  {
    lua_pushnil(state);
    return 1;
  }

  lua_createtable(state, 0, 3);
  lua_pushstring(state, user->pw_name);
  lua_setfield(state, -2, "name");
  lua_pushinteger(state, user->pw_uid);
  lua_setfield(state, -2, "uid");
  lua_pushstring(state, user->pw_dir);
  lua_setfield(state, -2, "home");
  return 1;
}

// date(format, time): os.date() in the zone the user has chosen for the watches, ! in front of the format forces UTC
int FormatDate(lua_State* state)
{
  int whole;
  bool utc;
  time_t moment;
  struct tm parts;
  std::string format;
  char buffer[512];

  format = "%c";

  if ((!lua_isnoneornil(state, 1)) &&
      (!GetString(state, 1, format)))
  {
    return Fail(state, "date() takes a format of strftime");
  }

  utc    = universal || ((!format.empty()) && (format[0] == '!'));
  format = ((!format.empty()) && (format[0] == '!')) ? format.substr(1) : format;
  moment = time(nullptr);

  if (!format.empty() && (format[0] == '*'))
  {
    return Fail(state, "date() takes a format of strftime, os.date() makes the table of *t");
  }

  if (!lua_isnoneornil(state, 2))
  {
    moment = lua_tointegerx(state, 2, &whole);

    if (!whole)
    {
      return Fail(state, "date() takes whole seconds after the format");
    }
  }

  if (((utc ? gmtime_r(&moment, &parts) : localtime_r(&moment, &parts)) == nullptr) ||
      ((strftime(buffer, sizeof(buffer), format.c_str(), &parts) == 0) && (!format.empty())))
  {
    return Fail(state, "date() cannot make the time of %s", format.c_str());
  }

  lua_pushstring(state, format.empty() ? "" : buffer);
  return 1;
}
