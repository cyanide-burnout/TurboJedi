# Lua interface of TurboJedi

Plugins of TurboJedi are written in Lua 5.4 or 5.5: what they are, where they are and how one is turned on is in
[PLUGINS.md](PLUGINS.md). This is how to write one.

## How a plugin works

A plugin gives its handlers to `on('actions', ...)` when it is loaded. When the menu is opened, every handler is called
with the entry and adds the items it has for it, or none. When an item is chosen, its function is called.

A handler only makes the menu and changes nothing: it is also called without the menu being shown, when a caller of
the D-Bus interface asks which actions an entry has, see [DBUS.md](DBUS.md). Whatever changes something belongs to the
function of an item, which only the user runs.

```lua
turbojedi.on('actions', function(entry, menu, context)
  local unit = entry._SYSTEMD_UNIT

  if type(unit) == 'string' then
    menu:add('Status of ' .. unit, function()
      turbojedi.execute({ 'systemctl', 'status', '--no-pager', unit }, { mode = 'window' })
    end)
  end
end)
```

A file may give several handlers, a handler may add several items, and two items of one plugin may share a
function with arguments of their own:

```lua
local function ban(address, jail) ... end

turbojedi.on('actions', function(entry, menu)
  for found in turbojedi.matches(entry.MESSAGE, ADDRESS) do
    menu:add('Ban ' .. found.address, ban, found.address, 'sshd')
  end
end)
```

Rules:

- **A handler only makes the menu.** Dialogs and commands in it are an error: the menu is opened by a key, and nothing
  is asked or run before an item is chosen.
- **A handler that fails takes its items along.** The items it has added before the error are not shown, the error is,
  the other plugins work.
- **Lua is not entered twice.** While an action runs, even in a dialog or waiting for a command, the windows go on, but
  no menu is opened and no handler is called.
- **Plugins are read at start.** A changed plugin works after TurboJedi is started again.

### `entry`

The fields of the entry under the cursor as the journal has them, by their names: `entry.MESSAGE`,
`entry._SYSTEMD_UNIT`, `entry._PID`, `entry._HOSTNAME`, any field the entry has. A field the entry does not have is
`nil`.

- Values are strings, binary data included: a string of Lua holds any bytes. A number such as `_PID` is a string too,
  `tonumber()` makes it a number.
- A field the entry has several times, which the journal allows, is a list of its values in their order:
  `type(value) == 'table'`.
- `__REALTIME_TIMESTAMP` and `__MONOTONIC_TIMESTAMP` are integers of microseconds. `__CURSOR` is the cursor of the
  entry, `journalctl --cursor` takes it.

### `context`

What the window tells about where its journal comes from, not a field of the entry:

| Field | |
|---|---|
| `source` | `'local'` for this machine, `'all'` for every machine the journal has, `'directory'` for a directory |
| `directory` | the directory, when `source` is `'directory'` |
| `marked` | the entries of the selection and the marks of the window, tables like `entry`, the oldest first, up to 1000 of them; `nil` when only the cursor is there |
| `selected` | how many entries the selection and the marks hold, more than `#marked` when the list is cut |

Commands always run on this machine. A unit or a process of an entry of another machine, of a merged journal or of a
directory mounted over SSH or NFS, is not here: `_HOSTNAME` tells where it is, and an action may reach it by `ssh`.

An action on the marked entries takes `context.marked` along, the way the other values of the handler go to it:

```lua
turbojedi.on('actions', function(entry, menu, context)
  if context.marked then
    menu:add(('Copy %d marked messages'):format(#context.marked), function(marked)
      local lines = { }
      for _, item in ipairs(marked) do lines[#lines + 1] = item.MESSAGE end
      turbojedi.copy(table.concat(lines, '\n') .. '\n')
    end, context.marked)
  end
end)
```

Later versions may add fields to `context` without changing the handlers there are.

### `menu:add(title, func, ...)`

Adds an item: the title, the function to call when it is chosen and the arguments to call it with, `nil` among them.

- `~` marks a hot key in the title as everywhere in Turbo Vision: `'~S~tatus'`. A title made of a value of the entry
  that has `~` in it gets a highlight instead of it.
- A title is cut to fit the screen. A menu holds up to 100 items, the ones of its submenus among them.
- Called anywhere but in a handler, it is an error.

### `menu:sub(title)`

Adds an item that opens a submenu, and gives that submenu: `add` and `sub` of it add to it as to the menu. Right or
Enter opens it, Left or Esc goes back. What can be done with one thing the entry names goes there, the address or the
session with its actions, instead of a list behind one item; a submenu with no item is not shown, a submenu holds up to
three levels of them. Since 0.18: a plugin for older versions as well asks `if menu.sub then`.

```lua
turbojedi.on('actions', function(entry, menu)
  local address = tostring(entry.MESSAGE):match('from (%d+%.%d+%.%d+%.%d+)')
  if not address then return end
  local items = menu:sub('Address ' .. address)
  items:add('Ping', function() turbojedi.execute({ 'ping', '-c', '4', address }, { mode = 'window' }) end)
  items:add('Copy', turbojedi.copy, address)
end)
```

### The Plugins menu

`on('menu', title, func, ...)` adds an item to the Plugins menu of the menu bar, Alt-P, when the plugin is loaded: what
it does without an entry, a search by an identifier the user types, a list of what a service has now. The items go
in the order of the plugins above Watches and Console, each with its plugin on its right, a line between the items of
two plugins, up to 100 of them; a title is cut to fit the screen, `~` marks a hot key as in `menu:add`.

The chosen item calls `func(context, ...)` with the values given after the function, and runs as an action of the
Actions menu does: dialogs, commands, `query`, `open`, `watch`. Its window is the window of the journal on top, windows of
watches and timelines left aside, and `context` is of that window as in a handler, `marked` and `selected` included. With
no window of the journal open, `context` is of the filter TurboJedi has been started with and `open` and `query` start
from it; `find`, `seek` and `mark` give `nil` and the reason then.

```lua
turbojedi.on('menu', 'Journal of a ~u~nit...', function(context)
  local unit = turbojedi.input('Unit', '')
  if unit then turbojedi.open { matches = { _SYSTEMD_UNIT = unit } } end
end)
```

A title of a list puts the item into submenus: its first strings name them, the last one is the item,
`{ 'Topics', 'Rename...' }`. The items of a plugin of one path go into one submenu, at the place of the first of them,
up to three levels deep. What to do goes there, and the dialog after it asks only what for: Topics ▸ Rename... and
then the topic, not a list of the topics and then a list of what to do with one. The menu is made once, when the
plugins are loaded: a submenu of what changes, the topics themselves, is a list of `choose` instead. Since 0.18, which
has `popup` as well: 0.17 refuses a list, a plugin for both gives it a string when `turbojedi.popup` is not there.

```lua
turbojedi.on('menu', { 'Topics', 'New topic...' }, newTopic)
turbojedi.on('menu', { 'Topics', 'Rename...' }, renameTopic)
```

## Functions

All of them are in the table `turbojedi`. Arguments of a command are a list, `{ 'systemctl', 'status', unit }`: the
first one is the program, looked for in `PATH`, every other one goes to it as it is. A value of an entry stays one
argument whatever it holds, no shell sees it.

| Function | When | |
|---|---|---|
| `on(event, ...)` | loading | what the plugin is called for: `on('actions', func)` a handler of the Actions menu, `func(entry, menu, context)`; `on('menu', title, func, ...)` an item of the Plugins menu, `func(context, ...)`, a title of a list puts it into submenus; `on('restore', func)` gets back the watches of the plugin a layout has kept, `func(context, position)` for each; `on('invoke', name, func, options)` a method for `Invoke()` of D-Bus, `func(values, context)` with the values of the caller as a table, the table it returns is the answer, the options tell what it does; see below |
| `settings(name, text, options)` | any time | a file of the plugin of its own among the settings TurboJedi writes, `~/.config/turbojedi/name`, under `sudo` the one of the user of sudo, read and written as that user. Without the text, its text or `nil`; with it, the file replaced whole: `true`, or `nil` and why; `{ private = true }` after the text makes it 0600, of the user alone, `{ data = true }` keeps it among the data of the user instead, `~/.local/share/turbojedi/name` by `XDG_DATA_HOME`, for what grows and is no setting, a base for one; a file of that name among the settings, of TurboJedi 0.18, is moved there the first time, not while a `-journal` of SQLite is beside it. To read one of data, `settings(name, nil, { data = true })`. A name of letters, digits, dots, dashes and underscores; `screen.conf`, `clipboard.conf`, `allow.conf` and `last.jedi` are the ones of TurboJedi itself, `github.conf` the one of the plugin of GitHub, so a plugin names its file after itself, and a file several plugins share after what they share. `{ state = true }` keeps it in the state of the user, `~/.local/state/turbojedi/name` by `XDG_STATE_HOME`, for what a plugin remembers between the runs, the model Arrakis has been told to take and the addresses it may send to for one; a plugin names it as its file of settings then, `arrakis.conf` of the state beside `arrakis.conf` of the settings. Of 0.21 |
| `append(path, text)` | any time | the text at the end of a file of the process alone: made with 0600, never through a link, refused when it is another's or open to others; `true`, or `nil` and why. For what a plugin keeps of the journal |
| `log(text, options)` | any time | a line of the console, Plugins → Console, with the name of the plugin; `{ problem = true }` leaves it unread, the status line tells it. `print()` writes there too, as a quiet line |
| `message(text, title, options)` | action, callback | a text with OK, a long one in a window to scroll; the title is "Message" without one. `{ input = prompt }` puts a line to type into under the text, with Ask, Copy and Close: the line typed, or `nil` by Close, Esc or an empty line. Up, Down, PgUp and PgDn scroll the text while the line has the cursor, Copy puts the whole text to the clipboard as it has been given. `items = { ... }` puts a list of strings between the text and the line, under `list = label`, 5 rows of it and the rest scrolled: Enter or a double click on one gives `nil` and its index, the windows an answer of Arrakis suggests for one (since 0.22). `buttons = { ... }` instead of `input`, up to 4 strings, puts buttons of its own before Close under a short text, the first one the default, `~` marks a hot key: the index of the one pressed, or `nil` by Close or Esc; Copy URL and Copy command of Check for updates (since 0.24) |
| `confirm(text)` | action, callback | Yes or No: `true` or `false`. No is the default one, Esc is No |
| `input(prompt, value)` | action, callback | a line to edit, starting with the value: the line, or `nil` when cancelled |
| `choose(title, items, initial, options)` | action, callback | one of a list of strings: the item and its index, or `nil` when cancelled. `initial` is an item or an index to start on. `{ multiple = true }` ticks several, a mark before each item, Space or a double click ticks the one under the cursor and Enter is OK: the items ticked and their indexes, two lists in the order of the items, empty ones when none is, or `nil` when cancelled; `initial` is a list of items or indexes ticked to start with then. Since 0.24 |
| `popup(items, title)` | action, callback | one of a few strings in a popup menu in the middle of the screen, the title on its frame: the item and its index, or `nil` by Esc. What to do with what a list has given, the handful of actions of a bookmark chosen; as many as the screen has rows, a longer list is for `choose`; `~` marks a hot key as in `menu:add`. Since 0.18 |
| `copy(text)` | action, callback | puts the text to the clipboard the way Ctrl-Ins does |
| `open(options)` | action | a new window with a filter, like the one the menu has been opened in |
| `find(text, options)` | action | the previous match in the window of the menu, as Find: `true` when found |
| `seek(time)` | action | the window of the menu goes to a time, as Go to time |
| `query(options)` | handler, action | entries of a filter for the plugin to look into: a list, and why the reading has stopped |
| `unique(field)` | loading, action | the values a field has in the journal of the window, as `journalctl -F` tells them, sorted; loading, of the journal of this machine. Not in a handler: it reads every value at once, the menu does not wait for it |
| `mark(entries, options)` | action, callback of a watch | marks the lines of entries in the window of the menu or of the watch, as M does: the count marked |
| `watch(options)` | loading, action, callback | a watch: a status and lines in the list of watches, fed by the plugin and, after `watch:follow()`, by the journal |
| `poll(descriptor, events, func, ...)` | loading, action, callback | calls `func(flags, ...)` when the descriptor is ready, between the events: a poller |
| `timeout(milliseconds, [periodic,] func, ...)` | loading, action, callback | calls `func(...)` after the time, again and again when periodic: a timer |
| `notify(name, [options,] func, ...)` | loading, action, callback | calls `func(...)` once the file `settings(name, nil, options)` reads has been written or put in its place, by this run or by another process: of the tokens of a service another run of TurboJedi has renewed, of a file an installer has dropped. inotify of the directory, which has to be there: a notice, `notice:remove()` stops it, or `nil` and why. Since 0.21 |
| `fetch(request, func, ...)` | loading, action, callback | a request over HTTP or HTTPS: with `func` its answer goes to `func(code, body, headers, ...)` later, without it the action waits for `code, body, headers` |
| `dbus(request, func, ...)` | loading, handler, action, callback | a method of a service on D-Bus: with `func` its answer goes to `func(reply, name, text, ...)` later, without it a handler, an action or a callback waits for `reply, name, text` |
| `services(options)` | loading, handler, action, callback | the names on a bus that have an owner, with their process and unit |
| `methods()` | any time | the methods of `on('invoke')` of the plugins loaded, `{ plugin, method, description, effect, arguments }` each, `arguments` by their names as the options give them, `nil` for a method that has not told them; see [Methods for the bus](#methods-for-the-bus) |
| `invoke(plugin, method, values)` | action | a method of `on('invoke')` of a plugin, called as `Invoke()` of D-Bus calls it: its values checked by its arguments the same way, run in the window of the action as of its own plugin; its answer, the table it returns. Which methods to call by their effect is for the caller |
| `execute(argv, options)` | action, callback | runs a command, `mode` of the options tells where its output goes and whether to wait for it: `how, code`, and the output and the errors after them for `capture` |
| `quote(argv)` | any time | the arguments as one line of `sh`, every one quoted when it has to be |
| `regex(text, pattern, flags)` | any time | the first match, or `nil` |
| `matches(text, pattern, flags)` | any time | an iterator over every match |
| `which(name)` | any time | the path of a program in `PATH`, or `nil` |
| `left()` | any time | the milliseconds a method of `Invoke()` has left of the 30 seconds of its call, `nil` outside one: its queries take what is left on their own, a method weighs the rest of its work by it |
| `where(name, options)` | any time | the path of the file `settings(name)` reads and writes, `{ data = true }` the one of data, `{ state = true }` the one of state, under `sudo` the one of the user of sudo, `nil` without a directory: for a file a plugin keeps another way, a base of SQLite for one. It is written by root under `sudo`: made first by `settings(name, '', { private = true, data = true })` it is of the user, 0600, and opened without following a link, see `010-bookmarks/base.lua` |
| `lock(name, options)` | any time | the file `settings(name, nil, options)` reads taken by this process alone, as `flock()` takes it, for a file several runs of TurboJedi keep up to date: a lock, `lock:unlock()` lets it go, so do the end of the plugins and a lock the plugin forgets; `nil, 'busy'` while another process holds it, `nil` and why when the file is not there. It waits for nothing: whoever has it renews the file, the others wait for it by `notify`. A file replaced meanwhile, as `settings` writes, is taken anew. Since 0.21 |
| `list(path, pattern)` | any time | the names of the files of a directory, sorted, the ones `pattern` takes when it is given, a pattern of the shell as `*.conf`; neither folders nor names that begin with a dot, a link to a file is a file. An empty table when there is no such directory, `nil` and why when it cannot be read: for files of settings a package or an installer drops in a directory, as `arrakis.d` of Arrakis |
| `resource(name)` | any time | a file of the folder or the archive of the plugin, `prompts/system.txt` for one, as text, or `nil` and why: of the plugin whose code calls it, so that a function of one plugin another calls reads the files of its own. A name relative and without `.` or `..` among its parts, 16 MiB at most; under root, a file only root can change. A plugin of one file has none, see [A plugin of many files](#a-plugin-of-many-files) |
| `sudo()` | any time | the user who has run TurboJedi as root by `sudo`: `{ name = ..., uid = ..., home = ... }`, `nil` otherwise; for a file of settings of that user, see Plugins and root |
| `utc()` | any time | `true` when the user wants the times of the watches in UTC, `false` for the local zone |
| `date(format, time)` | any time | `os.date()` in the zone the user has chosen for the watches: put it in its place for the times a watch shows. `!` in front of the format forces UTC as in `os.date()`, `*t` is left to `os.date()` |

Called at the wrong time, a function is an error.

### Errors

The functions tell two kinds of trouble apart, the way `io.open` of Lua does:

- **A mistake of the plugin is raised** as an error of Lua: a wrong argument (`copy() takes a text`), a call at the
  wrong time, a regular expression or a filter that cannot be taken. It is the same as an error in the code of the
  plugin itself, and goes the same way.
- **A refusal of the world is given back** as a value, the plugin decides what to do with it: a command that has not
  started, a network that does not answer, a text not found, a reading stopped by its limit. Nothing is raised, and
  nothing is hidden either:

| Function | When it has not worked |
|---|---|
| `execute` | `how` is `'error'` and `code` the reason when the command has not started; `'timeout'` or `'cancel'` when it has been stopped |
| `fetch` | `nil, how, text`; an answer of 404 or 500 is an answer, its code tells it |
| `dbus`, `services` | `nil, name, text`: the name of the error of D-Bus, `'cancel'` for Cancel |
| `find` | `false` when nothing more is found; `nil` and the reason in an item of the Plugins menu with no window of the journal |
| `seek` | `nil` and the reason in an item of the Plugins menu with no window of the journal, `true` otherwise |
| `query` | the entries read, and why the reading has stopped: `'limit'`, `'scan'`, `'time'` or `'cancel'` |
| `unique` | `nil` and the reason when the journal cannot be opened |
| `mark` | the count marked, fewer than given when some are not in the window; in a callback of a watch without a window, or in an item of the Plugins menu with no window of the journal, `nil` and the reason |
| `watch:follow` | `nil` and the reason when its journal cannot be opened |
| `lock` | `nil, 'busy'` while another process holds the file, `nil` and the reason when it cannot be taken |
| `notify` | `nil` and the reason when the directory cannot be watched |
| `invoke` | `nil` and the reason when there is no such method, it does not take the values, or it has raised an error |

An error raised goes to the window of the plugins with the name of the plugin and the place in it:

- in a handler, the items it has added go and the other plugins make the menu;
- in an action, the action ends there;
- in a callback of `poll`, `timeout` or `notify`, the poller, the timer or the notice goes and is not called again; a callback of `fetch` or
  `dbus` is called once anyway;
- in a callback of `watch:follow`, the watch stops reading and stays in the list of watches as failed, with its lines.

`pcall` catches an error raised as anywhere in Lua, when a plugin would rather go on. `remove()` of a poller or a watch and
`cancel()` of a timer or a request that are gone already do nothing: that is not a failure.

### Version

`turbojedi.version` is the version of TurboJedi as git tells it: `v0.15` of a release, `v0.15-3-gabcdef` of a build
after it, `unknown` of a copy without git. `turbojedi.target` is the distribution a package is built for, the way the
packages and `install.sh` name it, `debian-13` or `fc45`, and `turbojedi.repository` the address on GitHub the build
comes from, `https://github.com/cyanide-burnout/TurboJedi` or the one of a fork. The target is empty for a build of its
own, the repository for a copy without git or a clone of another host; both are of 0.24. A plugin that needs a function
of a later release asks for the function itself, which works for a build between the releases too:

```lua
if not turbojedi.fetch then
  error('fetch() is in TurboJedi ' .. turbojedi.version .. ' not yet')
end

local major, minor = turbojedi.version:match('^v(%d+)%.(%d+)')  -- nil for unknown
```

### Dialogs

Dialogs are modal, the windows go on behind them; a long text scrolls. They are the way for the user to see with their
own eyes what is about to be done, with the values the plugin has found: an address, an identifier, a unit.

```lua
if turbojedi.confirm(('Ban %s in jail %s?'):format(address, jail)) then
  turbojedi.execute { 'fail2ban-client', 'set', jail, 'banip', address }
end
```

### Clipboard

`copy` takes the way Ctrl-Ins and Copy of a window take: the command of `--clipboard-copy` or
`TURBOJEDI_CLIPBOARD_COPY` on its standard input, such as `remote-copy.sh`, or the clipboard of Turbo Vision, OSC 52 over
SSH among its ways, when there is no command or it fails. A result goes there without a window:

```lua
local how, code, text = turbojedi.execute({ 'systemctl', 'show', unit }, { mode = 'capture' })

if (how == 'exit') and (code == 0) then
  turbojedi.copy(text)
end
```

### Windows

An action may take the user to where the journal tells more: a new window with a filter, or a find or a time in the
window the menu has been opened in. Lua does not read the journal itself, the windows do, with their filters, history
and Undo navigation.

`open` makes a window the way Enter on a field of Details does: its journals, columns and highlighting are of the window
of the menu, its filter is of the options.

| Option | |
|---|---|
| `matches` | `{ FIELD = value }`, `{ FIELD = { value, ... } }` or `{ 'FIELD=VALUE', ... }`: the journal finds them, the values of one field are ORed, different fields ANDed. `'FIELD!=VALUE'` in the list leaves out the entries with the value, as many of them as given, `'FIELD=*'` takes the entries that have the field, `'FIELD!=*'` the ones that have it not (since 0.20) |
| `text` | the text filter, plain by default; with `regex = true` an expression of PCRE2, `exclude = true` leaves the matching entries out, `case = true` minds the case. It is matched against `identifier[pid]: message`, as the text filter of a window is: `^Failed` never matches, `: Failed` does |
| `since`, `until` | times as `-S` takes them: `2026-10-23 19:00`, `-10m`, `today` |
| `priority` | up to the level, as `-p`: `err`, `warning` or `0` to `7` |
| `window` | `true`: the whole filter of the window of the menu, which the other options narrow. Matches of other fields go along with its own, a match of a field it has adds a value to it, as the journal ORs one field; `priority` keeps the levels both let through, `since` and `until` take the place of its times, `text` is one more after its texts, an entry has to pass all of them. An item of the Plugins menu with no window open starts from the filter TurboJedi has been started with. `watch:follow()` takes no `window` |

```lua
turbojedi.open { matches = { _SYSTEMD_UNIT = entry._SYSTEMD_UNIT }, text = identifier, since = '-1h' }
local errors = turbojedi.query { window = true, priority = 'err', limit = 200 }  -- the errors of what the window shows
```

`find` looks for the text the way Find does, from the entry of the menu on into the older entries, `newer = true` the
other way; `regex` and `case` as for `open`. The match is highlighted and becomes a step of Undo navigation, Ctrl-N and
Ctrl-P go on with it. It gives `false` when nothing more is found, saying nothing: the action tells it as it sees fit.

`seek` takes microseconds, `__REALTIME_TIMESTAMP` of an entry for one, or a time as Go to time takes it:

```lua
turbojedi.seek(entry.__REALTIME_TIMESTAMP - 60 * 1000000)  -- a minute before the entry
```

### Reading the journal

`query` gives the plugin the entries of a filter to look into on its own, so that it decides by what the journal has
told before: not to offer Drop for a connection that has closed already, to show how many times it has come back. It
takes the options of `open`, read the way a window reads: the journal applies the matches, the text is matched against
`identifier[pid]: message`, the times bound the range.

| Option | |
|---|---|
| `before` | an entry or its `__CURSOR`: the entries older than it, the newest first; the entry itself is left out |
| `after` | the same the other way: the entries newer than it, the oldest first |
| `limit` | entries to give, 100 by default |
| `scan` | entries of the matches to look at, 100000 by default: a text is matched here, not by the index of journald |
| `timeout` | seconds an action reads, 30 by default, 0 for as long as it takes |

Without `before` and `after` it starts from the newest entry of the range. The entries are tables like `entry`.

`unique` tells the values a field has in the journal of the window, as `journalctl -F` does, without reading the entries.
A service whose instances name themselves after their numbers, `Master 2501` and `Master 3101`, is found that way by
every identifier it has written under, and `query` reads them by the index of journald, as the values of one field are
ORed. An empty list adds no match at all and the whole journal would be read, so a plugin looks for none then:

```lua
local masters = { }
for _, name in ipairs(turbojedi.unique('SYSLOG_IDENTIFIER') or { }) do
  if name:match('^Master %d+$') then masters[#masters + 1] = name end
end
if #masters > 0 then
  local entries = turbojedi.query { matches = { SYSLOG_IDENTIFIER = masters }, text = 'marked as', limit = 20 }
end
```

```lua
local closed, stopped = turbojedi.query { matches = { _SYSTEMD_UNIT = entry._SYSTEMD_UNIT }, text = id .. ' closed', before = entry, limit = 1 }
```

The second value tells why the reading has stopped before the journal or the range has ended: `limit`, `scan`, `time`
or `cancel`; `nil` when it has looked at everything. Nothing found with `nil` means there is nothing; nothing found with
a reason means it is not known, and an action that changes things has to take it so.

A handler may query while it makes the menu, so that the items depend on the history, but the menu is not kept waiting:
the queries of all handlers of one menu share 200 ms and 10000 entries, a query stops with `time` or `scan` when they
are spent. An action reads on, after a moment with a dialog and Cancel while the windows go on.

### Marking

`mark` marks in the window of the menu the lines of the entries it is given, every line of a message, the way M and
Ctrl+click mark: Copy and Export take them, Esc takes them off. It takes an entry, a list of entries such as `query`
gives, or cursors; `clear = true` takes the other marks off first. The older entries come into the window down to the
oldest one given, as far as the window holds; a long way back gets a dialog with Cancel after a moment, while the
windows go on, and Cancel marks what has come so far. The count of the entries marked tells when some are not there.

```lua
local entries, stopped = turbojedi.query { matches = { _SYSTEMD_UNIT = entry._SYSTEMD_UNIT }, text = id, limit = 1000 }
local count = turbojedi.mark(entries, { clear = true })
```

### Commands

`execute(argv, options)` runs a command in a process group of its own with `/dev/null` for its input, so that whatever
it starts stops along with it. `options.mode` tells where its output goes and whether the plugin waits for it:

- **`'background'`**, the one without options, runs with no window and does not wait: `'started'`. Its end is told only
  when it is not `exit 0`: a dialog with the command, how it has ended and its standard error.
- **`'window'`** opens a window of the output and does not wait either, `'started'` too: standard output and error
  together in the order they come, with the colors of their escape sequences, line by line as the command writes them:
  it runs through `stdbuf -oL -eL` when coreutils has it, so that `tracepath` or `whois` do not hold their output until
  they end. Left of the buttons a turning sign and the time tell that it runs, then how it has ended and after how long;
  the outcome also comes at the end of the output, `[exit 0]`. The window is not modal; closing it stops the command.
  Copy puts its text to the clipboard.
- **`'terminal'`** gives the screen back to the terminal while the command runs on it, as Ctrl-O of Norton Commander:
  `ssh`, `less`, `top`, `vim` work as they do in a shell. Ctrl-C and Ctrl-\ go to the command. After it, Enter brings
  TurboJedi back: `how, code`.
- **`'capture'`** waits for the command and gives its standard output and error apart: `how, code, output, errors`. A
  short command ends before anything is shown, a longer one gets a dialog with Cancel; the windows go on meanwhile.
  `options.timeout` is the seconds it may take, 30 by default, 0 for as long as it takes. Up to 16 MiB of each stream is
  kept.

`how` and `code` come first in every mode. A command that has not started is `'error'` in every one of them; how one
that has been waited for has ended is told the way `os.execute` of Lua tells it:

| `how` | `code` | `output` of `capture` |
|---|---|---|
| `'started'` | none: `background` and `window` do not wait | none |
| `'exit'` | the exit code, success is `0` only | all of it |
| `'signal'` | the number of the signal | what has come |
| `'timeout'` | the seconds it has had | what has come |
| `'cancel'` | `nil` | what has come |
| `'error'` | the reason it has not started, such as `no-such-program: No such file or directory` | `nil` |

`errors` of `capture` is the standard error, `nil` when there is none.

```lua
local how, code, text, errors = turbojedi.execute({ 'fail2ban-client', 'status' }, { mode = 'capture' })

if (how ~= 'exit') or (code ~= 0) then
  turbojedi.message('fail2ban does not answer: ' .. (errors or (how .. ' ' .. tostring(code))))
  return
end
```

### A command to edit before it runs

A shell is fine for a line the user has seen and accepted. `quote` makes the line with the values of the entry quoted,
`input` lets it be changed, `sh -c` runs it:

```lua
local line = turbojedi.input('Command', turbojedi.quote { 'ssh', '-v', user .. '@' .. address })

if line then
  turbojedi.execute({ 'sh', '-c', line }, { mode = 'terminal' })
end
```

Never put a value of an entry into a line of a shell by yourself, `quote` is there for it.

### Regular expressions

`regex` and `matches` take patterns of PCRE2, the syntax of Perl and Python, the one of the text filter: named groups,
`\d`, `\b`, lookarounds. Patterns of Lua have none of them. `flags` is a string, `'i'` ignores the case.

A match is a table: `[0]` the whole match, `[1]` and on the groups, named groups by their names as well. A group that
has not taken part is `nil`. Without a text, a field the entry does not have, `regex` gives `nil` and `matches` goes
round no time.

```lua
local found = turbojedi.regex(entry.MESSAGE, [[Failed password for (?<user>\S+) from (?<address>\S+)]])

if found then
  print(found.user, found.address, found[0])
end

for number in turbojedi.matches(entry.MESSAGE, [[\d+]]) do
  print(number[0])
end
```

## Lua

The plugins run in Lua 5.4 or 5.5 of the distribution, with its whole standard library: `string`, `table`, `math`, `utf8`,
`io`, `os`. A plugin is trusted as a shell script of the user is: there is no sandbox. What is not to be trusted is the
entry, the journal of another machine above all; that is why commands are lists of arguments.

All plugins share one state of Lua, a global of one is seen by the others: keep your names `local`.

Fedora 45 and later have Lua 5.5, the rest 5.4. A plugin that runs on both names nothing `global` and assigns no
control variable of a `for` loop, errors of 5.5 when it loads, and declares no `global` of 5.5, an error of 5.4.

### Modules of Lua

A plugin may `require` any module installed for the Lua of TurboJedi in the system: luasocket, a library of JSON, a client of MQTT.
`package.path` and `package.cpath` keep the directories of the system, only the paths relative to the current directory
are taken out, and `lib/` of the plugin directories is looked into first. Under root, the modules of `lib/` are checked
the way the plugins are; the ones of the system directories belong to its packages.

An action runs on the thread of the screen. While a call of a module waits, nothing is drawn and no key is taken; only
the dialogs and `execute` of mode `capture` keep the windows going. Give a call to the network a short timeout:

```lua
local socket = require('socket')
local client = socket.tcp()

client:settimeout(2)

local done, failure = client:connect(host, 80)
```

A request to a web service goes better through `fetch`, below, which waits in a dialog with Cancel or not at all; any
other one that may take long, through a program and `execute` of mode `capture`, which does the same for it.

A handler making the menu should not wait on the network at all: the budget of the menu bounds `query`, not a module.
A socket that is to be read when something comes is better watched by `poll`, below.

### A plugin of many files

A plugin grown past one file is a folder, `010-bookmarks/` with `init.lua` in it, or the same folder in an archive of
ZIP, `010-bookmarks.zip` with `init.lua` at its root; see [PLUGINS.md](PLUGINS.md#where-plugins-are). `init.lua` runs as
the file of a plugin does and gets the name of the plugin as `...`, the way `require` gives a module its name. The
other files of `.lua` are its modules: `require(name .. '.base')` gives `base.lua`, `require(name .. '.net')`
`net/init.lua`, at load or later in a handler alike.

```lua
-- init.lua
local name  = ...
local base  = require(name .. '.base')
local lists = require(name .. '.lists')

turbojedi.on('menu', 'All...', lists.all)
```

```lua
-- lists.lua: the name of the plugin is the first part of the name of the module
local name = (...):match('^[^.]+')
local base = require(name .. '.base')
```

The modules of a plugin are named after it, so two plugins never share a module by chance in the one state of Lua; a
folder or an archive renamed keeps working, since no name is written into it. `init.lua` is no module. The modules of a
folder are read as they are required and checked under root as `lib/` is; the ones of an archive are compiled when the
plugin loads and the archive is closed then, an archive that unpacks to more than 64 MiB is left out. A plugin that
fails to load leaves none of its modules behind, `require` of another plugin does not find them. An error tells its place, `010-bookmarks/base.lua:12:` or
`010-bookmarks.zip:base.lua:12:`.

Other files of the plugin, the text of a prompt, a schema, a template, are read by `resource()`, from the folder or the
archive alike:

```lua
local INSTRUCTIONS = assert(turbojedi.resource('prompts/instructions.txt'))
```

### Descriptors and timers

A plugin may keep a descriptor watched and a timer going between the events, the way the windows read their journals,
for a subscription of MQTT, a socket of a service, a look at something now and then. They are set while the plugin is
loaded, by an action or by a callback.

```lua
local socket = require('socket')
local udp    = socket.udp()

udp:setsockname('127.0.0.1', 47474)
udp:settimeout(0)

local poller = turbojedi.poll(udp:getfd(), 'r', function(flags)
  local data = udp:receive()
  if data then turbojedi.copy(data) end
end)

local timer = turbojedi.timeout(5000, true, function() ... end)
```

- `poll(descriptor, events, func, ...)` watches a descriptor, `'r'`, `'w'` or `'rw'`; `func` gets what is ready, `'r'`,
  `'w'` or `'rw'`, with `'e'` for an error or a hang-up. `poller:update(events)` changes the events, `poller:remove()`
  stops it. A descriptor closed without `remove()` is told about and its poller goes.
- `timeout(milliseconds, [periodic,] func, ...)` calls `func()` once after the time, or every that time when `periodic`
  is true; without `periodic`, the function second, once. `timer:cancel()` stops it.
- The values after the function go to it after the ones of the event, as the ones of `menu:add` go to an action:
  `poll(fd, 'r', read, client)` calls `read(flags, client)`, `timeout(1000, retry, url)` calls `retry(url)`.
- The descriptors are looked at every 50 ms while there are pollers, so a callback comes within that much.
- A callback runs only when no dialog is open and Lua runs nothing else: it waits while an action asks something. It
  may use the dialogs and the commands as an action does, but not `open`, `find`, `seek`, `mark` and `query`, which are
  of the window of a menu.
- A callback that fails is told about with its plugin and is not called again.
- They stay until removed or cancelled, or until TurboJedi exits.

### Requests over HTTP

`fetch` asks a web service through libcurl of TurboJedi itself: a webhook of a chat, a ticket, a look at an address,
a silence of Alertmanager. No program runs, and a token in a header is not on any command line.
[`100-chat.lua`](../Plugins/Examples/100-chat.lua) of the examples is a whole plugin made with it, see Chat below.

**Ask and wait.** In an action, `fetch` with the address alone waits for the answer; when it is late, a dialog with
Cancel comes up, the windows go on meanwhile:

```lua
menu:add('Weather here', function()
  local code, body = turbojedi.fetch('https://wttr.in/?format=3')
  if code == 200 then turbojedi.message(body) end
end)
```

**Tell how it went.** The answer is `code, body, headers`: the status of HTTP, the body and a table of the headers by
their names in lower case. 404 or 500 is an answer as well, the code tells it. A request that has got no answer is
`nil, how, text`: `how` is `'error'` (no network, no such name, a certificate), `'timeout'` or `'cancel'`, `text` says
more:

```lua
local code, body, more = turbojedi.fetch(url)

if not code then
  turbojedi.message(('No answer: %s, %s'):format(body, more))  -- body is how, more the text here
elseif code ~= 200 then
  turbojedi.message(('The service has answered %d'):format(code))
else
  turbojedi.copy(body)
end
```

**Send something.** A table instead of the address takes the method, the headers, the body and the timeout. A body
makes it a POST unless `method` says otherwise:

```lua
local code = turbojedi.fetch {
  url     = 'https://tickets.example.com/api/issues',
  method  = 'POST',                                   -- GET by default, POST with a body, any other word
  headers = { ['Content-Type'] = 'application/json',
              ['Authorization'] = 'Bearer ' .. token },
  body    = '{"title": "Disk full on db1"}',
  timeout = 10                                        -- seconds of the whole request, 30 by default, 0 for no limit
}
```

A header with an empty text takes out the one libcurl would send, such as `Accept`. A value of the entry put into JSON
has to have its quotes, backslashes and control characters escaped: `cjson.encode` does it, see below.

**A service on a socket.** With `socket` the request goes to a Unix socket of this machine in place of the host of the
address, which is left for `Host:` alone; redirects go there too. Docker, or the
[Server API](https://www.superlogical.com/rex/docs/automate/server-api) of Rex Server that runs the session of
TurboJedi:

```lua
local code, body = turbojedi.fetch {
  socket = os.getenv('XDG_RUNTIME_DIR') .. '/rex/server.sock',
  url    = 'http://rex/api/help'
}
```

**JSON.** TurboJedi has lua-cjson of OpenResty built in: `require('cjson')` gives it to every plugin whatever the
distribution has, and `require('cjson.safe')` the same functions that give `nil` and the error instead of raising it,
for an answer that may not be JSON:

```lua
local json = require('cjson.safe')

menu:add('Who is ' .. address, function()
  local code, body = turbojedi.fetch('https://ipinfo.io/' .. address .. '/json')
  if code ~= 200 then return end

  local info = json.decode(body) or { }
  turbojedi.message(('%s: %s, %s'):format(address, info.org or '?', info.country or '?'))
end)
```

**SQLite.** lsqlite3 is built in as lua-cjson is: `require('lsqlite3')` gives every plugin SQLite of the system,
whatever Lua modules the distribution has, with full-text search by FTS5. A base of a plugin belongs among the data
of the user: `where(name, { data = true })` tells its path, `settings(name, '', { private = true, data = true })` makes it as the user, 0600, and it is
opened with `SQLITE_OPEN_NOFOLLOW` (`0x01000000`) and the rollback journal, so that under `sudo` root writes into a file
of the user and leaves nothing of its own beside it. `010-bookmarks/base.lua` is the example to follow.

**Do not wait.** With a function after the request, `fetch` returns at once and the answer comes to the function
later, with the same values. Nothing is shown meanwhile, the user goes on; the function may use the dialogs as an action
does, and is called when no dialog is open, once. This one also may start while the plugin is loaded:

```lua
local request = turbojedi.fetch({ url = hook, body = text }, function(code, body, more)
  if code ~= 200 then turbojedi.message('Not sent: ' .. tostring(code or more)) end
end)

request:cancel()  -- drops it while the answer has not come, the function is not called then
```

**Take your values along.** The values after the function go to it after the answer, as the ones of `menu:add` go to
an action: one function serves every request, no closure is needed for each:

```lua
local function told(code, body, more, unit, host)
  if code ~= 200 then turbojedi.message(('%s of %s is not reported: %s'):format(unit, host, tostring(code or more))) end
end

turbojedi.fetch({ url = hook, body = text }, told, entry._SYSTEMD_UNIT, entry._HOSTNAME)
```

**Limits.**

- Only `http` and `https`, redirects are followed up to five.
- The proxy of `http_proxy`, `https_proxy` and `no_proxy` is used, the certificates are of the system.
- An answer larger than 16 MiB is an error.
- Waiting is allowed to an action and a callback, not to a handler making the menu, which never waits on the network.
- Requests that are still going when TurboJedi exits are dropped.

### Calls over D-Bus

`dbus` calls a method of a service on the system bus or the bus of the user through sd-bus of TurboJedi itself:
systemd, a daemon of your own, anything `busctl call` reaches. No program runs, and the values come typed, not as
text to take apart:

```lua
local reply, name, text = turbojedi.dbus {
  bus       = 'system',                           -- 'system' by default, or 'user'
  service   = 'org.freedesktop.systemd1',
  path      = '/org/freedesktop/systemd1',
  interface = 'org.freedesktop.systemd1.Manager', -- may be left out, as D-Bus allows
  method    = 'GetUnit',
  signature = 's',                                -- of the arguments, as busctl takes it; none without them
  arguments = { 'nginx.service' },
  timeout   = 5                                   -- seconds, 25 by default as sd-bus has it, up to a day
}
```

**The answer.** `reply` is a table of the values of the answer in their order, `reply[1]`, `reply[2]`... A method
without values gives an empty table: that is a success too, `if not reply` tells a failure. A failure is
`nil, name, text`: `name` is the name of the error as D-Bus gives it, `text` its message:

| `name` | |
|---|---|
| `org.freedesktop.DBus.Error.ServiceUnknown` | no such service on the bus |
| `org.freedesktop.DBus.Error.UnknownMethod` | the service has no such method, or not with these arguments |
| `org.freedesktop.DBus.Error.AccessDenied` | the policy of the bus does not let the call through |
| `org.freedesktop.DBus.Error.NoReply` | no answer in time, the time of the menu included |
| `org.freedesktop.systemd1.NoSuchUnit` and the like | an error of the service itself, by its own name |
| `System.Error.ENOENT` and the like | an errno a service has answered with, or one of this side: root has no bus of a user, as a rule |
| `'cancel'` | Cancel of the dialog, or `cancel()` of the call |

Checking the name instead of the text keeps a plugin working whatever language the service speaks:

```lua
local reply, name = turbojedi.dbus { ... }

if name == 'org.freedesktop.systemd1.NoSuchUnit' then
  turbojedi.message('The unit is not loaded')
elseif not reply then
  turbojedi.message('No answer: ' .. name)
end
```

**Types.** Values of Lua go to the arguments by the signature, values of the answer come back as Lua has them:

| D-Bus | Lua |
|---|---|
| `y`, `n`, `q`, `i`, `u`, `x` | an integer, checked against the range of the type on the way there |
| `t` | an integer; one above `math.maxinteger` comes negative, as `string.unpack('J')` has it, and goes back as it is, `math.ult` compares them: `UINT64_MAX`, which systemd uses for infinity, is `-1` |
| `d` | a number |
| `b` | `true` or `false` |
| `s`, `o`, `g` | a string |
| `ay` | a string of bytes |
| an array `a...` | a sequence |
| a dictionary `a{...}` | a table by its keys |
| a struct `(...)` | a sequence |
| a variant `v` | the value in it; going there, a string is `s`, a boolean `b`, a float `d`, an integer `i` while it fits, `t` above and `x` below, and `{ type = 'u', value = 5 }` names the type itself |
| `h` | a descriptor of a file is not passed: a mistake in the arguments, `System.Error.ENOTSUP` in an answer |

A value that does not fit the signature is a mistake of the plugin and is raised, as a wrong argument of any function.

**Waiting.** As `fetch`: in an action and a callback, `dbus` without a function waits for the answer, a dialog with
Cancel comes up when it is late and the windows go on meanwhile. A handler making the menu may call it too, without a
dialog: the calls of all handlers share the 200 ms of the menu, and the time over is `NoReply`. The state of a unit in
the title of an item is quick enough for it:

```lua
local function status(unit) ... end  -- the action, as in 030-systemd.lua

turbojedi.on('actions', function(entry, menu, context)
  local unit = entry._SYSTEMD_UNIT
  if (type(unit) ~= 'string') or (context.source ~= 'local') then return end

  local found = turbojedi.dbus { service = 'org.freedesktop.systemd1', path = '/org/freedesktop/systemd1',
    interface = 'org.freedesktop.systemd1.Manager', method = 'GetUnit', signature = 's', arguments = { unit } }
  local state = found and turbojedi.dbus { service = 'org.freedesktop.systemd1', path = found[1],
    interface = 'org.freedesktop.DBus.Properties', method = 'Get', signature = 'ss',
    arguments = { 'org.freedesktop.systemd1.Unit', 'ActiveState' } }

  menu:add(('Status of %s%s'):format(unit, state and (' (' .. state[1] .. ')') or ''), status, unit)
end)
```

A plugin being loaded does not wait: `dbus` without a function then is a mistake.

**Later.** With a function after the request, `dbus` gives back a handle at once and the answer comes to the function
later, `reply, name, text` and the values after the function, when no dialog is open; `call:cancel()` drops it, and the
function is not called then. This one also may start while the plugin is loaded:

```lua
local function told(reply, name, text, what)
  if not reply then turbojedi.message(('%s has not answered: %s'):format(what, name)) end
end

local call = turbojedi.dbus({ service = 'me.example.Daemon', path = '/me/example/Daemon', method = 'Reload' },
  told, 'The daemon')
```

Up to 64 calls of all plugins go on at once; one more is refused with `System.Error.EBUSY`.

**Who is there.** `services` lists the names on a bus that have an owner, of a prefix or all, sorted, with the
process that owns each:

```lua
for _, service in ipairs(turbojedi.services { bus = 'system', prefix = 'me.example.Daemon.' }) do
  -- service.name, service.pid, service.uid, service.unit: the unit of systemd of the owner, nil without one
  if (tostring(service.pid) == entry._PID) or (service.unit == entry._SYSTEMD_UNIT) then ... end
end
```

It asks the bus itself and waits for it in any phase, up to 5 seconds, or within the time of the menu in a handler;
a failure is `nil, name, text` as above.

**Limits.**

- The bus decides who may call what, by its policy and by polkit of the service, as it does for `busctl` of the same
  user: TurboJedi run by a user calls as that user, run by root as root.
- Signals are not listened to: a plugin asks, a service does not tell it by itself.
- Calls that are still going when TurboJedi exits are dropped.

## Methods for the bus

A program of the user may call a plugin over D-Bus, `Invoke(plugin, method, values)` of DBUS.md: a service that tells
what it has found, a script of cron, an agent. The plugin offers what it wants to by name while it is loaded:

```lua
-- ~/.config/turbojedi/plugins/200-alerts.lua: the plugin is called alerts
turbojedi.on('invoke', 'notify', function(values)
  -- A timer answers the caller at once, the user reads it when the event comes
  turbojedi.timeout(0, function(text) turbojedi.message(text, 'Alert') end, values.text or '')
  return { shown = true }
end)
```

```
busctl --system call me.burnaway.TurboJedi.U1000.P4242 /me/burnaway/TurboJedi me.burnaway.TurboJedi \
  Invoke 'ssa{sv}' alerts notify 1 text s 'disk is almost full'
```

- `values` is the `a{sv}` of the caller as a table, the values of their types; nested ones as `dbus()` gives them. The
  keys beginning with `_` are of TurboJedi and never come to the method.
- The function runs as an action of a window: the one of `_window` of the caller, see DBUS.md, or the journal of this
  machine without one. `query()`, `unique()`, `open()`, `find()`, `seek()` and `mark()` take that window as they take
  the window of the menu, a watch made there follows its journal; without a window `find()`, `seek()` and `mark()` give
  `nil` and why. `context`, the second argument, tells where the journal comes from, as for a handler.
- The call has 30 seconds for the wait of a dialog and the method together: a query reads at most until they are over
  and stops with `time` then, whatever `timeout` it has been given; `left()` tells what is left.
- The table it returns is the answer, `a{sv}`: strings, numbers, `true`/`false` as they are, anything else as
  `{ type = 'as', value = { ... } }`, `{ type = 'aa{sv}', value = { { ... }, ... } }` for a list of records. Nothing
  returned is an empty answer.
- An error of the function goes to the caller as `Failed` with its message; the user is not told.
- Only the methods a plugin has registered are there; a plugin that has failed to load has none.
- Another plugin calls them by `invoke()`, and the model of Arrakis gets the ones of the effect `none` as its tools,
  see [ARRAKIS.md](ARRAKIS.md#methods-of-plugins): a method written once serves a program on the bus, an agent and the
  model alike.

The options tell a caller what the method does and takes, `ListMethods()` of DBUS.md gives them; the server of MCP
offers an agent only the methods that have a description and the effect `none` or `screen`:

```lua
turbojedi.on('invoke', 'sessions', function(values, context)
  local entries, stopped = turbojedi.query { matches = { SYSLOG_IDENTIFIER = 'tetrapack' }, text = 'from ' .. values.id .. ' ', limit = 200 }
  local list = { }
  for index, entry in ipairs(entries) do list[index] = { message = entry.MESSAGE, cursor = entry.__CURSOR } end
  return { sessions = { type = 'aa{sv}', value = list }, stopped = stopped or '' }
end, { description = 'The sessions of a subscriber in the journal of the window, the newest first', effect = 'none',
       arguments = { id = { type = 'u', description = 'the ID of the subscriber', required = true } } })
```

| Option | |
|---|---|
| `description` | what the method does and gives back, for a person and an agent: one without it is not offered to an agent |
| `effect` | `'none'`: it only reads; `'screen'`: it changes what the user sees, windows, marks, watches; `'system'`: it changes the machine or a service. `'system'` without the option, and for a method without options |
| `arguments` | `{ name = { type = ..., description = ..., required = true } }`: the type is `s`, `u`, `i`, `t`, `x`, `b`, `d`, `as` or `a{sv}`, an object whose values may be of any type and come as a table, tables in it as well, since 0.19, or `aa{sv}`, a list of such objects, since 0.23; a name does not begin with `_`. TurboJedi checks the values of every caller by them: a key not told, a value of another type or an argument required and not given is refused with `InvalidArgs` before the method runs, an integer of another type is taken when its value fits. `{}` is a method that takes no values; without `arguments` any values go to it as in 0.17 |

The effect is a promise of the plugin, not a sandbox: TurboJedi does not check what the Lua of a method does, a plugin
runs with the rights of the user anyway. The server of MCP keeps an agent to what the plugin has promised, it does not
keep the code from doing more. A wrong option is an error of loading the plugin, told in the console, and the plugin
has none of its methods then.

## The console

`print()` of a plugin cannot write to the screen, Turbo Vision has it: its values, a tab between them, go to the
console of TurboJedi as a line with the name of the plugin. `log(text)` does the same, `log(text, { problem = true })`
leaves the line unread so that the status line calls for it. The console has the errors of the plugins as well, the
problems of the start and what callers of D-Bus have done.

At start it tells every plugin: the file it is loaded from and what it has set, handlers of the menu, watches, methods
for `Invoke()`, or that it has set nothing and so has nothing to offer here; a plugin left out by an empty file of its
name, and why one has failed. The plugins of the package tell their own reason as they decide, `fail2ban is not
installed`, `no arrakis.conf`, the file and the service Arrakis talks to; a plugin of your own does well to tell its
own too, by `log()`.

It is a watch of TurboJedi itself, `turbojedi` with the key `console`: Plugins → Console or F12 shows it, `ListWatches()`
and `GetWatchLines()` of D-Bus read it, a layout keeps the window of its lines. Nobody removes it, F8 in its lines
clears them. `turbojedi` is no name for a plugin: a file of that name is left out.

## Watches

A watch is a line in the list of watches, F12 or Plugins → Watches, with a status the plugin tells and lines it adds:
the console above is one. The status line says `Watch 2/5 *` while there are any: two of five watches have lines not
read yet, the star stays until the list has been looked at. A click on it opens the list.

A plugin makes one by `watch(options)` and feeds it itself, from a request, a timer, a command: the jobs of Arrakis
are such watches, a line each with the answer in it. `watch:follow(options, func, ...)` lets the journal feed it too,
see below.

```lua
local job = turbojedi.watch({ title = 'backup of /srv' })

job:status('running')
turbojedi.timeout(60000, function() job:status('done') job:add('backup of /srv is over') end)
```

| Option | |
|---|---|
| `title` | the name of the watch in the list, needed |
| `key` | what the watch is to the plugin, unique among its watches: a layout finds the window of its lines by it. Without one, by its title and its place among the ones of the same title, which holds while the plugin sets them in the same order. A key taken by another watch of the plugin is an error |
| `window` | `'current'`, by default: the window of the menu is the window of the watch while it is open; `'new'`: a window of its own, opened when needed |
| `context` | data a layout keeps to get the watch back, see Layouts below |
| `removed` | `removed(watch, layout)`, once the user has removed the watch in the list, or, with `layout` `true`, another layout opened has taken it away, see Layouts below: the plugin forgets it, its methods do nothing anymore. Told of a layout before `on('restore')` gives the watches of that one back, since 0.25; until then of the user alone. Not called for `watch:remove()` of the plugin, which knows, nor for a watch TurboJedi stops, which stays in the list as failed until the user removes it |

`watch()` reads no journal: an option of a filter, `skipped` or `from` is for `watch:follow()` and an error there. A
line added with an entry goes to that entry in the window of the watch, the one of the menu it has been made in.

### Following the journal

```lua
local count = 0

local restarts = turbojedi.watch({ title = 'nginx restarts' })

restarts:follow({ matches = { _SYSTEMD_UNIT = 'nginx.service' }, text = 'Started' },
  function(entry, watch)
    count = count + 1
    watch:status(('%d restarts, last at %s'):format(count, os.date('%H:%M', entry.__REALTIME_TIMESTAMP // 1000000)))
    watch:add('restarted: ' .. entry.MESSAGE, entry)
  end)
```

This is for the time TurboJedi is open: alerts while you work in it, counts, a mark on what matters. It is not a
monitoring of the server: closed TurboJedi or a broken SSH connection watch nothing.

`watch:follow(options, func, ...)` takes a filter of the same options as `open` and `query`, `matches`, `text` with
`regex`, `exclude` and `case`, `priority`, and two of its own:

| Option | |
|---|---|
| `skipped` | `skipped(gap, watch, ...)`, when the watch has not seen a part of the journal |
| `from` | the place a layout has kept, given by `on('restore')`: the watch goes on after that entry. Or an entry, or its `__CURSOR`: the watch reads from it on, the entry itself first when it is of the filter, then the next ones up to the end and on as they come. An entry the journal of the watch does not have makes `follow()` give `nil` and the reason |

- The watch starts at the end of the journal, or at the entry of `from`: what has been there before it is not its
  business, so it takes neither `since` nor `until`. From an old entry it catches up as a watch a layout gives back
  does, see Gaps. Called while loading, it follows the journal of this machine; in an action or a method of the bus, the
  journal of its window; in a callback of a watch, the journal of that watch.
- A watch follows one journal: a second `follow()` of it is an error. Its window is the one the watch has been made
  with, `mark` and the entries of its lines go there.
- `func(entry, watch, ...)` gets the entry as a handler does, the watch itself, the same table every time, and the
  values after the function.
- A callback runs only when no dialog is open, as the ones of `poll` do. It may use the dialogs and the commands, and
  `mark`, which marks in the window of the watch: when the watch has no window, `mark(entry, { open = true })` opens one,
  without it `mark` gives `nil` and the reason.
- `follow()` gives the watch, or `nil` and the reason when the journal cannot be opened; the watch stays as it is then,
  without the journal, and the plugin removes it or tells the reason in it.
- `watch(options, func, ...)` with a function and the filter among the options, the way 0.15 has had it, still makes a
  watch and follows the journal at once; `nil` and the reason, and no watch, when the journal cannot be opened. A
  plugin for both 0.15 and 0.16 keeps that form.

### Methods

| Method | |
|---|---|
| `watch:follow(options, func, ...)` | the journal feeds the watch, see Following the journal above |
| `watch:status(text)` | the status of the watch in the list |
| `watch:add(text, entry, options)` | a line of the watch with its time, of one or several lines of text; with an entry, Enter on it goes to the entry in the window of the watch. `{ action = func }` makes Enter or a double click on it call `func(watch, line)` instead, as an action of the journal the watch has been made in: dialogs and commands, `query`, `unique` and `open` of that journal, `open { window = true }` from the filter of the watch, of the window it has been made in while it follows nothing, `mark` in the window of the watch; the answer of Arrakis with a line for a question for one. `{ raise = true }` brings the list up with a bell, the watch red and blinking until its lines are read; `{ quiet = true }` adds it read, for a list of a state that changes all the time and is not news. The number of the line |
| `watch:delete(line)` | the line of a number `add` has given |
| `watch:clear()` | all its lines |
| `watch:context(table)` | the data a layout keeps from now on |
| `watch:remove()` | the watch goes, with its lines |

- TurboJedi tells the terminal about a watch a line of `{ raise = true }` has raised and one that has failed or lost
  its journal; a plugin has nothing to do for it. The terminal is asked at the start, so over SSH and `sudo` as well,
  and the first way it takes is used:
  - [Rex](https://www.superlogical.com/rex) by the
    [Program Status Protocol](https://www.superlogical.com/rex/docs/build/program-status), OSC 7501: a record, done or
    error, on the tab and in its list of sessions while the user is in another one; it goes once the lines are read or
    the watch is removed, all of them with TurboJedi;
  - kitty and any terminal that answers the question of [OSC 99](https://sw.kovidgoyal.net/kitty/desktop-notifications/):
    a notification of the watch while its window is not in focus, critical for a failure, replaced by the next line and
    closed once the lines are read;
  - iTerm2, Ghostty and WezTerm, known by their answer to XTVERSION: a notification of OSC 9 for each line and failure;
    iTerm2 jumps in the dock and shows the count of such watches in a badge;
  - foot, and GNOME Terminal, Ptyxis and the others of VTE that have the patch of Fedora or Ubuntu: a notification of
    OSC 777 with a title;
  - iTerm2 and WezTerm keep the count in the user variable `turbojedi_watches` as well, empty without any, for the
    scripts of the user, `user-var-changed` of `wezterm.lua` for one.

  The title of the window counts them in any terminal as well, `TurboJedi (2)`, and is `TurboJedi` again without any.
  Behind tmux the terminal is asked and told through it when tmux passes the sequences of the pane on: `set -g
  allow-passthrough all` in `~/.tmux.conf`, or `on` for a pane that is seen. The badge and the variable are left out
  there, one for all the panes; the title goes to tmux as the title of the pane, to the terminal with `set -g
  set-titles on`. Other terminals, screen and tmux without it are told nothing but the title.
- A watch keeps its last 1000 lines. What it writes and how often is up to the plugin: a log of every entry, a line
  with a count, several lines of text.
- In the list, Enter shows the lines of a watch, Delete or Backspace removes it after a question. In the lines, Enter
  or a double click calls the action of a line or goes to its entry, Delete or Backspace takes a line away, F8 clears them; a line is read once it has been shown. The
  status line of both windows tells their keys, its items are clicked as well; Backspace is the key a Mac calls delete.
- U in either window turns the times of all the watches over between the local zone and UTC, the status line tells
  which one it is and a layout keeps it. The times the windows show follow at once; a plugin that writes times into its
  status and lines takes them from `turbojedi.date()`, the ones written already stay as they are.
- A callback of `watch:follow()` that fails leaves its watch failed: it reads nothing more, its lines and the error stay in
  the list until it is removed. A watch whose journal has gone, a directory unmounted, is stopped the same way.
- Methods of a watch removed meanwhile, by the user in the list for one, do nothing; `removed` of its options tells the
  plugin the user has removed it.

### Gaps

Of `watch:follow()`. When the plugin takes the entries slower than they come and does not catch up for a minute, the watch jumps to the
end of the journal; when the entry it has read last is gone, a vacuum or a file deleted, it goes on after its time.
Either way `skipped(gap, watch, ...)` is told, and the list shows the gaps with the watch whether the plugin asks or not:

- `gap.since` and `gap.till` are microseconds of the entries around the part not seen. The range is rough: the clocks
  of a merged journal go their own ways. How many entries of the filter were there is not known.
- `gap.uncertain` is `true` when nothing may as well be missing: older entries are still there, only the one read
  last is not.

### Layouts

A layout keeps the watches that have a `context`, by File → Save layout and on exit in `last.jedi`, and gives them back
to their plugins when it is opened:

```lua
local function keep(context, position)
  local watch = turbojedi.watch({ title = 'context ' .. context.id, context = context })
  return watch:follow({ matches = { CONTEXT_UUID = context.id }, from = position }, callback)
end

-- A layout opened: the plugin decides whether the watch comes back and from where
turbojedi.on('restore', function(context, position)
  keep(context, position)
end)
```

- `context` is data only: strings, numbers, booleans and tables of them, keys of strings and integers, up to 8 tables
  deep and 64 KiB. Anything else is an error at once, so a watch never drops out of a layout for its context.
- `position` is where a watch has stopped following, `nil` for one that has not followed a journal: the entry given to
  its callback last, kept by TurboJedi at the moment the layout is saved. With `from = position` the watch goes on after it and gets what has come while TurboJedi was closed;
  without it, from the end. The place means the entry has come to the callback, not that what the callback has started
  is done: a request of `fetch` not answered before the exit is not made again. A plugin that needs that keeps what is
  not confirmed in its context.
- The lines of the watches are not kept. A plugin that wants its own history keeps it in a file and its name in the
  context.
- Watches set while a plugin is loaded belong to it and stay when another layout is opened; the ones of actions and
  callbacks belong to the layout and go with it, `removed` of their options tells it. A line of a plugin that is not
  there stays in the list as stopped and goes on into the next layout, until the plugin is back or the line is removed.

## Examples

### The unit and the process of an entry

`030-systemd.lua` of the package only looks, nothing is changed. For an entry of this machine:

- Status of the unit, `systemctl status`, in a window
- Copy status of the unit, the same text put to the clipboard
- Unit file of the unit, `systemctl cat`, in a window
- Process in `htop`, or in `top` without it, on the terminal, while the process of the entry still runs as the same
  program

```lua
local viewer = turbojedi.which('htop') and 'htop' or 'top'

local function top(pid)
  turbojedi.execute({ viewer, '-p', pid }, { mode = 'terminal' })
end

local function actions(entry, menu, context)
  if context.source ~= 'local' then
    return
  end

  local pid  = entry._PID
  local name = entry._COMM

  if (type(pid) == 'string') and (type(name) == 'string') then
    local comm = io.open('/proc/' .. pid .. '/comm')

    if comm then
      local current = comm:read('l')
      comm:close()

      if current == name then
        menu:add('Process ' .. pid .. ' (' .. name .. ') in ' .. viewer, top, pid)
      end
    end
  end
end

turbojedi.on('actions', actions)
```

### Addresses

`040-network.lua` of the package gives a submenu to every address of the message, IPv4 or IPv6, with its actions:
Route (`ip route get`), Lookup (`host`, or `getent hosts` without it), Whois, Ping (four of them), Trace path
(`tracepath -n`) and Copy. Only the actions whose programs are installed are there, so the menu stays short when an
entry has several addresses.

### Core dumps

`050-coredump.lua` of the package acts on an entry of systemd-coredump. The PID and the time of the dump pick that dump
alone, a PID alone may stand for several: Core dump shows `coredumpctl info` in a window, Copy puts it to the clipboard,
Debug runs `coredumpctl debug` on the terminal when gdb is installed and the journal is of this machine, where the core
file is.

### fail2ban

`060-fail2ban.lua` of the package, for root where `fail2ban-client` is installed, gives a submenu of Status, Ban and
Unban to every address in the message, `fail2ban 203.0.113.5`. The status tells the jails the address is banned in now, by the list `fail2ban-client
status` gives of each, an IPv6 address in either form. Ban asks for the jail, starting on `sshd` for an entry of sshd, `sshd-session` or `sshd-auth`, and for a
confirmation, which warns when the address is the one of your own SSH session: a ban of the wrong address locks its
user out. An address of this machine itself, such as the one sshd tells as `to`, gets no items. `fail2ban-client`
answers nobody but root, so a TurboJedi of another user has no items of it.

### Arrakis

`020-arrakis/` of the package explains the marked entries, or the entry and what has come before it, by a language
model behind the HTTP API of OpenAI, Anthropic or Gemini that `arrakis.conf` tells; see [ARRAKIS.md](ARRAKIS.md). In the Plugins menu it explains
the errors of the window by `query { window = true, priority = 'err' }`, and tells its settings.
Without the file it sends nothing. A plugin of `fetch()`, `query()`, a watch whose lines are the job and `message(text, title)`, the way a plugin
of your own may ask a service.

### SSH attacks

`/usr/share/turbojedi/examples/100-ssh.lua` watches the SSH server of this machine, where there is one, while TurboJedi
is open: what no single entry tells, an attack put together from many. Every address that fails to log in has a line in
the watch SSH attacks, the busiest on top: its failures in the last minute and in all, the user names it has tried, the
time of its last try; Enter goes to that entry. An address silent for ten minutes leaves the list. The status tells the
addresses, the failures of the last minute and the busiest one.

Two things bring the list of watches up with a bell: a login after failures of the same address, and an address that
tries more than 30 times a minute, once for it. A login from an address without failures is nobody's business. It only
looks: banning is the business of fail2ban.

One try may come in several lines, `Invalid user` and `Failed password for invalid user` of the same connection count
once; sshd of OpenSSH 9.8 and later logs as `sshd-session` and `sshd-auth`, all of them are watched. It is an example
since it watches and rings on every machine with sshd while TurboJedi is open.

A link to it turns it on and follows the updates of the package, for the whole machine:

```
sudo mkdir -p /usr/local/share/turbojedi/plugins
sudo ln -s /usr/share/turbojedi/examples/100-ssh.lua /usr/local/share/turbojedi/plugins/
```

or for one user alone:

```
mkdir -p ~/.config/turbojedi/plugins
ln -s /usr/share/turbojedi/examples/100-ssh.lua ~/.config/turbojedi/plugins/
```

TurboJedi reads plugins at start, it takes the plugin when started again. Removing the link takes it away, a link left
behind by a removed package is told about at start. A build installed by `make install` has the examples in
`/usr/local/share/turbojedi/examples`.

### Block devices

`/usr/share/turbojedi/examples/100-storage.lua` gives an item to every block device an entry of the kernel or smartd
names, `[sda]`, `dev nvme0n1`, `(sda1)`, when the system has it, a submenu of Device (`lsblk`), Mounts (`findmnt`), udev
(`udevadm info`), SMART (`smartctl -a` of the disk, root) and Copy. It is an example since a name of a device comes up
in messages that tell nothing about it.

### Asterisk

`/usr/share/turbojedi/examples/100-asterisk.lua` gives a submenu to every object an entry of Asterisk names, with its
actions:

| Object | As the entry has it | Actions |
|---|---|---|
| Call | `VERBOSE[1234][C-0000001a]` | History, Mark history, Previous mention, Copy, Watch |
| Channel | `PJSIP/2505-0000002b`, `Local/1@ctx-0000000a;1` | Show (`core show channel`), Hang up, and the ones of a call |
| Endpoint | the one of a PJSIP channel, `Endpoint 2505 is now ...` | Show (`pjsip show endpoint`), Qualify |
| AOR | `Contact 2505/sip:... is now ...` | Show (`pjsip show aor`) |
| Module | `res_stir_shaken` in a message of the loader or a module | Show (`module show like`), Load, Reload |
| Dialplan | `Executing [2505@from-internal:1]` | Show (`dialplan show`) |

The commands go to the Asterisk of this machine through `asterisk -rx`, root or the group asterisk; the CLI is the one
in the `PATH`, or of a build of its own in `/opt/asterisk/sbin`, `/usr/local/sbin` or `/opt/asterisk/bin`, out of the
`PATH` of `sudo`; the console tells which one, or that there is none. A journal of another
machine has only the actions of calls and channels in the journal. A value of the entry takes part in a command only
when the CLI would take it as one argument. Hang up, Load and Reload ask first; it is an example since they change the
PBX.

A call has Watch as well: a watch of it in the list, a line for every mention from its first one on, the status telling
the steps of its dialplan and the last thing said; a layout keeps it. The Plugins menu finds calls in the journal of the
window: Calls of a number, the ones an extension of the number has taken in the dialplan and the ones an endpoint of it
has made, and Call by its identifier. Asterisk counts its calls from `C-00000001` again once started anew, so a call
is of its process as well: the list tells apart two calls of one identifier.

For an agent, see [MCP.md](MCP.md), the same as methods: `calls` of a number, `call`, what a call has been, its
channels in the order they have come and the steps of its dialplan, and `watch` of a call. They read the journal and set
a watch, the CLI is left to the user.

### Alerts

`/usr/share/turbojedi/examples/100-alert.lua` watches the journal by the rules of `~/.config/turbojedi/alert.conf`:
a watch for every rule, its count and last time in the status, the entries in its lines, the gaps said there too.
Without the file it does nothing.

```
[nginx restarts]
unit = nginx.service
text = Started

[disk errors]
identifier = kernel
text       = I/O error|EXT4-fs error
regex      = yes
raise      = yes
```

A rule takes `unit`, `identifier`, `priority` (up to a level: `err`, `warning`...), `match = FIELD=VALUE` (several
times), `text` with `regex = yes` and `case = yes`, and `raise = yes` to bring the list up with a bell for every entry.
It is linked as the one of SSH attacks above.

### Chat

`/usr/share/turbojedi/examples/100-chat.lua` sends the entry under the cursor, or the marked ones, to a chat through its
webhook: Slack, Mattermost, Rocket.Chat, Discord, Telegram or ntfy. Send to chat shows the line of the entry to add a
word to before it goes; Send N marked to chat asks first. Nothing waits for the chat, only a failure is told about.
It is an example since the entries leave the machine.

The chat is told by `~/.config/turbojedi/chat.conf` of the user who runs TurboJedi; without the file the plugin adds
nothing:

```
url    = https://chat.example.com/hooks/xxxxxxxxxxxxxxxx
format = slack
```

| `format` | `url` | more |
|---|---|---|
| `slack` | the incoming webhook of Slack, Mattermost or Rocket.Chat | |
| `discord` | the webhook of the channel | |
| `telegram` | `https://api.telegram.org/bot<token>/sendMessage` | `chat = <id of the chat>` |
| `ntfy` | `https://ntfy.sh/<topic>` or a server of your own | `token = <access token>` when the topic needs one |

`token` gives the header `Authorization: Bearer` to any of them. The file holds a secret: `chmod 600`. It is linked as
the one of SSH attacks above.

### A module of your own

`~/.config/turbojedi/plugins/lib/hosts.lua`:

```lua
local hosts = { }

function hosts.name(address)
  local how, code, text = turbojedi.execute({ 'getent', 'hosts', address }, { mode = 'capture', timeout = 3 })
  return (how == 'exit') and (code == 0) and text:match('^%S+%s+(%S+)') or nil
end

return hosts
```

`~/.config/turbojedi/plugins/200-hosts.lua`:

```lua
local hosts = require('hosts')

turbojedi.on('actions', function(entry, menu)
  for found in turbojedi.matches(entry.MESSAGE, [[\b(?:\d{1,3}\.){3}\d{1,3}\b]]) do
    menu:add('Name of ' .. found[0], function(address)
      turbojedi.message(address .. ' is ' .. (hosts.name(address) or 'unknown'))
    end, found[0])
  end
end)
```
