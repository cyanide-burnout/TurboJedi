#ifndef SCRIPTPRIVATE_H
#define SCRIPTPRIVATE_H

// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

// What the parts of the interface of Lua share: the state, the phase of a call, what it is made of, and the
// functions one part has of another. JediScript.h is the interface for the rest of TurboJedi

#define Uses_TProgram
#define Uses_TDeskTop
#define Uses_TMenuItem
#define Uses_TMenu
#define Uses_TKeys
#define Uses_TEvent
#include <tvision/tv.h>

#include "Version.h"
#include "JediScript.h"
#include "JediProcess.h"
#include "JediFetch.h"
#include "JediDBus.h"
#include "ActionDialogs.h"
#include "JediClipboard.h"
#include "JediSettings.h"
#include "JournalExpression.h"
#include "JournalView.h"
#include "JournalQuery.h"
#include "JournalWatch.h"
#include "ScriptNotation.h"
#include "Commands.h"

extern "C"
{
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}

// lua-cjson of Import, built with TurboJedi
extern "C" int luaopen_cjson(lua_State* state);
extern "C" int luaopen_cjson_safe(lua_State* state);
extern "C" int luaopen_lsqlite3(lua_State* state);

#if (LUA_VERSION_NUM < 504) || (LUA_VERSION_NUM > 505)
#error "Plugins are written for Lua 5.4 and 5.5"
#endif

#include <grp.h>
#include <math.h>
#include <ctype.h>
#include <poll.h>
#include <errno.h>
#include <limits.h>
#include <dirent.h>
#include <fnmatch.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <pwd.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <sys/inotify.h>

#include <map>
#include <set>
#include <memory>
#include <algorithm>

#define PHASE_ANY     -1
#define PHASE_IDLE    0
#define PHASE_LOAD    1  // The files run, handlers are registered
#define PHASE_MENU    2  // Handlers add items to the menu
#define PHASE_ACTION  4  // The chosen item runs
#define PHASE_EVENT   8   // A callback of poll(), timeout() or fetch() runs
#define PHASE_ENTRY   16  // A callback of watch() runs, with an entry or a gap
#define PHASE_RESTORE 32  // A function of on('restore') runs for a watch of a layout
#define PHASE_LINE    64  // The action of a line of a watch runs: an action of the journal the watch has been made in
#define PHASE_DO      (PHASE_ACTION | PHASE_EVENT | PHASE_ENTRY | PHASE_LINE)                                // Dialogs and commands
#define PHASE_WATCH   (PHASE_LOAD | PHASE_ACTION | PHASE_EVENT | PHASE_ENTRY | PHASE_LINE | PHASE_RESTORE)  // Watches and timers are set
#define PHASE_READ    (PHASE_MENU | PHASE_ACTION | PHASE_LINE)                                               // The journal is read for the plugin
#define PHASE_MARK    (PHASE_ACTION | PHASE_ENTRY | PHASE_LINE)                                              // Lines are marked in a window
#define PHASE_FIELD   (PHASE_LOAD | PHASE_ACTION | PHASE_LINE)                                               // The values of a field are read, not while the menu waits
#define PHASE_OPEN    (PHASE_ACTION | PHASE_LINE)                                                            // A window is opened

#define FETCH_STEP         20      // Milliseconds it is waited for between the events of its dialog

#define POLLER    "TurboJedi.poller"   // Of poll()
#define WATCHER   "TurboJedi.watch"    // Of watch()
#define TIMER     "TurboJedi.timer"
#define FETCH     "TurboJedi.fetch"
#define DBUS      "TurboJedi.dbus"
#define LOCK      "TurboJedi.lock"     // Of lock()
#define NOTICE    "TurboJedi.notice"   // Of notify()

#define HANDLERS  "TurboJedi.handlers"  // Functions of on('actions')
#define NAMES     "TurboJedi.names"     // Of the plugin of every handler, by the same index
#define METHODS   "TurboJedi.methods"   // Tables of the functions of on('invoke') by the names of their plugins
#define MENU      "TurboJedi.menu"      // The metatable of the menu a handler gets
#define MENUS     "TurboJedi.menus"     // Items of the Plugins menu by on('menu'): the title, the plugin, the function and its values
#define RESTORERS "TurboJedi.restorers" // Functions of on('restore') by the names of their plugins

#define ACTIONS   "TurboJedi.actions"   // Tables of the actions of the lines of a watch by its number, by the numbers of the lines

// A descriptor a plugin watches, a timer it has set: the callback in the registry of Lua, the plugin for its errors; pending
// when it is due and waits for no dialog being open
struct Watch
{
  int handle;
  short events;
  short revents;
  int callback;
  std::string plugin;
  bool pending;
};

struct Timer
{
  int64_t due;
  int64_t period;  // Milliseconds of a periodic one, zero for one shot
  int callback;
  std::string plugin;
  bool pending;
};

// A file a plugin waits for the changes of, by notify(): inotify of its directory, the name of the file there
struct Notice
{
  int handle;
  std::string name;
  int callback;
  std::string plugin;
  bool pending;
};

// A request of fetch() with a callback, its transfer goes by the same number
struct Request
{
  int callback;
  std::string plugin;
};

// Errors of Lua leave a function by longjmp(), the system Lua is built as C: a function of the interface is a body that
// gives -1 with the message on the stack instead of raising it, Call raises it once the body has returned and no object
// of C++ is left there to destroy

typedef int (*Body)(lua_State* state);

extern lua_State* state;
extern int phase;
extern std::string plugin;  // Name of the plugin being loaded
extern JournalView* origin; // Window the menu has been opened in, for open(), find(), seek() and query(); of the watch in its callbacks
extern const JournalFilter* basis;  // What open() and query() of an item of the Plugins menu start from when no window is open
extern int64_t deadline;    // Of the queries of the handlers making the menu, shared by all of them
extern size_t budget;       // Entries they may look at yet
extern int64_t invoked;     // Milliseconds of CLOCK_MONOTONIC a method of Invoke() has until, its queries stop there; zero outside one
extern std::map<int, Timer> timers;
extern std::map<int, Watch> watches;
extern std::map<int, Request> requests;
extern std::map<int, Notice> notices;
extern std::map<int, int> locks;            // Descriptors of lock() by the numbers of their handles
extern std::map<int, Request> invocations;  // Calls of dbus() with a callback, their calls go by the same number
extern std::map<int, std::unique_ptr<JournalWatch>> journals;  // Of watch(), by the same numbers
extern int watching;      // The watch whose callback runs, zero outside
extern int dispatching;   // Rounds of events going on, nested by the dialogs of callbacks
extern bool universal;    // Times of the watches and of date() are of UTC, not of the local zone
extern bool changed;      // Watches have changed, their windows and the status line are told
extern int serial;
extern std::map<std::string, JournalExpression> expressions;
extern std::map<std::pair<std::string, std::string>, PluginMethod> descriptions;  // Of on('invoke') by plugin and name

// Numbers of the handles of a plugin
template <typename Item> static std::vector<int> FindPluginHandles(const std::map<int, Item>& items, const std::string& name)
{
  std::vector<int> numbers;

  for (const std::pair<const int, Item>& item : items)
  {
    if (item.second.plugin == name) numbers.push_back(item.first);
  }

  return numbers;
}

// What a plugin that has failed to load has set so far goes with it
void ForgetPluginEvents(const std::string& name);
void ForgetPluginCalls(const std::string& name);
void ForgetPluginWatches(const std::string& name);

int Fail(lua_State* state, const char* format, ...);
int Trace(lua_State* state);
std::string GetError(lua_State* state);
bool GetString(lua_State* state, int index, std::string& value);
bool GetArguments(lua_State* state, int index, std::vector<std::string>& arguments);
int LogText(lua_State* state);
int AppendText(lua_State* state);
int ShowMessage(lua_State* state);
int AskConfirm(lua_State* state);
int AskInput(lua_State* state);
int AskChoice(lua_State* state);
int AskPopup(lua_State* state);
int Copy(lua_State* state);
int Execute(lua_State* state);
bool GetOption(lua_State* state, int index, const char* name, std::string& value);
bool GetFlag(lua_State* state, int index, const char* name);
bool MakeFilter(lua_State* state, int index, const JournalFilter& base, JournalFilter& filter, std::string& error);
int Open(lua_State* state);
int Query(lua_State* state);
int Unique(lua_State* state);
int Find(lua_State* state);
int Seek(lua_State* state);
JournalWatch* FindJournalWatch(int number);
JournalView* OpenWatchWindow(JournalWatch* watch);
int Mark(lua_State* state);
int Quote(lua_State* state);
int Match(lua_State* state);
int Matches(lua_State* state);
int Which(lua_State* state);
int KeepCallback(lua_State* state, int function, int first);
void PushHandle(lua_State* state, int number, const char* kind);
int GetHandle(lua_State* state);
int AddWatch(lua_State* state);
int UpdateWatch(lua_State* state);
int RemoveWatch(lua_State* state);
int AddTimer(lua_State* state);
int CancelTimer(lua_State* state);
int Fetch(lua_State* state);
int CancelRequest(lua_State* state);
bool AppendValue(lua_State* state, int index, const std::string& type, sd_bus_message* message, std::string& error);
int PushDBusValue(lua_State* state, sd_bus_message* message);
int PushDBusAnswer(lua_State* state, sd_bus_message* reply, const JediDBusError& error);
int CallDBus(lua_State* state);
int CancelInvocation(lua_State* state);
int ListServices(lua_State* state);
int GetUniversal(lua_State* state);
int Settings(lua_State* state);
int GetSudoUser(lua_State* state);
int Where(lua_State* state);
int GetPluginPath(lua_State* state, int index, int options, const char* function, std::string& path);
int Lock(lua_State* state);
int Unlock(lua_State* state);
void CloseLocks();
int AddNotice(lua_State* state);
int RemoveNotice(lua_State* state);
void CloseNotices();
int ListFiles(lua_State* state);
int FormatDate(lua_State* state);
int AddJournalWatch(lua_State* state);
int FollowWatch(lua_State* state);
int SetWatchStatus(lua_State* state);
int AddWatchLine(lua_State* state);
int DeleteWatchLine(lua_State* state);
int SetWatchContext(lua_State* state);
int ClearWatchLines(lua_State* state);
int RemoveJournalWatch(lua_State* state);
void CollectJournalWatches();
void PushEntry(lua_State* state, const std::vector<std::pair<std::string, std::string>>& fields);
void PushContext(lua_State* state, const JournalFilter& filter);
void PushWindowContext(lua_State* state, JournalView* view);
int OnActions(lua_State* state);
int OnMenu(lua_State* state);
int AddItem(lua_State* state);
int AddSubmenu(lua_State* state);
int OnInvoke(lua_State* state);
int GetMethods(lua_State* state);
int InvokeMethod(lua_State* state);
void ForgetPluginMethods(const std::string& name);
int GetResource(lua_State* state);
void LoadPluginFiles(const std::string& directory, std::vector<std::string>& errors);
std::string Fit(std::string title, int width);
void ShowErrors(const std::vector<std::string>& errors);
void OpenConsole();
std::vector<int> RoundJournalWatches();
void DispatchJournalWatches(std::vector<std::string>& errors);

// A watch the user has removed, or another layout has taken, whose plugin has asked to be told by removed() of its options
struct RemovedWatch
{
  int callback;  // removed() in the registry
  int self;      // The table of the watch there
  bool layout;   // Gone with the layout it has been of, the user has not removed it
  std::string plugin;
};

std::vector<RemovedWatch> TakeRemovedWatches();
void TellRemovedWatches(std::vector<std::string>& errors);

template <Body body, int needed> static int Call(lua_State* state)
{
  int result;

  if ((needed != PHASE_ANY) &&
      ((phase & needed) == 0))
  {
    switch (needed)
    {
      case PHASE_LOAD:   return luaL_error(state, "handlers are registered only while the plugin is loaded");
      case PHASE_MENU:   return luaL_error(state, "items are added only by a handler while it makes the menu");
      case PHASE_ACTION: return luaL_error(state, "the window of the menu is there only for an action chosen from it");
      case PHASE_WATCH:  return luaL_error(state, "watches and timers are set by a plugin loaded, an action or a callback");
      case PHASE_READ:   return luaL_error(state, "the journal is read for a handler, an action or the action of a line of a watch");
      case PHASE_MARK:   return luaL_error(state, "lines are marked by an action or a callback of a watch");
      case PHASE_OPEN:   return luaL_error(state, "a window is opened by an action or the action of a line of a watch");
      case PHASE_FIELD:  return luaL_error(state, "the values of a field are read while the plugin is loaded or by an action, the menu does not wait for them");
      default:           return luaL_error(state, "dialogs and commands are used only by an action or a callback");
    }
  }

  result = body(state);
  return (result < 0) ? lua_error(state) : result;
}

#endif
