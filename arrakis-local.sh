#!/bin/sh

# TurboJedi, Turbo Journald Interface
# https://github.com/cyanide-burnout/TurboJedi
# Artem Prilutskiy, 2026-2027

# Sets up a model of Arrakis on this machine: llama-server, the model the memory carries, a service that runs it and a
# file of arrakis.d that tells the plugin where it is.
#
#   curl -fsSL https://raw.githubusercontent.com/cyanide-burnout/TurboJedi/master/arrakis-local.sh | sh
#
# Options after `sh -s --`: --help tells them, --yes asks nothing, --model NAME takes that model of the manifest, --gpu puts the layers of
# the model on a GPU (on Linux the model runs on the CPU alone without it, a GPU may be busy with something else),
# --llama PATH takes that llama-server, --dry-run tells what would be done and does nothing, --remove takes away all it has set up. Run as root it serves every user of the
# machine (/opt/arrakis, a unit of systemd, /etc/turbojedi/arrakis.d), as a user that user alone (~/.local/share/arrakis,
# a unit of systemd --user, ~/.config/turbojedi/arrakis.d). Run again, it takes a new model of the manifest and keeps
# what is there already. TurboJedi is not installed by it, install.sh does that; on macOS, where TurboJedi does not
# run, it sets up the model alone, for a server to reach over ssh -R.
#
# The models are listed by the manifest beside them on Hugging Face, a new model is a new line there: ARRAKIS_MANIFEST
# names another one.

set -eu

MANIFEST=${ARRAKIS_MANIFEST:-https://huggingface.co/icelord-rus/arrakis/resolve/main/manifest.json}

# llama.cpp of a release, the build the models are evaluated with, each archive with its sha256
LLAMA=b12667
LLAMA_URL=https://github.com/ggml-org/llama.cpp/releases/download/$LLAMA

LlamaHash()
{
  case "$1" in
    ubuntu-x64)          echo 4e658932135fecf233a7c752efc2eae9a8eae41dbbe34c4bb4bc2f9f77457327 ;;
    ubuntu-vulkan-x64)   echo ecc4da0cef1b95bef709b8a19a04055b4598f3e501fde60f3c6658281be8906f ;;
    ubuntu-arm64)        echo cb9223b1ed0888bf9482258d22b50f009a3e84abf939586408483daf4de9c683 ;;
    ubuntu-vulkan-arm64) echo 8541e6a01895221e6dddc3034e44bf8f418e3e9cf9aaa34aa2bfb26107a28b2b ;;
    macos-arm64)         echo 807439795f406cb72b00f942b80942675b2d7ea8aab6ff2de31d39ce17836fd2 ;;
    macos-x64)           echo 3784dc17547e0505023ca7125dd8ad5fd274bbc032eb3e91a42b56c6ef13ac5f ;;
  esac
}

ENGINE=50-local.conf  # The file of arrakis.d, the engines of the plugin
UNIT=arrakis-llama    # The service, and the label of launchd as me.burnaway.arrakis
LABEL=me.burnaway.arrakis

YES=
MODEL=
LLAMA_SERVER=
OFFLOAD=
DRY=
REMOVE=

Fail()
{
  echo "arrakis: $*" >&2
  exit 1
}

Say()
{
  echo "arrakis: $*"
}

# A question to the terminal, also under curl | sh where the script itself is the standard input; yes with --yes

Ask()
{
  [ -n "$YES" ] && return 0
  Terminal || Fail "no terminal to ask on, run with --yes: curl ... | sh -s -- --yes"
  printf '%s ' "$1" > /dev/tty
  read -r ANSWER < /dev/tty || ANSWER=
  case "$ANSWER" in
    y|Y|yes|Yes|YES) return 0 ;;
  esac
  return 1
}

# Whether there is a terminal to ask on: /dev/tty is there without one as well, opening it fails then

Terminal()
{
  (: < /dev/tty) 2> /dev/null
}

Hash()
{
  if command -v sha256sum > /dev/null 2>&1
  then
    sha256sum "$1" | cut -d ' ' -f 1
  else
    shasum -a 256 "$1" | cut -d ' ' -f 1
  fi
}

# A text of XML, of a property list

Markup()
{
  printf '%s' "$1" | sed -e 's/&/\&amp;/g' -e 's/</\&lt;/g' -e 's/>/\&gt;/g'
}

# A file of the network with a resume of what has come before, checked by its sha256 and moved into place

Fetch()
{
  if [ -f "$2" ] && [ "$(Hash "$2")" = "$3" ]
  then
    Say "$2 is there already"
    return 0
  fi

  curl -fL --retry 6 --retry-delay 10 -C - -o "$2.part" "$1" || Fail "$1 cannot be downloaded, run again to go on from where it has stopped"
  [ "$(Hash "$2.part")" = "$3" ] || { rm -f "$2.part"; Fail "$1 is not the file it should be, its sha256 differs"; }
  mv -f "$2.part" "$2"
}

while [ $# -gt 0 ]
do
  case "$1" in
    --yes|-y)  YES=1 ;;
    --model)   [ $# -gt 1 ] || Fail "--model takes the name of a model"; MODEL=$2; shift ;;
    --llama)   [ $# -gt 1 ] || Fail "--llama takes the path of llama-server"; LLAMA_SERVER=$2; shift ;;
    --gpu)     OFFLOAD=1 ;;
    --dry-run) DRY=1 ;;
    --remove)  REMOVE=1 ;;
    --help|-h)
      cat << EOF
Sets up a model of Arrakis on this machine for the plugin of TurboJedi:
  curl -fsSL https://raw.githubusercontent.com/cyanide-burnout/TurboJedi/master/arrakis-local.sh | sh -s -- OPTIONS

  --yes, -y      asks nothing
  --model NAME   that model of the manifest, else the best one the memory carries
  --llama PATH   that llama-server, else one of the system of $LLAMA or later, else $LLAMA downloaded
  --gpu          the layers of the model on a GPU, on Linux the CPU alone without it
  --dry-run      tells what would be done and does nothing
  --remove       takes away all it has set up
  --help, -h     this

As root for every user of the machine, as a user for that user alone. ARRAKIS_MANIFEST names another manifest.
EOF
      exit 0 ;;
    *)         Fail "unknown option $1: --yes, --model NAME, --llama PATH, --gpu, --dry-run, --remove or --help" ;;
  esac
  shift
done

command -v curl > /dev/null 2>&1 || Fail "curl is needed"

# Where it all goes: of root for every user, or of the user alone

SYSTEM=$(uname -s)

case "$(uname -m)" in
  x86_64|amd64)  ARCH=x64 ;;
  aarch64|arm64) ARCH=arm64 ;;
  *)             Fail "no build of llama.cpp for $(uname -m)" ;;
esac

case "$SYSTEM" in
  Linux)
    if [ "$(id -u)" -eq 0 ]
    then
      BASE=/opt/arrakis
      DROP=/etc/turbojedi/arrakis.d
      SERVICE=/etc/systemd/system/$UNIT.service
      CONTROL="systemctl"
    else
      BASE=${XDG_DATA_HOME:-$HOME/.local/share}/arrakis
      DROP=${XDG_CONFIG_HOME:-$HOME/.config}/turbojedi/arrakis.d
      SERVICE=${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user/$UNIT.service
      CONTROL="systemctl --user"
    fi ;;
  Darwin)
    [ "$(id -u)" -ne 0 ] || Fail "on macOS run it as yourself, the model is served by a launch agent of your session"
    BASE=$HOME/.local/share/arrakis
    DROP=
    SERVICE=$HOME/Library/LaunchAgents/$LABEL.plist
    CONTROL= ;;
  *)
    Fail "$SYSTEM is neither Linux nor macOS" ;;
esac

STATE=$BASE/installed.txt

# What a run before has set up: model NAME, port N, server PATH, unit PATH, engine PATH, a line each

Recall()
{
  [ -r "$STATE" ] && sed -n "s/^$1 //p" "$STATE" | head -n 1
  true
}

# The same of this run, before anything is downloaded: --remove takes away what a run stopped halfway has left
Record()
{
  {
    echo "model $NAME"
    echo "port $PORT"
    echo "server $SERVER"
    echo "unit $SERVICE"
    [ -n "$DROP" ] && echo "engine $DROP/$ENGINE"
    true
  } > "$STATE"
}

# Whether the service of a run before runs: a model that has never started gives no memory back
Running()
{
  case "$SYSTEM" in
    Linux)
      $CONTROL is-active --quiet "$UNIT" 2> /dev/null ;;
    Darwin)
      launchctl print "gui/$(id -u)/$LABEL" 2> /dev/null | grep -q 'state = running' ;;
  esac
}

# The release of llama.cpp a llama-server is of, b12667 telling "version: 12667": 0 when it tells none
Release()
{
  VERSION=$("$1" --version 2>&1 | sed -n 's/^version: *\([0-9][0-9]*\).*/\1/p' | head -n 1)
  echo "${VERSION:-0}"
}

Stop()
{
  case "$SYSTEM" in
    Linux)
      $CONTROL disable --now "$UNIT" > /dev/null 2>&1 || true ;;
    Darwin)
      launchctl bootout "gui/$(id -u)/$LABEL" > /dev/null 2>&1 || true ;;
  esac
}

if [ -n "$REMOVE" ]
then
  [ -r "$STATE" ] || Fail "nothing of arrakis-local.sh is set up here, $STATE is not there"
  UNIT_FILE=$(Recall unit)
  ENGINE_FILE=$(Recall engine)

  Say "takes away the service, $UNIT_FILE, ${ENGINE_FILE:+$ENGINE_FILE, }$BASE: the model and llama-server"
  [ -n "$DRY" ] && exit 0
  Ask "Remove them? [y/N]" || Fail "nothing removed"

  Stop
  rm -f "$UNIT_FILE"
  [ -n "$ENGINE_FILE" ] && rm -f "$ENGINE_FILE"
  [ "$SYSTEM" = Linux ] && { $CONTROL daemon-reload > /dev/null 2>&1 || true; }
  rm -rf "$BASE"
  Say "removed; llama.cpp of Homebrew, when it was taken, stays: brew uninstall llama.cpp"
  exit 0
fi

# The machine: memory, what of it is free, the physical cores, a GPU

if [ "$SYSTEM" = Linux ]
then
  TOTAL=$(awk '/^MemTotal:/ { print int($2 / 1024) }' /proc/meminfo)
  FREE=$(awk '/^MemAvailable:/ { print int($2 / 1024) }' /proc/meminfo)
  CORES=$( (lscpu -p=core,socket 2> /dev/null || true) | grep -v '^#' | sort -u | wc -l)
  [ "$CORES" -gt 0 ] || CORES=$(getconf _NPROCESSORS_ONLN)
  GPU=
  VULKAN=

  if ls /dev/dri/renderD* > /dev/null 2>&1 &&
     { ldconfig -p 2> /dev/null | grep -q 'libvulkan\.so\.1'; }
  then
    # A GPU of the kernel and the loader of Vulkan: with --gpu llama-server puts the layers there that fit
    VULKAN=vulkan-
    GPU=Vulkan
  fi

  if command -v nvidia-smi > /dev/null 2>&1
  then
    GPU="$GPU${GPU:+, }$(nvidia-smi --query-gpu=name,memory.total --format=csv,noheader 2> /dev/null | head -n 1)"
  fi
else
  TOTAL=$(( $(sysctl -n hw.memsize) / 1048576 ))
  FREE=$(vm_stat | awk -v page="$(sysctl -n hw.pagesize)" '/^Pages (free|inactive|speculative):/ { gsub(/\./, "", $NF); pages += $NF } END { print int(pages * page / 1048576) }')
  CORES=$(sysctl -n hw.physicalcpu)
  GPU=$( [ "$ARCH" = arm64 ] && echo Metal || true)
fi

# The model of a run before gives its memory back when it is taken anew, if its service runs
BEFORE=$(Recall model)
[ -z "$BEFORE" ] || Running || BEFORE=

# The plugin of the installed TurboJedi: its instructions are what a model has to be taught on, its windows what a model
# taught on them has to be taught on as well, and arrakis.d is read since 0.21

PLUGIN=
WINDOWS=

if [ "$SYSTEM" = Linux ]
then
  command -v turbojedi > /dev/null 2>&1 || Fail "TurboJedi is not installed: curl -fsSL https://raw.githubusercontent.com/cyanide-burnout/TurboJedi/master/install.sh | sh"

  for FOLDER in /usr/local/share/turbojedi/plugins/020-arrakis /usr/share/turbojedi/plugins/020-arrakis
  do
    [ -r "$FOLDER/prompts/instructions.txt" ] && { PLUGIN=$FOLDER; break; }
  done

  [ -n "$PLUGIN" ] || Fail "TurboJedi has no plugin of Arrakis, 020-arrakis: TurboJedi 0.21 or later is needed"
  grep -q 'arrakis\.d' "$PLUGIN/settings.lua" || Fail "the plugin of Arrakis reads no arrakis.d: TurboJedi 0.21 or later is needed"
  INSTRUCTIONS=$(Hash "$PLUGIN/prompts/instructions.txt")
  [ -r "$PLUGIN/prompts/windows.txt" ] && WINDOWS=$(Hash "$PLUGIN/prompts/windows.txt")
fi

# The models of the manifest, a line each: name, url, sha256, size, memory, free, grade, context, thinking, budget,
# instructions, license, languages as ru,en, windows; it is plain JSON of a script, one object a model, taken as one line: awk
# of macOS splits a record of another RS at its line breaks

LIST=$(curl -fsSL --retry 3 "$MANIFEST") || Fail "the manifest $MANIFEST cannot be read"
LIST=$(printf '%s\n' "$LIST" | tr -d '\r\n' | awk '
  function get(text, key,    value)
  {
    if (!match(text, "\"" key "\"[ \t\r\n]*:[ \t\r\n]*")) return "-"
    value = substr(text, RSTART + RLENGTH)
    if (substr(value, 1, 1) == "\"") { value = substr(value, 2); return substr(value, 1, index(value, "\"") - 1) }
    match(value, "^[^,}\r\n]*")
    value = substr(value, 1, RLENGTH)
    gsub(/[ \t]/, "", value)
    return value
  }
  function list(text, key,    value)
  {
    if (!match(text, "\"" key "\"[ \t\r\n]*:[ \t\r\n]*\\[[^]]*\\]")) return "-"
    value = substr(text, RSTART, RLENGTH)
    sub(/^[^[]*\[/, "", value)
    gsub(/[]" \t\r\n]/, "", value)
    return (value == "") ? "-" : value
  }
  {
    count = split($0, parts, "}")
    for (index_ = 1; index_ <= count; index_ ++)
    {
      if (parts[index_] !~ /"name"/) continue
      text = parts[index_]
      print get(text, "name"), get(text, "url"), get(text, "sha256"), get(text, "size"), get(text, "memory"), get(text, "free"),
            get(text, "grade"), get(text, "context"), get(text, "thinking"), get(text, "budget"), get(text, "instructions"),
            get(text, "license"), list(text, "languages"), get(text, "windows")
    }
  }')

[ -n "$LIST" ] || Fail "the manifest $MANIFEST names no models"

# Free memory as the model of a run before is counted: it is stopped before the new one starts
SPARE=$FREE

if [ -n "$BEFORE" ]
then
  SPARE=$(( FREE + $(printf '%s\n' "$LIST" | awk -v name="$BEFORE" '$1 == name { print $5 }' | head -n 1) + 0 ))
fi

echo
echo "This machine: $SYSTEM $ARCH, $TOTAL MB of memory, $FREE MB of it free, $CORES cores${GPU:+, $GPU}"
echo
echo "Models of $MANIFEST:"

NUMBER=0
CHOSEN=
FITTING=

while read -r NAME URL SHA SIZE MEMORY NEED GRADE CONTEXT THINKING BUDGET TAUGHT LICENSE SPOKEN WINDOWED
do
  NUMBER=$((NUMBER + 1))
  NOTE=

  if [ -n "$PLUGIN" ] && [ "$TAUGHT" != "$INSTRUCTIONS" ]
  then
    # Taught on another request of the plugin than the one of this TurboJedi: it would answer worse than its grade
    NOTE="taught on other instructions of the plugin than these, not taken"
  elif [ -n "$PLUGIN" ] && [ "$WINDOWED" != - ] && [ "$WINDOWED" != "$WINDOWS" ]
  then
    NOTE="taught on other windows of the plugin than these, not taken"
  elif [ "$NEED" -gt "$SPARE" ]
  then
    NOTE="needs $NEED MB free"
  else
    FITTING=$NAME
  fi

  printf '  %d. %-30s grade %-5s %5d MB of the disk, %5d MB of memory %s\n' "$NUMBER" "$NAME" "$GRADE" "$((SIZE / 1048576))" "$MEMORY" "${NOTE:+ - $NOTE}"
done << EOF
$LIST
EOF

echo

# The best one the memory carries, the manifest goes from the smallest; --model or the user may choose another

CHOSEN=${MODEL:-$FITTING}

if [ -z "$MODEL" ] && [ -z "$YES" ] && Terminal
then
  printf 'The model, a number or a name [%s]: ' "${FITTING:-none fits}" > /dev/tty
  read -r ANSWER < /dev/tty || ANSWER=
  case "$ANSWER" in
    '')        ;;
    *[!0-9]*)  CHOSEN=$ANSWER ;;
    *)         CHOSEN=$(printf '%s\n' "$LIST" | sed -n "${ANSWER}p" | cut -d ' ' -f 1)
               [ -n "$CHOSEN" ] || Fail "the manifest has no model $ANSWER" ;;
  esac
fi

[ -n "$CHOSEN" ] || Fail "no model of the manifest fits this machine, --model NAME takes one all the same"

LINE=$(printf '%s\n' "$LIST" | awk -v name="$CHOSEN" '$1 == name')
[ -n "$LINE" ] || Fail "the manifest has no model $CHOSEN"
set -- $LINE
NAME=$1 URL=$2 SHA=$3 SIZE=$4 MEMORY=$5 NEED=$6 GRADE=$7 CONTEXT=$8 THINKING=$9
shift 9
BUDGET=$1 TAUGHT=$2 SPOKEN=$4 WINDOWED=$5

if [ -n "$PLUGIN" ] && [ "$TAUGHT" != "$INSTRUCTIONS" ]
then
  Fail "$NAME is taught on other instructions of the plugin than the ones of this TurboJedi, a model of its own is to come"
fi

# A model taught on the windows of the plugin as well has them in the manifest; one not taught on them is not told them,
# windows = no: it would not suggest any, and they would make the instructions three times as long
if [ -n "$PLUGIN" ] && [ "$WINDOWED" != - ] && [ "$WINDOWED" != "$WINDOWS" ]
then
  Fail "$NAME is taught on other windows of the plugin than the ones of this TurboJedi, a model of its own is to come"
fi

[ "$NEED" -le "$SPARE" ] || Say "$NAME needs $NEED MB of free memory, $SPARE MB are: it may swap or be killed"

# The engines of the plugin, one a language the model answers in as its manifest tells, Choose the model of the
# Plugins menu takes one: arrakis-s-ru and arrakis-s-en, the date and the hash of the name left out; one engine,
# local, of the language of the settings when the manifest tells none

SHORT=${NAME%-*-*}
[ -n "$SHORT" ] || SHORT=$NAME
ENGINES=local

if [ "$SPOKEN" != - ]
then
  ENGINES=$(printf '%s' "$SPOKEN" | tr ',' '\n' | sed "s/^/$SHORT-/" | tr '\n' ' ' | sed 's/ $//')
fi

# llama-server: the one of --llama, else one of the system of the release of llama.cpp the models are evaluated with or a
# later one, Homebrew on macOS, else that release downloaded; an older one may not know the architecture of a model

OLDER=
BREW=

if [ -n "$LLAMA_SERVER" ]
then
  case "$LLAMA_SERVER" in
    */*) SERVER=$(cd "$(dirname "$LLAMA_SERVER")" 2> /dev/null && pwd)/$(basename "$LLAMA_SERVER") ;;
    *)   SERVER=$(command -v "$LLAMA_SERVER" 2> /dev/null || true) ;;
  esac
  [ -n "$SERVER" ] && [ -f "$SERVER" ] && [ -x "$SERVER" ] || Fail "--llama $LLAMA_SERVER is no program"
else
  SERVER=$(command -v llama-server 2> /dev/null || true)

  if [ -n "$SERVER" ] && [ "$(Release "$SERVER")" -lt "${LLAMA#b}" ]
  then
    OLDER="$SERVER of the system is of $(Release "$SERVER"), older than $LLAMA"
    SERVER=
  fi
fi

if [ -z "$SERVER" ] && [ -z "$OLDER" ] && [ "$SYSTEM" = Darwin ] && command -v brew > /dev/null 2>&1
then
  BREW=1
fi

if [ -n "$LLAMA_SERVER" ]
then
  HOW="llama-server of --llama, $SERVER"
elif [ -n "$SERVER" ]
then
  HOW="llama-server of the system, $SERVER"
elif [ -n "$BREW" ]
then
  HOW="llama.cpp of Homebrew, brew install llama.cpp"
else
  case "$SYSTEM" in
    Linux)  BUILD=ubuntu-${OFFLOAD:+$VULKAN}$ARCH ;;
    Darwin) BUILD=macos-$ARCH ;;
  esac
  HOW="llama.cpp $LLAMA, $BUILD, into $BASE${OLDER:+; $OLDER}"
fi

# Where the layers of the model go: on Linux the CPU alone but with --gpu, the memory of the manifest is of the CPU

if [ "$SYSTEM" = Darwin ]
then
  WHERE=${GPU:-the CPU}
elif [ -n "$OFFLOAD" ]
then
  WHERE="the layers on ${GPU:-a GPU llama-server finds} as far as they fit"
else
  WHERE="the CPU alone${GPU:+, --gpu takes $GPU}"
fi

# The port of a run before, or the first free one from 8080 on: nothing answers there
PORT=$(Recall port)

if [ -z "$PORT" ]
then
  PORT=8080
  while [ "$PORT" -lt 8100 ]
  do
    STATUS=0
    curl --noproxy '*' -s -o /dev/null --max-time 2 "http://127.0.0.1:$PORT/" || STATUS=$?
    [ "$STATUS" -eq 7 ] && break
    PORT=$((PORT + 1))
  done
  [ "$PORT" -lt 8100 ] || Fail "no free port of 8080 to 8099"
fi

echo "The plan:"
echo "  model        $NAME, grade $GRADE, $((SIZE / 1048576)) MB into $BASE/models"
echo "  server       $HOW"
echo "  service      $SERVICE, llama-server on 127.0.0.1:$PORT, $CORES threads, context $CONTEXT, $WHERE"
[ -n "$DROP" ] && echo "  plugin       $DROP/$ENGINE, the engines $ENGINES of Arrakis"
echo "  record       $STATE, for arrakis-local.sh --remove"
echo

[ -n "$DRY" ] && exit 0
Ask "Set it up? [y/N]" || Fail "nothing done"

# The service is of a user of its own, the plugin of any: they read what root sets up whatever its umask is
[ "$(id -u)" -ne 0 ] || umask 022

mkdir -p "$BASE/models"
Record

if [ -n "$BREW" ]
then
  brew install llama.cpp || Fail "brew install llama.cpp has failed"
  SERVER=$(command -v llama-server) || Fail "Homebrew has given no llama-server"
elif [ -z "$SERVER" ]
then
  Fetch "$LLAMA_URL/llama-$LLAMA-bin-$BUILD.tar.gz" "$BASE/llama-$LLAMA-$BUILD.tar.gz" "$(LlamaHash "$BUILD")"
  rm -rf "$BASE/llama-$LLAMA"
  tar -xzf "$BASE/llama-$LLAMA-$BUILD.tar.gz" -C "$BASE"
  rm -f "$BASE/llama-$LLAMA-$BUILD.tar.gz"
  SERVER=$BASE/llama-$LLAMA/llama-server
fi

"$SERVER" --version > /dev/null 2>&1 || Fail "$SERVER does not run here: $("$SERVER" --version 2>&1 | head -n 1)"

Fetch "$URL" "$BASE/models/$NAME.gguf" "$SHA"

for OLD in "$BASE"/models/*.gguf
do
  # A model of a run before
  [ "$OLD" = "$BASE/models/$NAME.gguf" ] || rm -f "$OLD"
done

# The service: on 127.0.0.1 alone, no cache of prompts in memory (up to 8 GB of it by default, the memory of the
# manifest is measured without it), on Linux no GPU but with --gpu, the chat template without thinking when the model
# is taught so

# The command of the service as the arguments of the shell, each one whole: a path may hold blanks
set -- "$SERVER" -m "$BASE/models/$NAME.gguf" --host 127.0.0.1 --port "$PORT" -c "$CONTEXT" -t "$CORES" --cache-ram 0 --jinja --alias "$NAME" --no-webui
[ "$SYSTEM" = Linux ] && [ -z "$OFFLOAD" ] && set -- "$@" --device none
[ "$THINKING" = false ] && set -- "$@" --chat-template-kwargs '{"enable_thinking":false}'

Stop
mkdir -p "$(dirname "$SERVICE")"

if [ "$SYSTEM" = Linux ]
then
  GROUPS_=

  if [ "$(id -u)" -eq 0 ] && [ -n "$OFFLOAD" ] && [ -n "$VULKAN" ]
  then
    # The user of the service is made for it alone, the GPU is of these groups
    for GROUP in render video
    do
      if getent group "$GROUP" > /dev/null
      then
        GROUPS_="$GROUPS_ $GROUP"
      fi
    done
  fi

  {
    echo "# Written by arrakis-local.sh of TurboJedi, taken away by arrakis-local.sh --remove"
    echo "[Unit]"
    echo "Description=Arrakis: llama-server of $NAME for the plugin of TurboJedi"
    echo "After=network.target"
    echo
    echo "[Service]"
    printf 'ExecStart='
    for ARGUMENT in "$@"
    do
      # A word of systemd: in quotes, its backslashes and quotes escaped, % and $ doubled
      printf '"%s" ' "$(printf '%s' "$ARGUMENT" | sed -e 's/\\/\\\\/g' -e 's/"/\\"/g' -e 's/%/%%/g' -e 's/\$/$$/g')"
    done
    echo
    echo "Restart=on-failure"
    if [ "$(id -u)" -eq 0 ]
    then
      echo "DynamicUser=yes"
      [ -n "$GROUPS_" ] && echo "SupplementaryGroups=$GROUPS_"
      echo
      echo "[Install]"
      echo "WantedBy=multi-user.target"
    else
      echo
      echo "[Install]"
      echo "WantedBy=default.target"
    fi
  } > "$SERVICE"

  $CONTROL daemon-reload || Fail "$CONTROL cannot reload: is systemd running${CONTROL#systemctl} here?"
  $CONTROL enable --now "$UNIT" || Fail "$CONTROL cannot start $UNIT: $CONTROL status $UNIT tells why"
else
  {
    echo '<?xml version="1.0" encoding="UTF-8"?>'
    echo '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">'
    echo '<plist version="1.0">'
    echo '<dict>'
    echo "  <key>Label</key><string>$LABEL</string>"
    echo '  <key>ProgramArguments</key>'
    echo '  <array>'
    for ARGUMENT in "$@"
    do
      echo "    <string>$(Markup "$ARGUMENT")</string>"
    done
    echo '  </array>'
    echo '  <key>RunAtLoad</key><true/>'
    echo '  <key>KeepAlive</key><true/>'
    echo "  <key>StandardErrorPath</key><string>$(Markup "$BASE/llama-server.log")</string>"
    echo '</dict>'
    echo '</plist>'
  } > "$SERVICE"

  launchctl bootstrap "gui/$(id -u)" "$SERVICE" || Fail "launchctl cannot start $LABEL"
fi

# The engine of the plugin, a file of its own: arrakis.conf of the user is not touched

if [ -n "$DROP" ]
then
  mkdir -p "$DROP"
  {
    echo "# Written by arrakis-local.sh of TurboJedi, taken away by arrakis-local.sh --remove"

    if [ "$SPOKEN" = - ]
    then
      echo "url     = http://127.0.0.1:$PORT/v1/chat/completions"
      echo "model   = $NAME"
      echo "budget  = $BUDGET"
      if [ "$WINDOWED" = - ]; then echo "windows = no"; fi
    else
      for CODE in $(printf '%s' "$SPOKEN" | tr ',' ' ')
      do
        echo
        echo "[$SHORT-$CODE]"
        echo "url      = http://127.0.0.1:$PORT/v1/chat/completions"
        echo "model    = $NAME"
        echo "budget   = $BUDGET"
        echo "language = $CODE"
        if [ "$WINDOWED" = - ]; then echo "windows  = no"; fi
      done
    fi
  } > "$DROP/$ENGINE"
fi

Record

# A check: the model is loaded and answers a request of the API the plugin uses

Say "waits for llama-server to load $NAME"
WAIT=0

until curl --noproxy '*' -fs -o /dev/null --max-time 2 "http://127.0.0.1:$PORT/health"
do
  WAIT=$((WAIT + 2))
  [ "$WAIT" -lt 600 ] || Fail "llama-server has not come up on port $PORT in ten minutes"
  sleep 2
done

ANSWER=$(curl --noproxy '*' -fs --max-time 300 -H 'Content-Type: application/json' \
  -d "{\"model\":\"$NAME\",\"messages\":[{\"role\":\"user\",\"content\":\"Answer with one word: ready\"}],\"max_tokens\":16}" \
  "http://127.0.0.1:$PORT/v1/chat/completions") || Fail "llama-server does not answer a request on port $PORT"

case "$ANSWER" in
  *'"choices"'*) ;;
  *)             Fail "llama-server answers without choices: $ANSWER" ;;
esac

echo
Say "$NAME answers on http://127.0.0.1:$PORT/v1/chat/completions"

if [ -n "$DROP" ]
then
  Say "the plugin offers it as $ENGINES of $DROP/$ENGINE: Choose the model of the Plugins menu of TurboJedi"
else
  Say "for TurboJedi of a server: ssh -R $PORT:127.0.0.1:$PORT server, and there in arrakis.conf"
  Say "  url = http://127.0.0.1:$PORT/v1/chat/completions"
  Say "  model = $NAME"
fi

[ "$SYSTEM" = Linux ] && [ "$(id -u)" -ne 0 ] && Say "the service of the user runs while you are logged in: loginctl enable-linger keeps it after"
Say "arrakis-local.sh --remove takes it all away"
