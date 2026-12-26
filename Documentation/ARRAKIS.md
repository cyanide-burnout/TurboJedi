# Arrakis

On Arrakis they mine the spice; Arrakis of TurboJedi mines the sense of the journal. Mark entries, Actions →
Explain N marked entries of arrakis, or Explain this entry, which takes along the 30 entries of its unit before it. A
language model behind an HTTP API tells what has happened, the likely cause and what to check; the answer comes up
in a window, stays in a watch "Arrakis N" of F12, and the entries it names are lines there that go to them by Enter.
The request waits for the answer in a window with the seconds so far and Cancel, the journal windows go on behind it.

Without marking anything, Explain the errors of the window of arrakis in the Plugins menu sends the errors among what
the window shows, its filter and its time, the newest when there are too many. Ask... there takes a question of your
own about the journal of the window, what has happened to a service overnight for one, and sends it with the newest
entries the window shows within `budget`; a model with tools reads the rest of what it needs by itself. Status of
arrakis there tells the settings in effect and the files they come from, and sends a short request to see that the
service answers.

A list of bookmarks has Ask Arrakis about them, see [BOOKMARKS.md](BOOKMARKS.md), by the method `explain` below: the
bookmarks with their times, topics and comments and the copies of their entries, the model asked what they have in
common, whether what they have found comes back and when, and what to look at next. A pile gathered over weeks is told
at once, rotated entries included.

Under the answer is a line for a question about it, what a number of an error means for one: Ask sends it with the
entries, the answer and the questions before it, as a conversation of that job alone, waits for the answer in a
window with the seconds so far and Cancel, and the answer comes the same way, with a line for the next question; Close
ends it. PgUp and PgDn scroll a long answer, Copy puts all of it to the
clipboard, a command in it whole. An answer cut at the limit of tokens says so: `tokens` of `arrakis.conf` gives more,
and a model that thinks first needs more of them. Enter or a double click on an answer or a question among the
lines of its watch in F12 brings it back; the questions and the answers are lines there as well. Every job starts on
its own, the model remembers nothing of the others.

Before it answers, the model may read more of the journal of the window by itself: `read_journal` gives it the entries
of a filter of its own, a unit, a program, other fields, a level, a text, a time, or the ones around an entry it has
been given; `field_values` the values of a field, as `journalctl -F` tells them, the units or the boots. With the
methods plugins offer that only read, see [Methods of plugins](#methods-of-plugins), it reads what they give: with
Bookmarks, see [BOOKMARKS.md](BOOKMARKS.md), the bookmarks, whether what it sees has happened before and what has been
found then, `bookmarks_topics` the topics, `bookmarks_bookmarks` the bookmarks of a topic, of words in their comments
and entries, of a time, the newest first with their comments, and `bookmarks_bookmark` one with the copies of its
entries, rotated ones included. It changes nothing. The entries it reads go on with the numbers of the request, so an
answer names them the same way and they become lines of the watch as well; the line of an entry the journal has rotated
away finds nothing in it, its copy stays in the bookmark. `budget` bounds each reading as it bounds the request. A model
makes 8 turns of calls at most for one answer, then answers with what it has; the status of the watch tells while it
reads, and Cancel of the reading cancels the request. The calls and what they have read stay in the conversation, the
questions about the answer go with them.

At the end of an answer the model may suggest up to three windows to look further in, the errors of a unit this hour
for one: a list under the answer, Windows to open or ask about, between the text and the line for a question, Alt-W
goes there, and the answer brought back from its watch has it too. Enter on one offers Open the window, of the journal
the job has been made in, with the columns and highlighting of its window, and Ask Arrakis about it: the entries of
the window, read as `read_journal` reads them, go to the model as a question of the conversation, a model without
tools gets them as well, and its answer comes with a line for the next question and windows of its own, the next step
of the investigation.

## Settings

Nothing happens without a file: `/etc/turbojedi/arrakis.conf` of root for every user, `~/.config/turbojedi/arrakis.conf`
of the user over it. Run by `sudo turbojedi`, the file in the home of the user who has run sudo goes over both, so the
same file serves TurboJedi run as yourself and as root.

```
url      = http://127.0.0.1:8080/v1/chat/completions
model    = qwen2.5-1.5b-instruct
# openai, responses, anthropic or gemini, which /v1/responses, /v1/messages and /interactions
# tell as well
format   = openai
# a token for a service that wants one: chmod 600 the file then
key      = ...
# or a file of the state with the tokens of a sign-in, renewed by the plugin: see ChatGPT of your plan
token    = chatgpt.conf
# of the answers, the one of the locale without it
language = ru
# characters of entries a request takes, the newest kept, 2000 at least
budget   = 12000
# seconds a request may take, 0 for no limit
timeout  = 600
# tokens of an answer at most, the service decides without it, 2048 for Anthropic;
# a model that thinks first needs several thousand
tokens   = 2048
# instructions of your own instead of the ones built in, {language} there the language of the answers
prompt   = /etc/turbojedi/arrakis.prompt
# every answer with its request as a line of JSON, to teach a model of your own on
record   = /var/tmp/arrakis.jsonl
# the model reads the journal by itself before it answers: yes for anthropic, responses and gemini,
# no for openai, where a server of your own takes them only when started for them, and for prompt
tools    = yes
# the windows the model may suggest go along with the instructions built in: no for a model
# of your own not taught on them, the instructions alone
windows  = yes
```

A line is `key = value` to its end, a comment is a line of its own that starts with `#`. `prompt` and `record` are for a
model of your own: `record` keeps what a large model has answered on your journals, a set to teach a small one on, and
`prompt` gives that small one the instructions it has been taught with; the ones built in are
`prompts/instructions.txt` of `020-arrakis/`, the file to start from. The record holds the entries: it is made with 0600, and
written only when it is a file of the user alone, not a link. The record keeps the first request of a job and its answer, the
readings of the tools and the questions after it left out. `prompt` of your own goes without the windows of the
instructions built in, `prompts/windows.txt`: add its text to your file when your model has been taught it. `windows = no`
sends the instructions built in without them, for a model taught on those alone. Under `sudo`, `prompt` and `record` of your own file
are left out, and the console tells so: root reads and writes no path a user names, give them in
`/etc/turbojedi/arrakis.conf` then.

### Several models

A file can name several engines, a large model of a service and a small one of your own to compare them on the same
entries: `[name]` starts the lines of one, the lines before the first `[name]` are of every engine.

```
language = ru

[claude]
url   = https://api.anthropic.com/v1/messages
model = claude-sonnet-5-5
key   = ...

[openai]
url   = https://api.openai.com/v1/chat/completions
model = gpt-5
key   = ...

[arrakis]
url    = http://127.0.0.1:8080/v1/chat/completions
budget = 12000
```

The first request of a run asks which one, the one chosen the last time offered first (it is kept in
`~/.local/state/turbojedi/arrakis.conf`, `model = name`); Choose the model of arrakis, first in the Plugins menu,
changes it, and Status shows the one chosen. A job keeps the engine it has started with, its title names it, `Arrakis 2 (claude): ...`:
the questions about an answer go where the answer has come from, so conversations with different models go on side by
side. A section of the same name in `~/.config/turbojedi/arrakis.conf` is over the one of
`/etc/turbojedi/arrakis.conf` key by key, so a user adds a model of their own next to the ones of root, or changes one
of them, without copying the file. Without a `[name]`, the file is one engine, as before.

### arrakis.d

An installer of a model, or a package, drops a file of its own beside `arrakis.conf` and takes it away again, without
touching the file of the user: `/etc/turbojedi/arrakis.d/*.conf` for every user, `~/.config/turbojedi/arrakis.d/*.conf`
for the user, and under `sudo` the one in the home of the user of sudo, as `arrakis.conf`. The files of a directory go
in the order of their names: the number in front of a name orders them and the engines they offer, as with plugins.

A file of `arrakis.d` is one engine named by the file, the number and `.conf` left out: `50-local.conf` is `local`.
Its `[name]` names the engine otherwise, and a file can hold several, as `arrakis.conf` does.

```
# /etc/turbojedi/arrakis.d/50-local.conf
url    = http://127.0.0.1:8080/v1/chat/completions
budget = 12000
```

Each place in turn, the system first: its `arrakis.conf`, then its `arrakis.d`; an engine of the same name later is over
the one before key by key, so `~/.config/turbojedi/arrakis.conf` changes an engine of `/etc/turbojedi/arrakis.d` as it
changes one of `/etc/turbojedi/arrakis.conf`. The lines of `arrakis.conf` before the first `[name]` are of every engine,
those of `arrakis.d` too. An `arrakis.conf` without a `[name]` that tells `url` stays an engine of its own, `arrakis`,
offered first beside the ones of `arrakis.d`.

## Engines

Any service of the API of OpenAI, of Anthropic or of Gemini does, on this machine or not:

| Engine | `url` |
|---|---|
| llama-server of llama.cpp | `http://127.0.0.1:8080/v1/chat/completions`; a model of 0.5–1.5B runs on the CPU of a VM of 2 GB |
| Ollama | `http://127.0.0.1:11434/v1/chat/completions` |
| colibri | `/v1/chat/completions` of `coli serve`; 8 GB of memory at least |
| vLLM, a server of your own | its `/v1/chat/completions` |
| Foundation Models of Apple, `fm serve` of macOS 26 | `http://127.0.0.1:1976/v1/chat/completions` with `model = system`, on the server over `ssh -R`; see [The model of your Mac](#the-model-of-your-mac) |
| OpenAI, Anthropic | `https://api.openai.com/v1/chat/completions`, `https://api.anthropic.com/v1/messages`, with `key` |
| Gemini of Google | `https://generativelanguage.googleapis.com/v1/interactions` with `key`; see [Gemini](#gemini) |
| Ollama Cloud | `https://ollama.com/v1/chat/completions` with `key`; see [Ollama Cloud](#ollama-cloud) |
| ChatGPT of your plan, Plus or Pro | `https://api.openai.com/v1/responses` with `format = responses` and `token`, written by `arrakis-chatgpt.py`; see [ChatGPT of your plan](#chatgpt-of-your-plan) |

An address that is not of this machine is asked about before the first request: the entries leave it then. A yes is
kept in `~/.local/state/turbojedi/arrakis.conf`, under `sudo` the one of your home, a line `trusted = url` each, and
holds while `url` stays the same; another `url` is asked about again, and deleting the line forgets it. That file is
what Arrakis remembers of you, the model chosen and these addresses; `arrakis.conf` of the settings, what it is told,
it never writes. Without a file
nothing leaves, which is what a contour of PCI DSS wants: put a local engine there or no file at all.

## ChatGPT of your plan

A plan of ChatGPT, Plus or Pro, answers instead of a key of the API paid by its tokens: OpenAI lets an open-source app
the user runs sign in with ChatGPT and use the plan of the account. `arrakis-chatgpt.py` beside `install.sh` signs in where
there is a browser, the computer you sit at, Linux, macOS or Windows, and puts what it gets on the machine of TurboJedi,
a server over `ssh` or this one:

```
curl -fsSLO https://raw.githubusercontent.com/cyanide-burnout/TurboJedi/master/arrakis-chatgpt.py
python3 arrakis-chatgpt.py --remote server            # TurboJedi of a server, as you are there, or user@server
python3 arrakis-chatgpt.py --local                    # TurboJedi of this machine, Linux; the default there
python3 arrakis-chatgpt.py --remote server --models   # the models anew, without a sign-in
python3 arrakis-chatgpt.py --remote server --remove   # the two files taken away
```

On Windows `curl.exe` fetches it and `py arrakis-chatgpt.py --remote server` runs it, with `ssh` of OpenSSH Client,
an optional feature of Windows; the user of `ssh` is the one of `~/.ssh/config` or your own when it names none.

The answer of the sign-in comes back to `127.0.0.1:1455` of your computer, so the server needs no browser and no port
of its own, only `ssh` from you. ChatGPT shows it as TurboJedi on the name of that machine, `uname -n` there: every
machine signs in on its own, with tokens of its own, and is given up apart in the settings of ChatGPT. A machine signed
in before keeps the name it has had, a new one comes with a sign-in after its `chatgpt.conf` is taken away. There it
writes two files and touches no other:

- `~/.local/state/turbojedi/chatgpt.conf`, 0600: the tokens, key = value. The plugin renews them by itself before
  they end, every hour; several runs of TurboJedi of the user share the file, the one that takes its lock renews it and
  the others take it anew when it changes. `arrakis-chatgpt.py` writes it under the same lock.
- `~/.config/turbojedi/arrakis.d/60-chatgpt.conf`: an engine for every model, `[name]` of the model, `format = responses`,
  `token = chatgpt.conf`: the ones of `--model`, given again for several, or the ones you choose of the list of the
  account, numbers apart by spaces or commas. They share the tokens, one renewal for all.

TurboJedi takes them at its next start: of several, Choose the model of the Plugins menu switches between them, Status
tells till when the token holds. OpenAI takes models away and adds others: `--models` shows the list of the account
again with the token on the server, the models of now marked and the ones gone named, and writes the engines anew
without a sign-in; only when that token has ended, TurboJedi not run for an hour, it signs in. `--yes` asks nothing, it
takes the models of before that are still there, else the first one. `--remove` takes the two files away; the app stays
among the ones of the account until it is removed in the settings of ChatGPT. The token of the renewal lasts
30 days and is renewed with every token: TurboJedi not run for a month, or the access given up in ChatGPT, and the
plugin tells to sign in again, which is `arrakis-chatgpt.py` once more. The requests use the plan as ChatGPT does: on Plus the
limit of five hours is shared with Codex and the other apps of the plan. The entries go to OpenAI, so the first request
asks, as for any other machine. `token` works for another service of OAuth 2 too: a file with `token_url`, `client_id`,
`access_token`, `refresh_token` and `expires` in seconds of the epoch, `resource` when the service wants it.

## Gemini

The models of Google answer by their own API, the Interactions, with a key of [Google AI Studio](https://aistudio.google.com/apikey):

```
url   = https://generativelanguage.googleapis.com/v1/interactions
model = gemini-3.8-flash
key   = ...
```

`chmod 600` the file then. The address tells `format = gemini` by itself, `tools` are on. The names of the models are at
[ai.google.dev/gemini-api/docs/models](https://ai.google.dev/gemini-api/docs/models); all of them think first, so `tokens`,
when given, needs several thousand. Every request goes with `store = false`: Google keeps the conversation for up to 55
days otherwise. What it does with the entries besides is in the
[terms of the API](https://ai.google.dev/gemini-api/terms), which differ for a free key and a paid one. The entries go to
Google, so the first request asks, as for any other machine.

The format is made by the documentation of Google and has not been tried with a key yet: tell in the
[issues](https://github.com/cyanide-burnout/TurboJedi/issues) how it works for you.

## Ollama Cloud

The models Ollama serves on ollama.com, the large open ones, answer a request of the API of OpenAI with a key of your
account, the plan of Ollama, free for light use, Pro or Max, paying for them; nothing of Ollama is installed:

```
url   = https://ollama.com/v1/chat/completions
model = gemma4:31b
key   = ...
```

The key is made at [ollama.com/settings/keys](https://ollama.com/settings/keys) and sent as `Authorization: Bearer`,
`chmod 600` the file then. The model is a name of [ollama.com/api/tags](https://ollama.com/api/tags), the cloud
models are at [ollama.com/search?c=cloud](https://ollama.com/search?c=cloud). The entries go to ollama.com, so the
first request asks, as for any other machine; Ollama trains no model on them. The plan limits the requests a session of
a few hours and a week, not a minute.

`ollama signin` of a local Ollama serves the same models as `gemma4:cloud` at `127.0.0.1:11434`, but then the
entries leave the machine at an address of this machine, which Arrakis does not ask about: take the address of
ollama.com instead.

## A model of your own machine

`arrakis-local.sh` beside `install.sh` sets up a model taught to explain journals, so that nothing leaves the machine:

```
curl -fsSL https://raw.githubusercontent.com/cyanide-burnout/TurboJedi/master/arrakis-local.sh | sh
```

It looks at the machine (the memory and what of it is free, the cores, a GPU of Vulkan or NVIDIA), reads the list of
the models, `manifest.json` beside them on [Hugging Face](https://huggingface.co/icelord-rus/arrakis), and offers the
best one the free memory carries, the memory of the model of a run before counted as free when its service runs; a model taught on other instructions than the ones of the installed plugin is not
offered. It takes llama-server of the system when it is of the release of llama.cpp the models are evaluated with or a
later one, an older one may not know the architecture of a model, on macOS of Homebrew, else that release downloaded;
`--llama PATH` takes the one you name. It checks every file it downloads by its sha256, runs the model as a service on 127.0.0.1 without a
cache of prompts in memory and on Linux on the CPU alone, as the memory of the manifest is measured, and writes
`arrakis.d/50-local.conf`: an engine for each language the model answers in, as `languages` of its manifest tells,
`arrakis-s-ru` and `arrakis-s-en`, each with its `language`, so Choose the model of the Plugins menu chooses the
language as well and keeps it with the model; without `languages`, one engine, `local`, of the language of the
settings. A model taught on the windows has `windows` in its manifest, the sha256 of `prompts/windows.txt` it has been
taught on, and is not offered with other windows of the plugin; one without `windows` gets `windows = no`. `arrakis.conf`
stays as it is. Last, it asks the model once.

| Run | Files | Service | Engines |
|---|---|---|---|
| as root | `/opt/arrakis` | `arrakis-llama.service`, a user of its own (`DynamicUser`) | `/etc/turbojedi/arrakis.d/50-local.conf` |
| as a user | `~/.local/share/arrakis` | `arrakis-llama.service` of `systemd --user` | `~/.config/turbojedi/arrakis.d/50-local.conf` |
| on macOS | `~/.local/share/arrakis` | the launch agent `me.burnaway.arrakis` | none, for a server over `ssh -R` as below |

`sh -s -- --help` tells the options, `--yes` asks nothing, `--model NAME` takes that model of the manifest, `--llama
PATH` that llama-server, `--gpu` puts the layers on a GPU (of
Vulkan for the release of llama.cpp, the service of root in the groups render and video), `--dry-run` tells the plan
and does nothing, `--remove` takes away all it has set up, as `installed.txt` of its files tells. Run again, it takes another
model and keeps the port and the rest. A service of a user runs while the user is logged in, `loginctl enable-linger`
keeps it after. The models are taught by Dmitry Teplitsky ([icelord75](https://github.com/icelord75), ice@icelord.net), of Qwen3.5 and Gemma 4 (Apache 2.0) on
journals and on Loghub (CC BY 4.0): questions about the models, how they are taught and how well they answer, go to him.

### Which model

`arrakis-local.sh` offers the models of the manifest and takes the best one the free memory of the machine carries; any
other can be chosen with `--model NAME`. Every model answers in Russian and in English, as the plugin asks.

| Model | For a server with | Free RAM | Download | Grade, RU / EN | Speed | First word | Invents | Windows |
|---|---|---|---|---|---|---|---|---|
| `arrakis-l` | 16 GB and more | 9.7 GB | 5.3 GB | **9.55 / 9.61** | 15 tok/s | 1.5 s | 1% | no |
| `arrakis-m` | 8 GB | 5.8 GB | 3.4 GB | 9.29 / 9.51 | 26 tok/s | 0.5 s | 2% | no |
| `arrakis-s` | 4 GB | 3.0 GB | 1.3 GB | 9.29 | 33 tok/s | 0.9 s | 5% | **yes** |
| `arrakis-xs` | 2 GB | 1.7 GB | 0.8 GB | 9.08 / 9.13 | 42 tok/s | 0.5 s | 6% | no |

- **Grade**: the cause and the advice, 1 to 5 each, given by a judge on episodes of real journals kept apart from
  the training; the bases as they are have 3.6 to 8.9 on the same. `arrakis-s` has the grade of both languages
  together.
- **Speed, first word**: llama-server on the CPU alone, 16 threads of a Xeon E5-2699 v3 (AVX2); fewer or older cores
  are slower. An answer is a few sentences, 100–250 tokens.
- **Invents**: answers the judge finds stating what the entries do not support.
- **Windows**: the model has been taught to suggest windows of the journal, its `windows` in the manifest; the others
  get `windows = no` from `arrakis-local.sh` and answer without them.

How to choose:

- **`arrakis-s` is the default for most servers**: nearly the grade of the larger ones in a third of their memory,
  and the one today that suggests windows to look further in.
- **`arrakis-l`** where memory is plenty, a workstation or a host of virtual machines: the best answers, the
  fewest invented, at half the speed.
- **`arrakis-m`** is as good as `arrakis-s` for twice the memory; it is worth it where its quick first word matters,
  and on a CPU of few cores, 4 threads or fewer, where it fits it is the quicker and the better one: Qwen3.5 of
  `arrakis-s` and `arrakis-xs` reads a long request half as fast as Gemma 4 on the CPU (2 cores, 39 entries: m 105 s,
  s 162 s, xs 97 s).
- **`arrakis-xs`** is for a machine of 2 GB alone, a small VM or a board: it answers nearly as well as
  `arrakis-s` in half its memory, but more often says what is not in the entries. Where another machine has the
  memory, `arrakis-s` or `arrakis-l` there over `ssh -R` is better than `arrakis-xs` here.
- The memory is the one of llama-server at a context of 8192 tokens, the cache of prompts off (`--cache-ram 0`).

## The model of your Mac

macOS 26 has a language model on the device and `fm serve` that serves it with
the API of OpenAI. Forward it to the server over SSH, and TurboJedi there asks your Mac, the entries going nowhere else:

```
fm serve --port 1976                      # on the Mac, listens on 127.0.0.1
ssh -R 1976:127.0.0.1:1976 server         # the port of the Mac on 127.0.0.1 of the server
```

```
url   = http://127.0.0.1:1976/v1/chat/completions
model = system
```

The forwarded port is open to every user of the server while you are logged in: they cannot read anything through it,
but they could ask your Mac too.

## Methods of plugins

A plugin offers methods by `on('invoke')`, see [LUA.md](LUA.md#methods-for-the-bus), and the model gets the ones that
tell what they do and only read, `effect = 'none'`, as its tools after `read_journal` and `field_values`, while the
engine has `tools`: one tool for a method, named `plugin_method`, `bookmarks_topics` for one, its arguments as JSON
Schema, a name of the journal not taken. They are the methods an agent gets over MCP, a plugin writes a method once
for both. A method of `'screen'` or `'system'`, or one that has not told its effect, is not offered: the model reads
the journal, and anyone on the machine writes to it, so that a text there could ask it to call a method that restarts
a service or changes a window, and it could take it for a request of the user. The effect is a promise of the plugin,
not a sandbox; a plugin that changes the machine leaves it to the user, an action of its menu for one.

A call runs the method by `invoke()` in the window of the job, its values checked as the ones of the bus are, and its
answer goes to the model as JSON:

- the types of the bus are taken off, `{ type = 'aa{sv}', value = list }` is the list;
- a record of `cursor` and `fields`, the fields of an entry as JSON or as a table, is an entry: the model gets it as a
  line numbered on in the job, as `read_journal` gives one, so that an answer names it and it becomes a line of the
  watch, the copy of a bookmark of an entry rotated away as well;
- an integer of 10^15 to 10^17 is a time in microseconds, of 2001 to 5138, and has its text beside it;
- a tool of a method with an argument of `t` or `x` tells the model the time now in microseconds, it works out the
  times it gives;
- items go from the ends of the longest lists until the answer is within `budget`, the model is told how many;
- an error of the method, or values it does not take, go to the model as `error: ...`.

```lua
-- ~/.config/turbojedi/plugins/200-uptime.lua: the model of Arrakis gets uptime_hours
turbojedi.on('invoke', 'hours', function()
  local file = io.open('/proc/uptime')
  if not file then return { error = '/proc/uptime cannot be read' } end
  local seconds = file:read('n')
  file:close()
  return { hours = seconds // 3600 }
end, { description = 'How long this server has been up, in hours', effect = 'none', arguments = { } })
```

## explain

Arrakis offers a method of its own by `on('invoke')`, `explain`, of the effect `screen`: the model asked about entries,
or about notes kept over time, by another plugin, a program on the bus or an agent over MCP, see
[LUA.md](LUA.md#methods-for-the-bus) and [MCP.md](MCP.md). A list of bookmarks calls it for Ask Arrakis about them.

| Value | |
|---|---|
| `entries` | `aa{sv}`: entries as `query()`, `Query()` and `GetEntry()` give them, or records of `cursor` and `fields` as the answers of methods have them |
| `notes` | `aa{sv}`: notes, each `{ time, text, entries, count }`, `time` in microseconds, `text` what it tells, `entries` the ones it rests on as above, `count` how many it has in all |
| `question` | what the model is asked of them; by default what entries tell, or what notes have in common, `prompts/notes.txt` |
| `what` | what they are, for the title of the watch |

The request waits in its window with Cancel and the job has a watch of its own, as one of the menu; the answer is given
back, `answer` and `watch`, the number of the watch, or `error` and why. Called from a plugin the answer opens on the
screen as well; called over the bus no window opens for it, the caller does not wait for the user, and it stays in the
watch, where Enter brings it back with a line for a question. Another machine is asked about before the entries go
there, whoever calls.

Notes are told within `budget` with the detail going first, never the time they span: all notes with their first three
entries, then with their first entry, then their texts alone, and past that the texts of a sample evenly over their
time, the oldest and the newest among them, with how many notes there are by day, week or month for all of them. The
request tells the model which, and not to take a sample for the whole history. Their entries are numbered as the ones of
a request, the answer names them and they become lines of the watch; entries given beside notes come after theirs.

JSON is lua-cjson of OpenResty, built into TurboJedi: the plugin needs nothing of the distribution.
