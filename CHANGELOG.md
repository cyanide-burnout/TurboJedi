# Changes of TurboJedi

Every release has a theme of its own, the patch releases after it finish the same one. Packages of every release are on
the [releases page](https://github.com/cyanide-burnout/TurboJedi/releases).

## 0.25 — 2027-01-01

The whole of TurboJedi read through once more, from the journal to the packages, and what has been found put right;
Arrakis talks to the models of Google as well.

- Arrakis takes the models of Gemini by the API of Google, `https://generativelanguage.googleapis.com/v1/interactions`
  with a key of Google AI Studio, the tools and the questions about an answer included; every request tells the service
  to keep nothing. See [Gemini](Documentation/ARRAKIS.md#gemini)
- A rare filter reads its history by steps, the windows go on meanwhile; a moment far from what the window has read
  opens the window around it; a search goes on through the history with Cancel, in Marked only it stays among the marked
  entries
- Texts of a filter without the case find Cyrillic, Greek and any other alphabet, not Latin alone; a long line with many
  colors is drawn without a delay
- The simple filter fits a terminal of 80 columns, and a value too long for it opens in the full one instead of being cut
- A layout is written aside and put in place once whole: a full disk leaves the one there was; `-D` with a relative path
  is kept whole in it
- The wheel and the arrows go through a long answer in a watch line by line, and a watch calls no more once the line it
  has called for is gone
- Under sudo the ban of fail2ban warns of the address of your own SSH session, which sudo hides; addresses with a port,
  at the end of a sentence or as `::ffff:` are found by the plugins of the network and of fail2ban
- Arrakis keeps the renewed token of a ChatGPT sign-in when it could not be written at once, and bytes of an entry that
  are not UTF-8 no longer make a service refuse the request. An entry of several bookmarks is told once
- Check for updates tells a release once its packages are there, the one `install.sh` takes; a check cut off by the exit
  is made on the next start, and what one TurboJedi has found the others tell as well
- Under sudo plugins are read from the very place that has been checked, tmux is asked as the user it belongs to, and a
  command of a plugin that cannot be killed no longer hangs the screen
- D-Bus: methods after a user mistyped in a file of `allow.d` are given to nobody, not to the user before; the entries
  of an answer take 16 MiB at most, go on with `before` or `after`, and an entry larger than that by itself comes with
  its longest values cut instead of taking TurboJedi off the bus, see [DBUS.md](Documentation/DBUS.md); a plugin that
  waits inside of a call no longer breaks the call
- Plugins: `removed(watch, layout)` tells of a watch another layout has taken away too; a plugin that fails to load
  leaves nothing of itself; `fetch()` of this machine goes past the proxy of the environment. See
  [LUA.md](Documentation/LUA.md)
- `make install` takes `DESTDIR` and `PREFIX` together; `arrakis-local.sh --remove` takes away what a run stopped halfway
  has left

## 0.24 — 2026-12-12

TurboJedi itself never goes to the network: a newer release and the announcements of the project come from a plugin of
the package, written with the functions every plugin has, and the ones it has wanted are there for every plugin now.

- Check for updates is the plugin `070-github.lua` of the package now, TurboJedi itself never goes to the network: a
  newer release, or the package of another distribution after an upgrade of the system, is a line of the watch GitHub
  that brings the list of watches up, Enter on it copies the address or the command of the install script. Check for
  updates has moved from the Help menu to the Plugins menu, its dialog has Copy URL and Copy command; the choice of
  the check on start in `update.conf` is kept
- The announcements of the project: the open discussions of Announcements on GitHub are lines of the watch GitHub, a
  new one brings the list up, a closed one leaves it. See [Check for updates](Documentation/USAGE.md#check-for-updates)
- The first start asks once what to check once a day, Updates and Announcements, each with a mark, none ticked until
  you tick it; Settings... in the Plugins menu shows the same list, Esc there leaves the choice as it is
- Plugins: `choose()` ticks several items with `{ multiple = true }`, `message()` takes buttons of its own with
  `{ buttons = { ... } }`; `turbojedi.target`, the distribution a package is built for, and `turbojedi.repository`,
  the address on GitHub the build comes from. See [LUA.md](Documentation/LUA.md)
- A survey of how TurboJedi is used, the
  [polls](https://github.com/cyanide-burnout/TurboJedi/discussions/6) in the Discussions of the project

## 0.23.1 — 2026-12-11

- Packages for Fedora 45 on amd64 and arm64, `install.sh` and Check for updates take them; thanks to Aleksandr
  Stepchenko ([astepchenko](https://github.com/astepchenko)), who has asked for them
- TurboJedi builds with Lua 5.5 as well as 5.4, Fedora 45 has 5.5 alone; LUA.md tells how a plugin runs on both
- ARRAKIS.md tells the models of Arrakis as the manifest has them, `arrakis-s` the one that suggests windows

## 0.23 — 2026-12-10

A method of a plugin is written once: a program on the bus, an agent over MCP and the model of Arrakis call the same
one, its values checked the same way, its effect telling all of them what it does.

- The methods of `on('invoke')` that tell what they do and only read, `effect = 'none'`, are tools of the model of
  Arrakis, one tool for a method, `plugin_method`, its arguments as JSON Schema; the answer goes to the model within
  `budget`, an entry of it numbered as one of `read_journal` and a line of the watch, a time in microseconds with its
  text. The model reads the bookmarks so, `bookmarks_topics`, `bookmarks_bookmarks` and `bookmarks_bookmark`. A method
  of `screen` or `system`, or of no effect told, is not offered: a text in the journal could ask the model to call it
- Plugins: `turbojedi.methods()` lists the methods of the plugins loaded, `turbojedi.invoke()` calls one from an
  action, in its window, its values checked as `Invoke()` of D-Bus checks them; the type `aa{sv}`, a list of objects,
  for the arguments of a method on the bus and over MCP as well
- Arrakis offers the method `explain`: entries, or notes kept over time with their entries, explained by the model for
  another plugin, a program on the bus or an agent over MCP. Called over the bus it opens no window and the answer
  stays in the watch; notes past `budget` are told by their texts, then by a sample over their time with how many
  there are by day, week or month
- A list of bookmarks has Ask ... about them for every plugin with a method `explain`, Ask Arrakis about them among
  them; `Bookmarks.items` of 0.18 is gone, a plugin offers `explain` instead

## 0.22 — 2026-12-07

Arrakis looks into the journal by itself: it reads more of it before it answers, suggests windows to look further in
and goes on with them as you choose; the terminal tells about the watches while you are elsewhere.

- Arrakis gives the model tools, `read_journal` of a filter or around an entry and `field_values` of a field, and the
  model reads what it needs before it answers, 8 turns of calls at most, the entries it reads numbered on after the
  ones of the request; Anthropic, OpenAI Responses and a server of the API of OpenAI started for tools take them,
  `tools = yes|no` in `arrakis.conf`, Status tells it
- An answer suggests up to three windows of the journal, a list in its dialog under the text: Enter on one opens it or
  asks Arrakis about it, its entries going to the model as the next question of the conversation. `windows = no` sends
  the instructions without them, for a model of your own not taught on them; `arrakis-local.sh` writes it for a model
  the manifest tells no windows of and refuses one taught on other windows than the ones of the plugin
- Ask... of the Plugins menu takes a question of your own about the journal of the window, with its newest entries
- Plugins: `message()` with `input` takes `items`, a list between the text and the line, and gives `nil` and the index
  of the one chosen; the action of a line of a watch runs in the journal the watch has been made in, `query()` and
  `open()` there; `fetch()` takes `socket`, a Unix socket of this machine, such as the one of Rex Server or Docker
- Watches tell about themselves outside TurboJedi: in a terminal of [Rex](https://www.superlogical.com/rex) the tab of
  TurboJedi, asked for by OSC 7501 and so over SSH and sudo too, tells a new important line and a watch that has failed
  and is cleared once read; kitty, iTerm2, Ghostty, WezTerm, foot and GNOME Terminal show a notification of it, OSC 9,
  99 or 777, and the title of the window counts the watches that call in any terminal, TurboJedi (2)
- While TurboJedi waits with a dialog, for a journal or for an answer to a plugin, Ghostty 1.2, kitty 0.47 and iTerm2
  3.6.6 show a progress bar of it, OSC 9;4. Behind tmux that passes the sequences of the pane on,
  `set -g allow-passthrough all`, the terminal is asked and told through it
- deb-get installs TurboJedi on Debian and Ubuntu; ARRAKIS.md tells Ollama Cloud with a key of the account

## 0.21 — 2026-12-04

Arrakis without a service of one's own to pay for: models of its own on the machine itself, or the ChatGPT plan you
have. Thanks to Dmitry Teplitsky, who has taught the models on journals and tried the installer on his machines.

- `arrakis-local.sh` sets up a model of Arrakis taught to explain journals, of 0.8 to 5.3 GB, on the CPU of the machine
  with nothing leaving it: the models of the manifest on Hugging Face, the best one the free memory carries or the one
  of `--model`, llama-server of the system of the release the models are evaluated with or a later one, else that
  release downloaded, `--llama PATH` another one, every file checked by its sha256, a service of systemd, of systemd
  `--user` or a launch agent on macOS, an engine for each language of the model; `--gpu` puts the layers on a GPU,
  `--dry-run` tells the plan, `--remove` takes it all away. ARRAKIS.md tells which model to take
- `arrakis-chatgpt.py` signs in with ChatGPT, Plus or Pro, instead of a key of the API paid by its tokens: on your
  computer, Linux, macOS or Windows, and puts the tokens and the engines on a server over `ssh`, `--remote`, or on this
  machine, `--local`. ChatGPT shows each machine as TurboJedi on its name, with tokens of its own; an engine for every
  model chosen, `--models` chooses them anew without a sign-in when OpenAI changes the list, `--remove` takes it away.
  The plugin renews the token by itself, several runs of TurboJedi in turn; `format = responses` and `token` take
  another service of OAuth 2 as well
- Engines in `arrakis.d` beside `arrakis.conf`, a file each, the one of an installer dropped and taken away without
  touching `arrakis.conf`; the engine chosen and the addresses said yes to are kept in `arrakis.conf` of the state,
  `~/.local/state/turbojedi`
- Plugins: `turbojedi.lock()` takes a file for this run alone, `turbojedi.notify()` calls back when another process has
  written it, `turbojedi.list()` gives the files of a directory, `settings()` and `where()` take `{ state = true }`
- Layouts leave out a value that would not read back, one with a line break, and tell it in a comment; a last layout
  that cannot be read is kept as `last.jedi.bad`
- The replies of D-Bus write the bytes of a string that is not UTF-8 as `\xNN` instead of failing the whole reply
- `make prepare` needs none of the libraries, it only fetches what the build takes

## 0.20 — 2026-11-25

Filters past what journald can do: a chain of fields and texts to show or to leave out, as a firewall writes its rules.
Thanks to NoN, whose review on Habr asked for all of it and whose notation the chain took.

- One window of the filter, F4, F3 on the levels: the simple filter of a value of each field of Source, PID, a text and
  the levels, or Advanced..., the rules of a field or a text with `not` before the value, the lists of the fields and
  values of the journal, the levels and the times; it opens the simple one when that shows the whole filter. F7 is
  Source, the journals. A rule of the list comes back into its line by a double click or Space to be changed, Delete
  takes it out
- `FIELD!=VALUE` leaves out the entries of a value, every value of a field that comes several times looked at;
  `FIELD=*` takes the entries that have the field, `FIELD!=*` the ones that have it not, so `EXIT_CODE!=killed
  EXIT_CODE=*` is the field there and not equal. Texts to show or to leave out, `/start/ !/restart/`, plain or an
  expression of PCRE2. journald matches only FIELD=VALUE: the rest is checked by TurboJedi, and `FIELD=*` goes to the
  journal as the values its index has for the field, so a rare field is found far back without reading the journal
  through; the older entries come by steps between the polls, LOADING in the status line
- The chain is written as the title of a window writes it, on the command line as well:
  `turbojedi -u foo /start/ '!/restart/' _PID!=123`; layouts, Lua, D-Bus and `turbojedi-mcp.py` take it, a layout of
  0.19 is read
- After a change of the filter, the journals or the range a window stays on the entry it has been on, the nearest one
  in time when the entry is left out; Ctrl-Z goes back to the filter before and to the entry there, Ctrl-Y forward again
- The window of an entry: the time and the cursor on top, the fields of the program, then those of journald; Show
  narrows the window to a field, Hide leaves its value out, as Apply as filter of Wireshark does; both are off on a
  field the journal takes no match of. A filter on a binary field no longer looks for the text `[N bytes]`
- The name of an instance of root started by `sudo` on the bus tells the user of sudo, `U1000.P4242`, the user it
  answers; `turbojedi-mcp.py` takes the only instance of its user without `pid`, and a refusal tells whose instance it is

## 0.19 — 2026-11-22

Plugins of many files, a folder or a ZIP archive with resources of their own, and the inside of TurboJedi put in order.

- A plugin of a folder with `init.lua` or of a ZIP archive: `require('name.x')` gives a module of it, named after the
  plugin, so that two plugins never share one by chance and a folder or an archive renamed keeps working. An archive is
  read when the plugin loads, one that unpacks to more than 64 MiB is left out; a plugin that fails to load leaves none
  of its modules behind. An error tells its place, `010-bookmarks/base.lua:12:` or `010-bookmarks.zip:base.lua:12:`;
  see A plugin of many files in `Documentation/LUA.md`
- `resource(name)` gives a file of the folder or the archive of the plugin whose code calls it, the text of a prompt, a
  schema or a template, 16 MiB at most; under root, a file only root can change
- Bookmarks and Arrakis are plugins of folders, `010-bookmarks/` and `020-arrakis/`, their parts in modules and the
  prompts of Arrakis in `prompts/`. `make install` puts the folders of the plugins of the package anew and removes
  `010-bookmarks.lua` and `020-arrakis.lua` of 0.18
- An argument of a method of `a{sv}`: an object of any values, the objects in it as tables. `turbojedi-mcp.py` gives an
  agent an object for it and converts the values for a method that has declared no arguments the same way; `null`, a
  whole number past 64 bits and objects and lists in one another deeper than 16 are refused with the reason
- The base of bookmarks is among the data of the user, `~/.local/share/turbojedi/bookmarks.sqlite` by
  `XDG_DATA_HOME`, and the last layout in its state, `~/.local/state/turbojedi/last.jedi` by `XDG_STATE_HOME`; the first
  start moves them from `~/.config/turbojedi/` of 0.18. `settings()` and `where()` take `{ data = true }` for a file of
  data of a plugin, a base of SQLite for one
- libzip is needed to build TurboJedi, libzip-dev, libzip-devel or libzip of the distribution; the packages depend on it
- The loader of the plugins, the methods and the menus of the scripts, the window of the journal and the service of
  D-Bus are in files of their parts, none of them past about 700 lines

## 0.18 — 2026-11-20

Methods of plugins for agents, and bookmarks: what an investigation has found stays, with a comment and a topic.

- Methods of plugins: `on('invoke', name, func, options)` tells what a method does and takes, `description`, `effect`
  (`none`, `screen` or `system`) and `arguments`, and the bus checks the values by them; `ListMethods()` names the
  methods a caller may call, `Invoke()` runs one, in the window of `_window` when it is given, and `left()` tells how
  much of its 30 seconds a method has. Keys of the values beginning with `_` are of TurboJedi, a wrong value gives
  `InvalidArgs`
- `turbojedi-mcp.py`: `list_methods` and `invoke` give an agent the methods that read or change the screen, never one
  of `system`; `list_instances` names the methods of each instance
- A watch starts from an entry, `from`, and its plugin is told when the user removes it, `removed(watch)`
- Bookmarks, `010-bookmarks.lua`: an entry or a selection kept with a comment and a topic, the copies of its entries
  with it after the journal has rotated, in `~/.config/turbojedi/bookmarks.sqlite` of the user, under `sudo` too.
  Actions tell the bookmark of an entry, Comment, Topic and Remove bookmark; the same selection again gives its bookmark
  to change, selected entries are taken out of their bookmarks. The Plugins menu lists them, all, without a topic or
  of a topic, finds them by words, and keeps the topics; a list shows them in a watch or marks them in the window. An
  agent reads them, `topics`, `bookmarks` and `bookmark`; see `Documentation/BOOKMARKS.md`
- Ask Arrakis about them, in a list of bookmarks: the model is told the bookmarks with their comments and the first
  copies of their entries, rotated ones included, and asked what they have in common and whether it comes back and
  when. A large list loses detail before time, down to a sample evenly over the time with how many there are by day,
  and the model is told so. Other plugins add items to a list of bookmarks by `Bookmarks.items`
- Ctrl-D shows the marked lines only, ◆ in the title and MARKED in the status line; a click on ◇ or ◆ turns it
- Submenus: `menu:sub(title)` in Actions, a title of a list in `on('menu')` for the Plugins menu, Right opens one at
  any depth; `popup(items, title)` asks for one of a few actions in a menu instead of a list. The addresses, the
  devices, fail2ban and the objects of Asterisk have their actions in submenus, an item with a submenu names its plugin
  before ►, and `ListActions()` tells the `path` of an item
- Arrakis: several models in `arrakis.conf`, a `[name]` for each, Choose the model in the Plugins menu, the title of a
  job names its model; Status in place of Settings; `budget` is 2000 at least
- fail2ban: Status of an address tells the jails it is banned in now
- The Asterisk example: the calls of a number and a call by its identifier in the Plugins menu and for an agent, a watch
  of a call
- SQLite for plugins: lsqlite3 0.9.6 is built into TurboJedi with the SQLite of the system, `require('lsqlite3')`; the
  Makefile fetches it with curl and checks its SHA-256, `make prepare` does that alone. `where(name)` tells the path of
  a file of settings, `settings(name, text, { private = true })` writes it 0600
- The plugins of the package are numbered anew, `010-bookmarks.lua`, `020-arrakis.lua`, `030-systemd.lua`,
  `040-network.lua`, `050-coredump.lua`, `060-fail2ban.lua`, and a later directory takes the place of a plugin by its
  name whatever its number. `make install` removes the old names from its own directory; a copy of an older
  `make install` in `/usr/local/share/turbojedi/plugins` beside a package, `050-arrakis.lua` of 0.16 for one, takes the
  place of the one of the package and is to be removed by hand

## 0.17 — 2026-11-19

One interface of plugins, and the Plugins menu: what plugins do without an entry, the watches and the console.

- The Plugins menu, Alt-P: items plugins give by `on('menu', title, func, ...)`, run without an entry in the window of
  the journal on top, each named with its plugin on the right; Watches (F12) and Console have moved there from the
  Window menu, under the items of the plugins
- Arrakis in the Plugins menu: Explain the errors of the window sends the errors among what the window shows, its filter
  and its time, without marking them; Settings tells the settings in effect and the files they come from, and sends a
  short request to see that the service answers. Its items are named without the prefix Arrakis, the plugin stands on
  their right, and without settings Arrakis offers nothing at all
- lua-cjson of OpenResty is built into TurboJedi: `require('cjson')` works for every plugin whatever the distribution
  has, Arrakis included on Ubuntu 22.04, whose lua-cjson has no Lua 5.4; the packages recommend it no more. Thanks to
  konkere
- The policy of the bus for dbus-daemon older than 1.13.12, of Ubuntu 22.04 for one, which refused the one of 0.16 for
  its `send_destination_prefix`: the calls go by the interface of TurboJedi alone there, introspection is left out.
  The package of Ubuntu 22.04 has it, `make install` takes it by the version of dbus-daemon. Thanks to konkere
- One interface for plugins, a plugin of 0.16 needs these changes: `on('actions', func)`, `on('restore', func)` and
  `on('invoke', name, func)` take the places of `registerHandler`, `registerRestore` and `registerMethod`;
  `execute(argv, { mode = ... })` of `output`, `terminal` and `capture`, with the modes `background` (the default),
  `window`, `terminal` and `capture`, and `capture` gives `how, code, output, errors`; `timeout(milliseconds,
  [periodic,] func, ...)` takes the function last, a function second is a timer of once
- `query()` and `open()` with `window = true` start from the whole filter of the window, which the other options narrow;
  `unique(field)` tells the values a field has in the journal of the window, as `journalctl -F` does, so that a service
  whose instances name themselves after their numbers is found by all of them at once
- `choose()` is as wide as its title, and a title cut to fit the screen keeps a letter of Cyrillic or CJK before a Latin
  one cut away
- A directory of the settings removed while TurboJedi runs is made again on the next save without `sudo` too
- `make` takes the submodules a clone lacks, one made without `--recursive` or pulled since lua-cjson has come, and
  stops with the reason when git cannot; the sources are in folders of their components
- The documentation is in `Documentation/`: the usage, building, the plugins of the package, the interface of Lua,
  Arrakis, MCP and D-Bus in documents of their own, and a short README

## 0.16 — 2026-11-17

Arrakis: a language model explains the entries and answers questions about them; the timeline gets ranges, their
history and UTC.

- Arrakis, `050-arrakis.lua`: Actions → Arrakis: explain this entry, which takes along up to 30 entries of its unit
  before it and names the one chosen, or explain N marked entries. A language model behind the API of OpenAI or of
  Anthropic that `arrakis.conf` tells answers what has happened, the likely cause and what to check: llama-server,
  Ollama, vLLM, colibri, `fm serve` of macOS over SSH, OpenAI, Anthropic. Without the file nothing is offered and
  nothing leaves the machine. lua-cjson for Lua 5.4 is needed, the packages of Debian, Ubuntu and openSUSE recommend it
- The answer comes in a window with a line for a question under it: Ask sends the question with the entries, the answer
  and the questions before it, as a conversation of that job alone, and the next answer comes the same way. Copy puts
  the whole answer to the clipboard, PgUp and PgDn scroll a long one. A request waits in a window with a spinner, the
  seconds so far and Cancel, the journal windows go on behind it
- The answers, the questions and the entries an answer names are lines of a watch "Arrakis N" in F12: Enter on an answer
  or a question brings it back with a line for the next question, Enter on an entry goes to it
- An address of another machine is asked about before the first request; a yes is kept in
  `~/.config/turbojedi/arrakis-trusted.txt` and holds while `url` stays the same
- An answer cut at the limit of tokens says so, one of thinking only or an empty one fails and tells why; Anthropic gets
  2048 tokens by default. `tokens` bounds an answer, `prompt` gives instructions of one's own and `record` keeps every
  answer with its request, 0600, for teaching a model of one's own
- Under `sudo` Arrakis takes `arrakis.conf` of the user of sudo, its `prompt` and `record` left out, and keeps the yes
  in the home of that user
- Window → Console: `print()` and `log()` of the plugins, their errors, the problems of the start, what each plugin has
  been loaded from and why one offers nothing, and what callers of D-Bus have done; a watch of TurboJedi itself that
  stays, F8 in its lines clears them
- Timeline: B draws the bars in Braille, two intervals a cell. Shift with the arrows, dragging or Shift+click select
  intervals, Z or a double click zooms into them, Ctrl-T sets the range; Ctrl-Z, a right click and Ctrl-Y go back and
  forth along the ranges and steps, + and - included. Its own status line tells the keys, clicked as well
- Timeline: U turns it to hours and days of UTC; intervals of hours and days go by the wall clock, a day the clocks
  change has 23 or 25 hours. A layout keeps the bars and the zone
- Ctrl-T has a UTC check box that turns the times over and keeps the moments; a time takes UTC at its end and fractions
  of a second as journalctl reads them, Ctrl-G starts in the zone of the window
- Window → Shadows: off, light, medium as Turbo Vision has them, or dark, for every window and dialog, shown as soon as
  chosen and kept in `screen.conf`
- The process of an entry opens in htop where it is installed, in top otherwise
- D-Bus: `Describe` of a timeline in front tells its filter, step, range and the interval under the cursor or the
  selection with their counts. `Invoke(plugin, method, values)` calls a method a plugin offers by `registerMethod()`.
  Files of allow, `/etc/turbojedi/allow.d/*.conf` and `~/.config/turbojedi/allow.conf`, name the users and groups
  answered besides the own one and root, and the methods they may call, `Invoke:plugin` or `Invoke:plugin.method` for
  one plugin or one method. See DBUS.md
- `copy =` of `~/.config/turbojedi/clipboard.conf` names the command of the clipboard when no option or environment
  does; under `sudo` the file of the user of sudo is taken and its command runs as that user
- `update.ini` and `screen.ini` are `update.conf` and `screen.conf` now, so the check for updates on start is asked
  about once more. Under `sudo` they are the ones of the user of sudo, written as that user; a file of settings is
  written whole by a file beside it
- Plugins: `watch(options)` makes a watch the plugin feeds itself and `watch:follow(options, func, ...)` lets the
  journal feed it, `watch(options, func)` of 0.15 still follows at once. A line of a watch takes an action for Enter and
  a double click, `{ action = func }`. `message(text, title, { input = prompt })` asks a question under a text. `sudo()`
  tells the user of sudo, `log()` writes to the console, `append()` adds to a file of the process alone, `settings()`
  keeps a file among the settings of TurboJedi, `registerMethod()` offers a method to D-Bus. A wait of `fetch()`,
  `dbus()` or `query()` shows a spinner and the seconds so far. See PLUGINS.md
- The example of Asterisk finds the CLI of a build of its own in `/opt/asterisk` or `/usr/local/sbin` as well

Thanks to icelord.

## 0.15.1 — 2026-11-16

- Plugins call a method of a service on the system or the user bus by `dbus()`, with typed values, waiting in an action
  or calling back later as `fetch()` does; an error comes back by its D-Bus name, a broken connection ends its calls
  and is opened anew. `services()` lists the names of a prefix with the process, the user and the unit that own them.
  See PLUGINS.md
- The status of a unit in the Actions menu tells its state and since when, as systemd tells it over D-Bus
- fail2ban comes with the package as `040-fail2ban.lua`, for root where `fail2ban-client` is installed. A link to the
  example `100-fail2ban.lua` left behind is told about at start and is to be removed; a copy of it is to be removed as
  well, or its items come twice
- The watch of SSH attacks is an example now, `100-ssh.lua`, to link as PLUGINS.md tells: it watches and rings on every
  machine with sshd while TurboJedi is open
- The soft limit of open files goes up to 65536, as every window and watch keeps every file of its journal open; an
  entry not read for want of descriptors is told so, not as gone from the journal
- An entry without actions, or no entry, is told by a line in the Actions menu itself instead of a dialog with OK
- `Describe` over D-Bus tells the descriptors TurboJedi has open and its limit

## 0.15 — 2026-11-16

Watches of the journal, and the workspace given to scripts and AI agents over D-Bus.

- Plugins watch the journal by `watch()`: the entries of a filter come to them as they are written, while TurboJedi is
  open, with a status and lines of their own; a watch keeps its place over rotations of the journal and tells the gaps
  it has not seen
- F12, a click on Watch 1/3 * in the status line or Window → Watches lists the watches with their status, Enter shows
  the lines of one and Enter on a line its entry in a window; an important line brings the list up with a bell.
  Backspace removes as Delete does, ← and → scroll the rows wider than the window, U turns the times to UTC and back
- Layouts keep the watches of the plugins in `[watches]`, and the list and the lines of a watch where they have been;
  `registerRestore()` gives the lines back to their plugin, `key` of `watch()` names a watch to it
- The plugin `040-ssh.lua` watches the attacks on the SSH server of the machine by address, with their failures and the
  user names tried; a login after failures or a flood of tries rings. The example `100-alert.lua` watches the journal
  by the rules of `~/.config/turbojedi/alert.conf`
- Every TurboJedi is on the system bus as `me.burnaway.TurboJedi.U<uid>.P<pid>` and answers its own user and root, and
  the user of sudo of an instance of root: its windows, what is in front, the entry under the cursor, the marked
  entries, queries of the journal, the actions of an entry and the watches. It changes only the screen, marks, the
  cursor, the moment of a window, a new window, and says so in the status line as `API: ...`; such a call waits while
  a dialog is open. See [DBUS.md](Documentation/DBUS.md)
- `turbojedi-mcp.py` gives that to an AI agent such as Claude Code or Codex over SSH, as a server of the Model Context
  Protocol: the agent points, the user acts, no action of a plugin or command is run from there. See [MCP.md](Documentation/MCP.md);
  the packages recommend Python 3 and dbus-python for it and bring the policy of the bus
- Relative times are read as journalctl reads them: `-1min`, `-1h 30min`, `-2days`, `5min ago`, `2 hours left`
- Keys are not held back while a journal that has changed is read
- PLUGINS.md tells when a plugin raises an error and when it gives one back, and that the text of a filter is matched
  against `identifier[pid]: message`

## 0.14.1 — 2026-11-15

- A window of output shows the lines of a command as it writes them, `tracepath` and `whois` among them, which kept
  everything until they ended; left of the buttons it tells that the command runs and for how long, then how it has
  ended and after how long
- Plugins ask web services over HTTP and HTTPS by `fetch()`: an action waits for the answer with Cancel, or the answer
  comes to a function later; the token of a header is on no command line
- Plugins keep a descriptor watched and a timer going between the events by `poll()` and `timeout()`, for a socket of
  luasocket, a subscription or a look now and then
- The values after the function of `poll()`, `timeout()` and `fetch()` go to it, as the ones of `menu:add()` go to an
  action; `turbojedi.version` tells a plugin the version of TurboJedi
- The example `100-chat.lua` sends the entry or the marked ones to Slack, Mattermost, Rocket.Chat, Discord, Telegram or
  ntfy
- The example of fail2ban offers no Ban for an address of the machine itself, such as the one sshd tells as `to`
- PLUGINS.md tells about the modules of Lua such as luasocket and their timeouts, and `fetch()` step by step
- libcurl is needed to build: `libcurl4-openssl-dev`, `libcurl-devel` or `curl`

## 0.14 — 2026-11-15

Actions on entries: plugins in Lua 5.4 make the menu of what can be done with the entry under the cursor.

- Alt-F10, A, F11, Shift-F10, a right click or Journal → Actions... opens the Actions menu of the entry under the
  cursor; every item names its plugin, the items of two plugins are parted by a line
- Plugins in Lua 5.4 come from `/usr/share/turbojedi/plugins`, `/usr/local/share/turbojedi/plugins` and
  `~/.config/turbojedi/plugins`: a file of the same name takes the place of one above, an empty one or a link to
  `/dev/null` leaves it out; root runs only the ones nobody but root, or the groups root and staff, can change. How to
  write them is in [LUA.md](Documentation/LUA.md)
- Plugins ask with dialogs, copy to the clipboard and run commands in the background, in a window of their output or on
  the terminal, always as lists of arguments, never through a shell
- Plugins open windows with a filter, find and go to a time in the window, read the journal for the entries before or
  after one and mark them; the selected and marked entries of the window come to them as well
- The package brings plugins that only look: the status, unit file and process of the unit of an entry; the route,
  lookup, whois, ping and path of an address; a core dump in coredumpctl and gdb. fail2ban, block devices and Asterisk
  come as examples to link
- The cursor is shown from the start on the newest line of the screen, in the window in front; the arrows move it at
  once, Esc keeps it and drops the selection and the marks, Ctrl-Ins copies its line; thanks to select26 on Habr
- Lua 5.4 is needed to build: `liblua5.4-dev`, `lua-devel`, `lua54-devel` or `lua54`

## 0.13.1 — 2026-11-10

- The first start asks once whether to check for updates on start: Yes or No, Esc counts as No, the answer is kept in
  `update.ini`; a user of an older release without that file is asked as well

## 0.13 — 2026-11-08

Navigation and the order of a window: the newest on top, the signs of the title as buttons, undo and redo of the moves.

- Newest on top by Ctrl-R, the Journal menu, Columns, `-r` or `reverse` in layouts, for every window of its own: the
  lines of a message stay under it, the history comes under the last line, the cursor and the marks stay on their lines
  when the order turns; the title ends with ▲ or ▼
- The signs of the title are buttons: a click on ► or ‖ pauses or follows, on ▲ or ▼ turns the order
- Undo navigation by Ctrl-Z and Redo navigation by Ctrl-Y: every move of the cursor by the keys or the mouse, Ctrl-G,
  Alt-G and a find, the last 64 of them; a new move after Ctrl-Z drops the way ahead, marks and lines are not undone;
  Alt-Left, Alt-Backspace and Alt-Right go as well
- Exit of the status line with a menu open quits instead of hanging
- tvision at the head of upstream; `make` builds what has changed in it after the submodule has moved, and
  `git pull --recurse-submodules` updates a clone with it

Thanks to icelord.

## 0.12 — 2026-11-07

Selections: marks of lines apart, the state of a window in its title, a paused window that holds.

- Mark by M or Insert: a stroke from the cursor marks the lines it goes over, lines apart from each other are marked by
  strokes of their own, a stroke begun on a marked line takes the marks off; Esc drops all of them. The keys need no
  Shift, which Terminal of macOS keeps for itself
- In a stroke a click or a drag goes on with it as the keys do, Ctrl+click ends it; out of a stroke a click puts
  the cursor and the marks stay
- The title of every journal window tells its state: ► follows, ‖ is paused, ‖ +N has N entries come meanwhile
- A paused window that is full keeps its lines and marks: new entries are counted, not kept, and read after the last
  line when the window follows again; it holds when the lines of an entry do not go in whole
- A window whose filter has no entries yet shows them when they come, not after a restart only

## 0.11.1 — 2026-11-07

- A line cursor on the arrows: Up, Down, PgUp, PgDn, Home and End move it, it comes on the last row first; on the
  newest line the window follows

Thanks to select26 on Habr.

## 0.11 — 2026-11-05

Distribution and remote journals.

- Journals of other machines over sshfs and NFS: a journal of a file system without inotify is read on every poll,
  windows follow it through rotation and reconnects; a fault of a mapped journal file gives zeros instead of SIGBUS
- Links to the repository come from the origin of the clone: About, `--help` and Check for updates of a fork point
  to the fork

## 0.10.3 — 2026-11-04

- Packages know the distribution they are built for: after an upgrade of the distribution `install.sh` puts the
  package of the same release built for the new one, Check for updates tells about it

## 0.10.2 — 2026-11-04

- Check for updates on start, chosen in the answer of a check: once a day whatever the answer and only about a newer
  release, kept in `$XDG_CONFIG_HOME/turbojedi/update.ini`

Thanks to icelord.

## 0.10.1 — 2026-11-04

- Check for updates in a dialog of its own: Copy URL and Copy command take only the link of the release or the command
  of the install script

## 0.10 — 2026-11-04

Updates.

- Help → Check for updates asks GitHub for the latest release only when chosen and shows it with the command of the
  install script; built with libcurl
- Link time optimization: the parts of TurboJedi are inlined across its files

## 0.9 — 2026-10-30

Display.

- Escape sequences of a terminal in messages: SGR colors are shown under the highlighting rules, the rest is taken out
  instead of drawn as glyphs
- Columns: the heading of the table can be hidden, the lines take its row; `headless` in layouts
- A paused window keeps its lines on the screen when a full one drops the oldest

## 0.8 — 2026-10-28

Convenience and thrift.

- List of the windows by Alt-0, narrowed down by a filter
- Next lines of a multi-line message go under it without the columns of the entry, as `journalctl` puts them; no empty
  rows from line breaks at the end of a message
- F2 opens a window with the filter of the command line
- Terminal title of its own, the previous one comes back at the end
- Journals wake TurboJedi up by their inotify instead of polling it several times a second
- A held mouse button repeats
- WRAP in the status line for a window with wrapped lines
- Layout dialogs start at the layout opened or saved last, Save offers its file again

## 0.7.1 — 2026-10-27

- rpm: debug information of openSUSE in a package of its own, hardening flags of the distribution on EL9 and openSUSE
- `install.sh` downloads nothing when that release is installed already, a pinned older release downgrades

## 0.7 — 2026-10-27

Clones and the install script.

- Shift-F2 clones the focused window: lines, filter, find, selection and place, or the counts, step, scale and cursor
  of a timeline
- `install.sh` installs the package of the latest release for the distribution and architecture
- Packages for Ubuntu 22.04, Amazon Linux 2023, openSUSE Tumbleweed and Leap 16; Debian 12 packages serve Raspberry Pi
  OS bookworm

Thanks to Tuxozaur and konkere on Habr.

## 0.6 — 2026-10-26

Clipboard.

- Copy through a command of the user: `--clipboard-copy` or `TURBOJEDI_CLIPBOARD_COPY`, the clipboard of Turbo Vision
  when it fails

## 0.5.2 — 2026-10-26

- Mouse of the Linux console by GPM when libgpm is there, in the packages but EL10

## 0.5.1 — 2026-10-25

- Timeline: full cells by their background, no gaps with fonts of taller rows

## 0.5 — 2026-10-25

Timeline.

- Timeline by Alt-T: entries of the filter of a window by intervals of time
- Timelines in layouts: `[timeline]` with the filter, the step and the scale; `[journal]` for windows of the journal,
  `[window]` is still read
- UTF-8 for characters when the locale has none, as under sudo
- rpm: the license and the documentation by their names

Thanks to TIEugene on Habr.

## 0.4.1 — 2026-10-25

- Whole fields of the journal, a byte bound on the buffer of a window

Thanks to opium on Habr.

## 0.4 — 2026-10-25

Sources of journals.

- Journals of every window: of this machine, of every machine or of a directory, Browse for the directory
- Machine in Source, chosen by host name; `--merge` for the journals of every machine

Thanks to antonchev on Habr.

## 0.3 — 2026-10-24

- Arch Linux package by `make arch`

## 0.2 — 2026-10-24

- Packages for Debian, Ubuntu, Fedora and RHEL on amd64 and arm64 by GitHub Actions, `make deb` and `make rpm`
- The list of a pick dialog is given back on shut down instead of leaking

Thanks to vlad4kr7 and Apoheliy on Habr.

## 0.1 — 2026-10-24

A Turbo Vision viewer of the systemd journal.

- Journal windows with filters, levels and columns: go to time, synchronized windows, find beyond the buffer, back to
  where a window was before a jump
- Highlighting by built-in rules or rule files of grc, PCRE2 for regular expressions
- Debian package by `make package`, cross builds for arm64
