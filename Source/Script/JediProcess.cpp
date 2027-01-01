// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

#define Uses_TProgram
#define Uses_TApplication
#define Uses_TDeskTop
#define Uses_TDialog
#define Uses_TButton
#define Uses_TStaticText
#define Uses_TParamText
#define Uses_TScrollBar
#define Uses_TDrawBuffer
#define Uses_TEvent
#define Uses_TKeys
#include <tvision/tv.h>

#include "JediProcess.h"
#include "JediClipboard.h"
#include "JournalSource.h"
#include "JournalTinter.h"
#include "PageView.h"
#include "Commands.h"

#include <time.h>
#include <poll.h>
#include <fcntl.h>
#include <spawn.h>
#include <errno.h>
#include <stdio.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>

#include <algorithm>

#define CAPTURE_QUIET   250                // Milliseconds a captured command may take before its dialog is shown
#define CAPTURE_LIMIT   (16 * 1024 * 1024) // Bytes of output kept, the rest is read and dropped so that the command does not stall
#define OUTPUT_LIMIT    100000             // Lines a window of output keeps, the oldest go
#define POLL_RUNNING    20                 // Milliseconds between looks at a running command
#define POLL_BACKGROUND 200
#define STOP_WAIT       500                // Milliseconds a command killed has to end, TurboJedi does not wait for longer
#define SPIN_INTERVAL   250                // Milliseconds a turn of the sign of a running command takes

#define STREAM_INHERIT  -1  // Of TurboJedi, for a command on the terminal
#define STREAM_NULL     -2  // /dev/null

extern char** environ;

// Helpers

static int64_t GetMilliseconds()
{
  struct timespec now;

  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec * 1000LL + now.tv_nsec / 1000000;
}

static void AddStream(posix_spawn_file_actions_t* actions, int stream, int target)
{
  if (stream == STREAM_NULL)
  {
    posix_spawn_file_actions_addopen(actions, target, "/dev/null", (target == STDIN_FILENO) ? O_RDONLY : O_WRONLY, 0);
    return;
  }

  if (stream >= 0)
  {
    // The pipe is closed on exec, its copy is not
    posix_spawn_file_actions_adddup2(actions, stream, target);
  }
}

static int StartProcess(pid_t* process, const std::vector<std::string>& arguments, int input, int output, int error, bool group)
{
  int result;
  sigset_t signals;
  std::vector<char*> list;
  posix_spawnattr_t attributes;
  posix_spawn_file_actions_t actions;

  if (arguments.empty())
  {
    // Nothing to run
    return EINVAL;
  }

  for (const std::string& argument : arguments)
  {
    list.push_back(const_cast<char*>(argument.c_str()));
  }

  list.push_back(nullptr);

  posix_spawn_file_actions_init(&actions);
  AddStream(&actions, input,  STDIN_FILENO);
  AddStream(&actions, output, STDOUT_FILENO);
  AddStream(&actions, error,  STDERR_FILENO);

  // Signals TurboJedi ignores or handles are the defaults of the command
  sigemptyset(&signals);
  sigaddset(&signals, SIGPIPE);
  sigaddset(&signals, SIGINT);
  sigaddset(&signals, SIGQUIT);
  sigaddset(&signals, SIGTSTP);
  sigaddset(&signals, SIGTTIN);
  sigaddset(&signals, SIGTTOU);
  sigaddset(&signals, SIGCHLD);
  sigaddset(&signals, SIGWINCH);
  posix_spawnattr_init(&attributes);
  posix_spawnattr_setsigdefault(&attributes, &signals);
  sigemptyset(&signals);
  posix_spawnattr_setsigmask(&attributes, &signals);
  posix_spawnattr_setpgroup(&attributes, 0);
  posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK | (group ? POSIX_SPAWN_SETPGROUP : 0));

  // glibc tells a command that cannot be executed by the result, not by an exit of the child
  result = posix_spawnp(process, list[0], &actions, &attributes, list.data(), environ);

  posix_spawnattr_destroy(&attributes);
  posix_spawn_file_actions_destroy(&actions);

  return result;
}

static bool OpenPipe(int handles[2])
{
  if (pipe2(handles, O_CLOEXEC) < 0)
  {
    return false;
  }

  // TurboJedi reads its end between events
  fcntl(handles[0], F_SETFL, O_NONBLOCK);
  return true;
}

// Reads what has come, false at the end of the stream
static bool Drain(int handle, std::string& text, size_t limit)
{
  ssize_t length;
  char buffer[65536];

  for (;;)
  {
    length = read(handle, buffer, sizeof(buffer));

    if ((length < 0) &&
        (errno == EINTR))
    {
      continue;
    }

    if (length < 0)
    {
      // Nothing more for now
      return errno == EAGAIN;
    }

    if (length == 0)
    {
      return false;
    }

    if (text.size() < limit)
    {
      // Beyond the limit it is read to keep the command going, not kept
      text.append(buffer, std::min<size_t>(length, limit - text.size()));
    }
  }
}

static JediOutcome Tell(int status)
{
  if (WIFSIGNALED(status))
  {
    return { "signal", WTERMSIG(status), "" };
  }

  return { "exit", WEXITSTATUS(status), "" };
}

static std::string Describe(const JediOutcome& outcome)
{
  if (outcome.how == "exit")    return "exit " + std::to_string(outcome.code);
  if (outcome.how == "signal")  return "killed by signal " + std::to_string(outcome.code) + " (" + strsignal(outcome.code) + ")";
  if (outcome.how == "timeout") return "stopped after " + std::to_string(outcome.code) + " s";
  if (outcome.how == "cancel")  return "cancelled";
  return outcome.text;
}

// The path of a program as posix_spawnp() would find it, empty when there is none to run
static std::string FindProgram(const std::string& name)
{
  size_t start;
  size_t end;
  const char* path;
  std::string list;
  std::string candidate;

  if (name.find('/') != std::string::npos)
  {
    return (access(name.c_str(), X_OK) == 0) ? name : std::string();
  }

  path = getenv("PATH");
  list = (path != nullptr) ? path : "/usr/local/bin:/usr/bin:/bin";

  for (start = 0; start <= list.size(); start = end + 1)
  {
    end       = std::min(list.find(':', start), list.size());
    candidate = ((end > start) ? list.substr(start, end - start) : std::string(".")) + "/" + name;

    if (access(candidate.c_str(), X_OK) == 0)
    {
      return candidate;
    }
  }

  return std::string();
}

static std::string FormatElapsed(int64_t milliseconds)
{
  char text[32];

  snprintf(text, sizeof(text), "%lld:%02lld", (long long)(milliseconds / 60000), (long long)(milliseconds / 1000 % 60));
  return text;
}

static std::vector<pid_t> leftovers;  // Killed and not ended: of sudo, which belongs to root, or stuck in the kernel

static void Stop(pid_t process)
{
  int status;
  pid_t result;
  int64_t deadline;

  // Its whole group goes, whatever it has started included
  kill(-process, SIGKILL);
  deadline = GetMilliseconds() + STOP_WAIT;

  while ((((result = waitpid(process, &status, WNOHANG)) == 0) || ((result < 0) && (errno == EINTR))) &&
         (GetMilliseconds() < deadline))
  {
    poll(nullptr, 0, POLL_RUNNING);
  }

  if (result == 0)
  {
    // It ends by itself, on the closed pipe for one; PollBackground() takes it then
    leftovers.push_back(process);
  }
}

std::string QuoteArguments(const std::vector<std::string>& arguments)
{
  std::string line;

  for (const std::string& argument : arguments)
  {
    if (!line.empty())
    {
      line += ' ';
    }

    if ((!argument.empty()) &&
        (argument.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789@%+=:,./_-") == std::string::npos))
    {
      // Nothing sh would take apart
      line += argument;
      continue;
    }

    // Single quotes keep everything, a quote of its own ends them, goes escaped and opens them again
    line += '\'';

    for (char character : argument)
    {
      if (character == '\'') line += "'\\''";
      else                   line += character;
    }

    line += '\'';
  }

  return line;
}

// Background

struct BackgroundCommand
{
  pid_t process;
  int error;  // Standard error, -1 once it has ended
  std::string line;
  std::string errors;
};

static std::vector<BackgroundCommand> commands;

bool RunBackground(const std::vector<std::string>& arguments, std::string& failure)
{
  int result;
  int handles[2];
  BackgroundCommand command;

  if (!OpenPipe(handles))
  {
    failure = strerror(errno);
    return false;
  }

  result = StartProcess(&command.process, arguments, STREAM_NULL, STREAM_NULL, handles[1], true);
  close(handles[1]);

  if (result != 0)
  {
    close(handles[0]);
    failure = (arguments.empty() ? std::string("Empty command") : arguments[0]) + ": " + strerror(result);
    return false;
  }

  command.error = handles[0];
  command.line  = QuoteArguments(arguments);
  commands.push_back(command);
  return true;
}

bool PollBackground(std::vector<std::string>& reports)
{
  int status;
  pid_t result;
  JediOutcome outcome;
  std::vector<BackgroundCommand>::iterator command;

  leftovers.erase(std::remove_if(leftovers.begin(), leftovers.end(), [&status] (pid_t process) { return waitpid(process, &status, WNOHANG) != 0; }), leftovers.end());

  command = commands.begin();

  while (command != commands.end())
  {
    if ((command->error >= 0) &&
        (!Drain(command->error, command->errors, CAPTURE_LIMIT)))
    {
      // Nothing more comes from it
      close(command->error);
      command->error = -1;
    }

    while (((result = waitpid(command->process, &status, WNOHANG)) < 0) && (errno == EINTR));

    if (result == 0)
    {
      // Still running
      ++ command;
      continue;
    }

    if (command->error >= 0)
    {
      // What it has written last, a process it has left behind may keep the pipe open
      Drain(command->error, command->errors, CAPTURE_LIMIT);
      close(command->error);
    }

    outcome = Tell(status);

    if ((result != command->process) ||
        (outcome.how != "exit") ||
        (outcome.code != 0))
    {
      // Success goes without a word
      reports.push_back(command->line + "\n\n" + Describe(outcome) + (command->errors.empty() ? "" : "\n\n" + command->errors));
    }

    command = commands.erase(command);
  }

  return (!commands.empty()) || (!leftovers.empty());
}

// Capture

class Capture
{
  public:

    pid_t process;
    int handles[2];  // Standard output and error, -1 at the end
    int status;
    bool ended;
    std::string output;
    std::string errors;

    // Waits up to the milliseconds for anything to read or the end, true once it has ended
    bool step(int wait);
};

bool Capture::step(int wait)
{
  int index;
  int count;
  pid_t result;
  struct pollfd pollers[2];

  count = 0;

  for (index = 0; index < 2; index ++)
  {
    if (handles[index] >= 0)
    {
      pollers[count ++] = { handles[index], POLLIN, 0 };
    }
  }

  // A command that has closed both its streams is looked at in short steps
  poll(pollers, count, (count > 0) ? wait : std::min(wait, POLL_RUNNING));

  for (index = 0; index < 2; index ++)
  {
    if ((handles[index] >= 0) &&
        (!Drain(handles[index], (index == 0) ? output : errors, CAPTURE_LIMIT)))
    {
      close(handles[index]);
      handles[index] = -1;
    }
  }

  while (((result = waitpid(process, &status, WNOHANG)) < 0) && (errno == EINTR));

  if (result != 0)
  {
    ended = true;

    for (index = 0; index < 2; index ++)
    {
      if (handles[index] >= 0)
      {
        // What it has written last, a process it has left behind may keep the pipe open
        Drain(handles[index], (index == 0) ? output : errors, CAPTURE_LIMIT);
        close(handles[index]);
        handles[index] = -1;
      }
    }
  }

  return ended;
}

#define cmCaptureDone     1300
#define cmCaptureTimeout  1301

class CaptureDialog : public TDialog
{
  public:

    CaptureDialog(Capture& capture, const std::string& line, int64_t deadline);

    void handleEvent(TEvent& event) override;

  private:

    Capture& capture;
    int64_t deadline;
};

CaptureDialog::CaptureDialog(Capture& capture, const std::string& line, int64_t deadline) :
  TWindowInit(&TDialog::initFrame),
  TDialog(TRect(0, 0, 60, 9), "Running"),
  capture(capture)
{
  std::string text;

  this->deadline = deadline;

  options |= ofCentered;
  text     = (line.size() > 160) ? (line.substr(0, 157) + "...") : line;

  insert(new TStaticText(TRect(2, 2, 58, 5), text));
  insert(new TButton(TRect(24, 6, 36, 8), "Cancel", cmCancel, bfDefault));
}

void CaptureDialog::handleEvent(TEvent& event)
{
  JournalPoll* poll;

  if ((event.what == evBroadcast) &&
      (event.message.command == cmJournalPoll))
  {
    // Between the events: the windows go on, the command is read
    poll          = static_cast<JournalPoll*>(event.message.infoPtr);
    poll->timeout = std::min(poll->timeout, POLL_RUNNING);

    if (capture.step(0))
    {
      endModal(cmCaptureDone);
    }
    else if ((deadline > 0) &&
             (GetMilliseconds() >= deadline))
    {
      endModal(cmCaptureTimeout);
    }

    // Every window gets it as well
    return;
  }

  TDialog::handleEvent(event);
}

JediOutcome CaptureCommand(const std::vector<std::string>& arguments, int timeout, std::string& output, std::string& errors)
{
  int result;
  int streams[2][2];
  int64_t quiet;
  int64_t deadline;
  ushort answer;
  Capture capture;
  CaptureDialog* dialog;

  if (!OpenPipe(streams[0]))
  {
    return { "error", 0, strerror(errno) };
  }

  if (!OpenPipe(streams[1]))
  {
    close(streams[0][0]);
    close(streams[0][1]);
    return { "error", 0, strerror(errno) };
  }

  result = StartProcess(&capture.process, arguments, STREAM_NULL, streams[0][1], streams[1][1], true);

  close(streams[0][1]);
  close(streams[1][1]);

  if (result != 0)
  {
    close(streams[0][0]);
    close(streams[1][0]);
    return { "error", 0, (arguments.empty() ? std::string("Empty command") : arguments[0]) + ": " + strerror(result) };
  }

  capture.handles[0] = streams[0][0];
  capture.handles[1] = streams[1][0];
  capture.ended      = false;
  capture.status     = 0;
  quiet              = GetMilliseconds() + CAPTURE_QUIET;
  deadline           = (timeout > 0) ? (GetMilliseconds() + timeout * 1000LL) : 0;
  answer             = cmCaptureDone;

  while ((!capture.ended) &&
         (GetMilliseconds() < quiet))
  {
    // A short command ends before anything is shown
    capture.step(POLL_RUNNING);
  }

  if (!capture.ended)
  {
    dialog = new CaptureDialog(capture, QuoteArguments(arguments), deadline);
    answer = TProgram::deskTop->execView(dialog);
    TObject::destroy(dialog);
  }

  if (!capture.ended)
  {
    // Cancelled or out of time, what it has written so far is kept
    capture.step(0);
  }

  if (!capture.ended)
  {
    Stop(capture.process);

    for (int index = 0; index < 2; index ++)
    {
      if (capture.handles[index] >= 0)
      {
        // What it has written last
        Drain(capture.handles[index], (index == 0) ? capture.output : capture.errors, CAPTURE_LIMIT);
        close(capture.handles[index]);
      }
    }
  }

  output = std::move(capture.output);
  errors = std::move(capture.errors);

  if (answer == cmCaptureTimeout) return { "timeout", timeout, "" };
  if (answer != cmCaptureDone)    return { "cancel", 0, "" };

  return Tell(capture.status);
}

// Output

class OutputView : public PageView
{
  public:

    OutputView(const TRect& bounds, TScrollBar* horizontal, TScrollBar* vertical);

    void draw() override;
    void add(const std::string& text);    // Bytes as they come, lines are made of them
    void finish(const std::string& end);  // Of what has come without a line break, then the outcome

  private:

    std::string rest;
    JournalPaint paint;
    std::vector<std::vector<JournalTint>> tints;

    void put(const std::string& line);
};

OutputView::OutputView(const TRect& bounds, TScrollBar* horizontal, TScrollBar* vertical) :
  PageView(bounds, horizontal, vertical, std::vector<std::string>(), false)
{
  paint = JournalPaint {};
}

void OutputView::put(const std::string& line)
{
  bool bottom;
  int width;

  // The view follows the output while it is at its end
  bottom = (delta.y + size.y >= (int)lines.size());

  lines.emplace_back();
  tints.emplace_back();
  TakeJournalEscapes(line, 0, line.size(), lines.back(), tints.back(), paint);

  if (lines.size() > OUTPUT_LIMIT)
  {
    // The oldest go, a part at once: every line moved for each new one would take longer than the command writes
    lines.erase(lines.begin(), lines.begin() + OUTPUT_LIMIT / 10);
    tints.erase(tints.begin(), tints.begin() + OUTPUT_LIMIT / 10);
    scrollTo(delta.x, std::max(0, delta.y - OUTPUT_LIMIT / 10));
  }

  width = std::max<int>(limit.x, strwidth(lines.back()));
  setLimit(width, lines.size());

  if (bottom)
  {
    scrollTo(delta.x, std::max<int>(0, (int)lines.size() - size.y));
  }

  drawView();
}

void OutputView::add(const std::string& text)
{
  size_t start;
  size_t end;

  rest += text;
  start = 0;

  while ((end = rest.find('\n', start)) != std::string::npos)
  {
    put(rest.substr(start, end - start));
    start = end + 1;
  }

  rest.erase(0, start);
}

void OutputView::finish(const std::string& end)
{
  if (!rest.empty())
  {
    put(rest);
    rest.clear();
  }

  put("[" + end + "]");
}

void OutputView::draw()
{
  int x;
  int y;
  int from;
  size_t index;
  TDrawBuffer buffer;
  TColorAttr color;

  PageView::draw();
  color = mapColor(1);

  for (y = 0; y < size.y; y ++)
  {
    index = delta.y + y;

    if ((index >= lines.size()) ||
        (tints[index].empty()))
    {
      continue;
    }

    buffer.moveChar(0, ' ', color, size.x);
    buffer.moveStr(0, lines[index], color, size.x, delta.x);

    for (const JournalTint& tint : tints[index])
    {
      // Columns of the text in front of the tint, the scroll takes delta.x of them
      from = strwidth(TStringView(lines[index].data(), tint.start));
      x    = from - delta.x;

      if (x >= size.x)
      {
        continue;
      }

      if (x >= 0) buffer.moveStr(x, TStringView(lines[index].data() + tint.start, tint.end - tint.start), tint.paint.apply(color), size.x - x);
      else        buffer.moveStr(0, TStringView(lines[index].data() + tint.start, tint.end - tint.start), tint.paint.apply(color), size.x, -x);
    }

    writeLine(0, y, size.x, 1, buffer);
  }
}

class OutputWindow : public TDialog
{
  public:

    OutputWindow(const TRect& bounds, const std::string& line, pid_t process, int handle);
    ~OutputWindow();

    void handleEvent(TEvent& event) override;
    const char* getTitle(short size) override;

  private:

    pid_t process;  // Zero once it has ended
    int handle;
    int64_t started;
    int64_t turn;   // Of the sign shown last
    std::string caption;
    OutputView* view;
    TParamText* status;

    void read();
    void tell();
    void copy();
};

OutputWindow::OutputWindow(const TRect& bounds, const std::string& line, pid_t process, int handle) :
  TWindowInit(&TDialog::initFrame),
  TDialog(bounds, nullptr)
{
  TRect extent;
  TScrollBar* horizontal;
  TScrollBar* vertical;

  this->process = process;
  this->handle  = handle;
  started       = GetMilliseconds();
  turn          = -1;

  caption    = line;
  flags     |= wfGrow | wfZoom;
  growMode   = gfGrowAll | gfGrowRel;
  horizontal = standardScrollBar(sbHorizontal | sbHandleKeyboard);
  vertical   = standardScrollBar(sbVertical   | sbHandleKeyboard);

  extent = getExtent();
  extent.grow(-1, -1);
  extent.b.y -= 3;
  view        = new OutputView(extent, horizontal, vertical);

  // Left of the buttons: that it runs and for how long, then how it has ended
  status = new TParamText(TRect(extent.a.x + 1, extent.b.y + 1, extent.b.x / 2 - 14, extent.b.y + 2));

  insert(view);
  insert(status);
  insert(new TButton(TRect(extent.b.x / 2 - 13, extent.b.y + 1, extent.b.x / 2 - 1, extent.b.y + 3), "~C~opy",  cmPageCopy, bfNormal));
  insert(new TButton(TRect(extent.b.x / 2 + 1,  extent.b.y + 1, extent.b.x / 2 + 13, extent.b.y + 3), "C~l~ose", cmOK,       bfDefault));

  view->select();
  tell();
}

OutputWindow::~OutputWindow()
{
  if (handle >= 0)
  {
    ::close(handle);
  }

  if (process != 0)
  {
    // Closed while it runs
    Stop(process);
  }
}

const char* OutputWindow::getTitle(short size)
{
  static std::string title;

  // The command, with its end cut off to fit
  title = ((short)caption.size() > size) && (size > 3) ? (caption.substr(0, size - 3) + "...") : caption;
  return title.c_str();
}

void OutputWindow::tell()
{
  static const char signs[] = "|/-\\";
  int64_t elapsed;

  elapsed = GetMilliseconds() - started;

  if ((process != 0) &&
      (elapsed / SPIN_INTERVAL != turn))
  {
    // A sign that turns while it runs, an output that has stopped coming does not tell it apart from an end
    turn = elapsed / SPIN_INTERVAL;
    status->setText("%c Running %s", signs[turn % 4], FormatElapsed(elapsed).c_str());
  }
}

void OutputWindow::read()
{
  int status;
  pid_t result;
  std::string text;
  JediOutcome outcome;

  if ((handle >= 0) &&
      (!Drain(handle, text, CAPTURE_LIMIT)))
  {
    ::close(handle);
    handle = -1;
  }

  if (!text.empty())
  {
    view->add(text);
  }

  if (process == 0)
  {
    return;
  }

  while (((result = waitpid(process, &status, WNOHANG)) < 0) && (errno == EINTR));

  if (result == 0)
  {
    // Still running
    return;
  }

  if (handle >= 0)
  {
    // What it has written last, a process it has left behind may keep the pipe open
    text.clear();
    Drain(handle, text, CAPTURE_LIMIT);
    ::close(handle);
    handle = -1;
    view->add(text);
  }

  process = 0;
  outcome = Tell(status);
  view->finish(Describe(outcome));
  this->status->setText("%s after %s", Describe(outcome).c_str(), FormatElapsed(GetMilliseconds() - started).c_str());
}

void OutputWindow::copy()
{
  std::string text;

  for (const std::string& line : view->lines)
  {
    text += line;
    text += '\n';
  }

  CopyClipboardText(text);
}

void OutputWindow::handleEvent(TEvent& event)
{
  JournalPoll* poll;

  if ((event.what == evBroadcast) &&
      (event.message.command == cmJournalPoll))
  {
    // Read between the events like the journals, in short steps while it runs
    poll = static_cast<JournalPoll*>(event.message.infoPtr);
    read();
    tell();

    if (process != 0)
    {
      poll->timeout = std::min(poll->timeout, POLL_RUNNING);
    }

    return;
  }

  if (((event.what == evCommand) && (event.message.command == cmPageCopy)) ||
      ((event.what == evKeyDown) && (event.keyDown.keyCode == kbCtrlIns)))
  {
    copy();
    clearEvent(event);
    return;
  }

  if (((event.what == evCommand) && ((event.message.command == cmCancel) || (event.message.command == cmOK))) ||
      ((event.what == evKeyDown) && (event.keyDown.keyCode == kbEsc)))
  {
    // Not modal, it closes like a window; cmClose of a button would carry the button and a window takes it only from itself
    clearEvent(event);
    close();
    return;
  }

  TDialog::handleEvent(event);
}

bool OpenOutput(const std::vector<std::string>& arguments, std::string& failure)
{
  int result;
  int handles[2];
  pid_t process;
  TRect bounds;
  std::string path;
  std::string buffer;
  std::vector<std::string> command;

  command = arguments;

  if ((!arguments.empty()) &&
      (!(path = FindProgram(arguments[0])).empty()) &&
      (!(buffer = FindProgram("stdbuf")).empty()))
  {
    // Into a pipe stdio writes by blocks, tracepath would show nothing until it ends: by lines as on a terminal. A program
    // not there stays for posix_spawnp() to tell
    command = { buffer, "-oL", "-eL", path };
    command.insert(command.end(), arguments.begin() + 1, arguments.end());
  }

  if (!OpenPipe(handles))
  {
    failure = strerror(errno);
    return false;
  }

  // Standard output and error go into the window together, in the order they come
  result = StartProcess(&process, command, STREAM_NULL, handles[1], handles[1], true);
  close(handles[1]);

  if (result != 0)
  {
    close(handles[0]);
    failure = (arguments.empty() ? std::string("Empty command") : arguments[0]) + ": " + strerror(result);
    return false;
  }

  bounds = TProgram::deskTop->getExtent();
  bounds.grow(-2, -1);
  TProgram::deskTop->insert(new OutputWindow(bounds, QuoteArguments(arguments), process, handles[0]));
  return true;
}

// Terminal

JediOutcome RunTerminal(const std::vector<std::string>& arguments)
{
  int result;
  int status;
  char code[8];
  char character;
  pid_t process;
  ssize_t length;
  std::string line;
  JediOutcome outcome;
  struct sigaction ignore {};
  struct sigaction interrupt;
  struct sigaction quit;

  TProgram::application->suspend();

  for (char symbol : QuoteArguments(arguments))
  {
    // An argument may come from an entry, a sequence of the terminal in it must not reach the terminal
    snprintf(code, sizeof(code), (((unsigned char)symbol < ' ') || (symbol == '\x7f')) ? "\\x%02x" : "%c", (unsigned char)symbol);
    line += code;
  }

  printf("\n$ %s\n", line.c_str());
  fflush(stdout);

  // As system() does: Ctrl-C and Ctrl-\ are for the command, it runs in the group of the terminal
  ignore.sa_handler = SIG_IGN;
  sigaction(SIGINT,  &ignore, &interrupt);
  sigaction(SIGQUIT, &ignore, &quit);

  result = StartProcess(&process, arguments, STREAM_INHERIT, STREAM_INHERIT, STREAM_INHERIT, false);

  if (result == 0)
  {
    while ((waitpid(process, &status, 0) < 0) && (errno == EINTR));

    outcome = Tell(status);
  }
  else
  {
    outcome = { "error", 0, (arguments.empty() ? std::string("Empty command") : arguments[0]) + ": " + strerror(result) };
  }

  sigaction(SIGINT,  &interrupt, nullptr);
  sigaction(SIGQUIT, &quit,      nullptr);

  printf("\n[%s] Press Enter to return to TurboJedi", Describe(outcome).c_str());
  fflush(stdout);

  // The terminal is in its line mode meanwhile, the line is read up to its end
  do
  {
    length = read(STDIN_FILENO, &character, 1);
  }
  while (((length < 0) && (errno == EINTR)) ||
         ((length > 0) && (character != '\n')));

  TProgram::application->resume();
  TProgram::application->redraw();

  return outcome;
}
