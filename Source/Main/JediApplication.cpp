// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026

#define Uses_TDeskTop
#define Uses_TSubMenu
#define Uses_TMenuItem
#define Uses_TMenu
#define Uses_TMenuView
#define Uses_TStatusDef
#define Uses_TStatusItem
#define Uses_TEvent
#define Uses_TKeys
#define Uses_TRect
#define Uses_TFileDialog
#define Uses_TFileInputLine
#define Uses_MsgBox
#define Uses_THardwareInfo
#define Uses_TDialog
#define Uses_TRadioButtons
#define Uses_TSItem
#define Uses_TButton
#include "Version.h"
#include "JediApplication.h"
#include "PageDialog.h"
#include "WindowsDialog.h"
#include "JediStatusLine.h"
#include "JournalLayout.h"
#include "JournalWindow.h"
#include "TimelineWindow.h"
#include "Commands.h"
#include "JournalSource.h"
#ifdef USE_UPDATE
#include "UpdateDialog.h"
#endif
#include "JediProcess.h"
#include "JediScript.h"
#include "JediService.h"
#include "ActionDialogs.h"
#include "WatchWindow.h"
#include "JediReport.h"
#include "JediShadow.h"

#include <time.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <algorithm>

#define DEFAULT_CAPACITY  100000
#define REPEAT_DELAY      495     // Milliseconds from a press of a mouse button to its first repeat, Turbo Vision waits for more than 8 ticks of 55
#define REPEAT_INTERVAL   110     // Milliseconds between next repeats, more than 1 tick

// JediApplication

JediApplication::JediApplication(const JournalFilter& filter, int history, const std::string& layout, const std::string& settings) :
  TProgInit(&JediApplication::initStatusLine, &JediApplication::initMenuBar, &TProgram::initDeskTop)
{
  TRect bounds;
  std::string error;

  this->filter  = filter;
  this->history = history;

  // TProgram has set the shadows of the screen before, the level chosen goes over them
  ApplyJediShadow();

  focused = nullptr;
  number  = 0;
  held    = { };
  repeat  = 0;

  // Right corner of the menu bar, " HH:MM:SS "
  bounds     = getExtent();
  bounds.a.x = bounds.b.x - 10;
  bounds.b.y = bounds.a.y + 1;
  clock      = new JediClock(bounds);

  insert(clock);

  if ((layout.empty()) ||
      (!load(layout, error)))
  {
    // No layout to start with, a window of the command line filter
    open(filter);
  }

#ifdef USE_UPDATE
  update.load(settings);
  automatic = update.due() && update.start();

  if ((!update.chosen) &&
      (!settings.empty()))
  {
    // The first start asks after the windows are up, a user of an older release without the file is asked as well
    TEvent event;

    event.what            = evCommand;
    event.message.command = cmJournalUpdateAsk;
    event.message.infoPtr = nullptr;
    putEvent(event);
  }
#endif
}

TStatusLine* JediApplication::initStatusLine(TRect bounds)
{
  TStatusItem* hidden;

  bounds.a.y = bounds.b.y - 1;

  // Keys without a label
  hidden = new TStatusItem(0, kbCtrlC, cmQuit);

  // Actions the way Far and Windows open them, Alt-F10 of the menu as in the IDEs of Borland is the main one
  hidden = new TStatusItem(0, kbF11, cmJournalActions, new TStatusItem(0, kbShiftF10, cmJournalActions, hidden));

  // The levels of the window of the filter, and the journals by the key they have had before 0.20
  hidden = new TStatusItem(0, kbF3, cmJournalLevels, new TStatusItem(0, kbShiftF7, cmJournalSource, hidden));

  // The windows of watches and the timeline tell their own keys, a Mac has Backspace for Delete; the items are clicked
  // as well
  return new JediStatusLine(bounds,
    *new TStatusDef(hcTimeline, hcTimeline,
      new TStatusItem("~F1~ Help",           kbF1,    cmJournalHelp,
      new TStatusItem("~B~ Bars",            kbNoKey, cmTimelineBars,
      new TStatusItem("~L~ Scale",           kbNoKey, cmTimelineScale,
      new TStatusItem("~Z~ Zoom",            kbNoKey, cmTimelineZoom,
      new TStatusItem("~U~ UTC",             kbNoKey, cmTimelineZone,
      new TStatusItem("~Ctrl-Z~ Back",       kbNoKey, cmJournalBack,
      new TStatusItem("~Ctrl-T~ Range",      kbNoKey, cmJournalTime,
      new TStatusItem("~Alt-X~ Exit",        kbAltX,  cmQuit,
      new TStatusItem(0, kbCtrlC, cmQuit))))))))),
    new TStatusDef(hcWatchList, hcWatchList,
      new TStatusItem("~F1~ Help",           kbF1,    cmJournalHelp,
      new TStatusItem("~Enter~ Lines",       kbNoKey, cmWatchOpen,
      new TStatusItem("~Backspace~ Remove",  kbNoKey, cmWatchRemove,
      new TStatusItem("~U~ UTC",             kbNoKey, cmWatchUniversal,
      new TStatusItem("~Esc~ Close",         kbNoKey, cmClose,
      new TStatusItem("~Alt-X~ Exit",        kbAltX,  cmQuit,
      new TStatusItem(0, kbCtrlC, cmQuit))))))),
    new TStatusDef(hcWatchLines, hcWatchLines,
      new TStatusItem("~F1~ Help",           kbF1,    cmJournalHelp,
      new TStatusItem("~Enter~ Go to entry", kbNoKey, cmWatchOpen,
      new TStatusItem("~Backspace~ Delete",  kbNoKey, cmWatchRemove,
      new TStatusItem("~F8~ Clear",          kbNoKey, cmJournalClear,
      new TStatusItem("~U~ UTC",             kbNoKey, cmWatchUniversal,
      new TStatusItem("~Esc~ Close",         kbNoKey, cmClose,
      new TStatusItem("~Alt-X~ Exit",        kbAltX,  cmQuit,
      new TStatusItem(0, kbCtrlC, cmQuit)))))))),
    new TStatusDef(0, 0xffff,
      new TStatusItem("~F1~ Help",      kbF1,    cmJournalHelp,
      new TStatusItem("~F2~ New",       kbF2,    cmJournalNew,
      new TStatusItem("~F4~ Filter",    kbF4,    cmJournalFilter,
      new TStatusItem("~F7~ Source",    kbF7,    cmJournalSource,
      new TStatusItem("~Ctrl-F~ Find",  kbCtrlF, cmJournalFind,
      new TStatusItem("~Space~ Pause",  kbNoKey, cmJournalPause,
      new TStatusItem("~Alt-X~ Exit",   kbAltX,  cmQuit,
      hidden))))))))))));
}

TMenuBar* JediApplication::initMenuBar(TRect bounds)
{
  TMenuItem* items;

  bounds.b.y = bounds.a.y + 1;

  // Window shortcuts live here, the menu bar handles them without a status line item
  TSubMenu& menu =
    *new TSubMenu("~F~ile", kbAltF) +
      *new TMenuItem("~N~ew window",     cmJournalNew,    kbF2,      hcNoContext, "F2") +
      *new TMenuItem("~C~lone window",   cmJournalClone,  kbShiftF2, hcNoContext, "Shift-F2") +
      *new TMenuItem("~O~pen layout...", cmJournalOpen,   kbCtrlO,   hcNoContext, "Ctrl-O") +
      *new TMenuItem("~S~ave layout...", cmJournalSave,   kbCtrlS,   hcNoContext, "Ctrl-S") +
      newLine() +
      *new TMenuItem("~E~xport lines...", cmJournalExport, kbCtrlE, hcNoContext, "Ctrl-E") +
      newLine() +
      *new TMenuItem("E~x~it",           cmQuit,          kbAltX,    hcNoContext, "Alt-X") +
    *new TSubMenu("~J~ournal", kbAltJ) +
      *new TMenuItem("Fil~t~er...",     cmJournalFilter,       kbF4,      hcNoContext, "F4") +
      *new TMenuItem("~L~evels...",     cmJournalLevels,       kbF3,      hcNoContext, "F3") +
      *new TMenuItem("~S~ource...",     cmJournalSource,       kbF7,      hcNoContext, "F7") +
      *new TMenuItem("T~i~me...",       cmJournalTime,         kbCtrlT,   hcNoContext, "Ctrl-T") +
      *new TMenuItem("Col~u~mns...",    cmJournalColumns,      kbCtrlK,   hcNoContext, "Ctrl-K") +
      *new TMenuItem("~W~rap lines",    cmJournalWrap,         kbCtrlW,   hcNoContext, "Ctrl-W") +
      *new TMenuItem("N~e~west on top", cmJournalReverse,      kbCtrlR,   hcNoContext, "Ctrl-R") +
      *new TMenuItem("~M~arked only",   cmJournalMarked,       kbCtrlD,   hcNoContext, "Ctrl-D") +
      *new TMenuItem("~H~ighlight...",  cmJournalHighlight,    kbCtrlL,   hcNoContext, "Ctrl-L") +
      newLine() +
      *new TMenuItem("~F~ind...",       cmJournalFind,         kbCtrlF,   hcNoContext, "Ctrl-F") +
      *new TMenuItem("Find ~n~ext",     cmJournalFindNext,     kbCtrlN,   hcNoContext, "Ctrl-N") +
      *new TMenuItem("Find p~r~evious", cmJournalFindPrevious, kbCtrlP,   hcNoContext, "Ctrl-P") +
      *new TMenuItem("~D~etails...",    cmJournalDetails,      kbNoKey,   hcNoContext, "Enter") +
      *new TMenuItem("~A~ctions...",    cmJournalActions,      kbAltF10,  hcNoContext, "Alt-F10") +
      newLine() +
      *new TMenuItem("~G~o to time...", cmJournalGoTo,         kbCtrlG,   hcNoContext, "Ctrl-G") +
      *new TMenuItem("S~y~nc windows",  cmJournalSync,         kbAltG,    hcNoContext, "Alt-G") +
      *new TMenuItem("Ti~m~eline",      cmJournalTimeline,     kbAltT,    hcNoContext, "Alt-T") +
      *new TMenuItem("Undo na~v~igation", cmJournalBack,       kbCtrlZ,   hcNoContext, "Ctrl-Z") +
      *new TMenuItem("Redo n~a~vigation", cmJournalForward,    kbCtrlY,   hcNoContext, "Ctrl-Y") +
      newLine() +
      *new TMenuItem("~P~ause",         cmJournalPause,        kbNoKey,   hcNoContext, "Space") +
      *new TMenuItem("C~o~py",          cmJournalCopy,         kbCtrlIns, hcNoContext, "Ctrl-Ins") +
      *new TMenuItem("~C~lear",         cmJournalClear,        kbF8,      hcNoContext, "F8");

  // The items of the plugins not bound to an entry, then what the plugins have made: the plugins are loaded before the
  // application, a line goes between two plugins and before the watches, the name of a plugin stands where a menu has
  // the key of an item
  items = MakePluginMenu(bounds.b.x - bounds.a.x - 8);

  menu + *new TSubMenu("~P~lugins", kbAltP);

  if (items != nullptr)
  {
    menu + *items + newLine();
  }

  menu +
      *new TMenuItem("Wa~t~ches", cmJournalWatches, kbF12, hcNoContext, "F12") +
      *new TMenuItem("C~o~nsole", cmJournalConsole, kbNoKey) +
    *new TSubMenu("~W~indow", kbAltW) +
      *new TMenuItem("~T~ile",        cmTile,           kbF9,      hcNoContext, "F9") +
      *new TMenuItem("C~a~scade",     cmCascade,        kbNoKey) +
      *new TMenuItem("~Z~oom",        cmZoom,           kbF5,      hcNoContext, "F5") +
      *new TMenuItem("~S~ize/Move",   cmResize,         kbCtrlF5,  hcNoContext, "Ctrl-F5") +
      *new TMenuItem("~N~ext",        cmNext,           kbF6,      hcNoContext, "F6") +
      *new TMenuItem("~P~revious",    cmPrev,           kbShiftF6, hcNoContext, "Shift-F6") +
      *new TMenuItem("~L~ist...",     cmJournalWindows, kbAlt0,    hcNoContext, "Alt-0") +
      *new TMenuItem("Shado~w~s...",  cmJournalShadows, kbNoKey) +
      *new TMenuItem("~C~lose",       cmClose,          kbAltF3,   hcNoContext, "Alt-F3") +
    *new TSubMenu("~H~elp", kbAltH) +
      *new TMenuItem("~K~eys",              cmJournalHelp,   kbF1,      hcNoContext, "F1") +
#ifdef USE_UPDATE
      *new TMenuItem("Check for ~u~pdates", cmJournalUpdate, kbNoKey) +
#endif
      *new TMenuItem("~A~bout",             cmJournalAbout,  kbNoKey);

  return new TMenuBar(bounds, menu);
}

void JediApplication::getEvent(TEvent& event)
{
  uint64_t ticks;

  TApplication::getEvent(event);
  TranslateMenuKey(event, TopView());
  ticks = THardwareInfo::getTickCountMs();

  if (event.what & (evMouseDown | evMouseMove | evMouseAuto)) held = event.mouse;
  if (event.what & evMouseUp)                                 held.buttons = 0;
  if (event.what & evMouseDown)                               repeat = ticks + REPEAT_DELAY;
  if (event.what & evMouseAuto)                               repeat = ticks + REPEAT_INTERVAL;

  if ((event.what   == evNothing) &&
      (held.buttons != 0) &&
      (ticks        >= repeat))
  {
    // Turbo Vision repeats a held button only along with input from the terminal, and the terminal tells nothing while the mouse stays still
    held.eventFlags = 0;
    event.what      = evMouseAuto;
    event.mouse     = held;
    repeat          = ticks + REPEAT_INTERVAL;
  }

  if ((event.what == evNothing) &&
      ((!problems.empty()) || (!reports.empty()) || HasPluginEvents()) &&
      (TopView() == this))
  {
    // Problems of the plugins at start, commands of actions in the background that have ended badly, descriptors and
    // timers of plugins that are due: told when nothing modal would swallow the command, nor Lua run meanwhile
    event.what            = evCommand;
    event.message.command = (!problems.empty()) ? cmJournalPlugins : (!reports.empty()) ? cmJournalReports : cmJournalPluginEvents;
    event.message.infoPtr = nullptr;
  }

  if (event.what & (evKeyDown | evMouseDown))
  {
    // The user acts: what a caller of the bus has done is not news anymore, idle() draws the status line without it
    ClearServiceNotice();
  }

  if (event.what != evNothing)
  {
    // Whatever the event has changed, idle() tells the status line and the windows about it at once
    eventTimeoutMs = 0;
  }

  if ((event.what == evCommand) &&
      (event.message.command == cmQuit) &&
      (TopView() != this) &&
      (dynamic_cast<TMenuView*>(TopView()) == nullptr))
  {
    // Status line makes the command here and a dialog would ignore it: close the dialog, quit afterwards. An open menu
    // takes any command to close and passes it on by itself, endModal() does not end it and the command would go round
    TopView()->endModal(cmCancel);
    putEvent(event);
    clearEvent(event);
  }
}

void JediApplication::handleEvent(TEvent& event)
{
  JournalWindow* current;

  TApplication::handleEvent(event);

  if ((event.what == evBroadcast) &&
      (event.message.command == cmJournalOpenFilter))
  {
    // A window asks for another one with a filter of its making
    open(*static_cast<const JournalFilter*>(event.message.infoPtr));
    clearEvent(event);
    return;
  }

  if ((event.what == evBroadcast) &&
      (event.message.command == cmJournalOpenWatch))
  {
    // A watch of a plugin goes to its entries in a window of its own
    JournalWindowRequest* request = static_cast<JournalWindowRequest*>(event.message.infoPtr);

    request->view = open(*request->filter)->view;
    clearEvent(event);
    return;
  }

  if ((event.what            == evCommand) &&
      (event.message.command >= cmJournalMenu) &&
      (event.message.command <  cmJournalMenu + PLUGIN_MENU_LIMIT))
  {
    // An item of the Plugins menu runs in the window of the journal on top, the windows of watches and timelines left
    // aside, or with the filter of the start when there is none
    current = static_cast<JournalWindow*>(deskTop->firstThat([] (TView* view, void*) -> Boolean { return dynamic_cast<JournalWindow*>(view) != nullptr; }, nullptr));
    RunPluginMenu(event.message.command - cmJournalMenu, (current != nullptr) ? current->view : nullptr, filter);
    clearEvent(event);
    return;
  }

  if (event.what == evCommand)
  {
    // A timeline counts the entries of the focused window
    current = dynamic_cast<JournalWindow*>(deskTop->current);

    switch (event.message.command)
    {
      case cmJournalNew:       open(filter);       break;
      case cmJournalClone:     clone();            break;
      case cmJournalWindows:   chooseWindow();     break;
      case cmJournalShadows:   chooseShadow();     break;
      case cmJournalConsole:   ShowWatchLog(GetConsoleWatch()); break;
      case cmJournalOpen:      chooseOpen();       break;
      case cmJournalSave:      chooseSave();       break;
      case cmJournalHelp:      showHelp();         break;
      case cmJournalTimeline:  timeline(current);  break;
      case cmJournalWatches:   ShowWatchList(0);   break;
      case cmJournalAbout:     showAbout();        break;
      case cmJournalPlugins:
        // Each file that has failed, the rest of them work
        if (!problems.empty())
        {
          std::string text;

          for (const std::string& problem : problems)
          {
            text += (text.empty() ? "" : "\n\n") + problem;
            LogConsole("start", problem, true);
          }

          problems.clear();
          ShowActionText("Problems", text);
        }
        break;

      case cmJournalPluginEvents:
        DispatchPluginEvents();
        raise();
        break;

      case cmJournalReports:
        while (!reports.empty())
        {
          std::string report = reports.front();

          reports.erase(reports.begin());
          LogConsole("command", report, true);
          ShowActionText("Command", report);
        }
        break;
#ifdef USE_UPDATE
      case cmJournalUpdateAsk: askUpdate();        break;
      case cmJournalUpdate:    checkUpdate();      break;
      case cmJournalUpdated:   showUpdate();       break;
#endif
      default:                                     return;
    }

    clearEvent(event);
  }
}

void JediApplication::idle()
{
  int wait;
  JournalPoll poll;
  struct timespec now;
  uint64_t ticks;

  TApplication::idle();
  TurnJournalSources();
  clock->update();

  // Nothing else happens on its own, the wait for events lasts until the clock turns to the next second
  clock_gettime(CLOCK_REALTIME, &now);
  poll.timeout = 1000 - now.tv_nsec / 1000000;

  // Every window asks its own journal for appended entries, their changes end the wait as events do
  message(deskTop, evBroadcast, cmJournalPoll, &poll);

  if (held.buttons != 0)
  {
    // The held button repeats when the wait ends
    ticks        = THardwareInfo::getTickCountMs();
    poll.timeout = (repeat > ticks) ? std::min<int>(poll.timeout, repeat - ticks) : 0;
  }

  if (PollBackground(reports))
  {
    // Commands of actions go on in the background, their ends are looked for now and then
    poll.timeout = std::min(poll.timeout, 200);
  }

  if (!reports.empty())
  {
    // getEvent() tells them once no dialog is open
    poll.timeout = std::min(poll.timeout, 200);
  }

  if ((wait = PollPlugins(TopView() != this)) >= 0)
  {
    // Descriptors and timers of plugins
    poll.timeout = std::min(poll.timeout, wait);
  }

  if ((wait = PollService(TopView() != this)) >= 0)
  {
    // Calls of the bus: queries read on, changes of the screen wait while a dialog is open
    poll.timeout = std::min(poll.timeout, wait);
  }

#ifdef USE_UPDATE
  if (update.busy())
  {
    // The check goes on between the events, its result comes as a command so that the dialog is not opened from idle()
    poll.timeout = std::min(poll.timeout, 50);

    if (update.poll())
    {
      TEvent event;

      event.what            = evCommand;
      event.message.command = cmJournalUpdated;
      event.message.infoPtr = nullptr;
      putEvent(event);
    }
  }
#endif

  if (TakePluginWatchChanges())
  {
    // Watches have read, been told about or been looked at: their windows and the indicator once per round
    message(deskTop, evBroadcast, cmJournalWatchesChanged, nullptr);
    statusLine->drawView();

    // And Rex, when it is the terminal
    ReportWatches();
  }

  if (TakeServiceChange())
  {
    // A caller has changed the screen, or the user has acted since
    statusLine->drawView();
  }

  eventTimeoutMs = poll.timeout;

  if (focused != deskTop->current)
  {
    // Status line tells about the focused window
    focused = deskTop->current;
    statusLine->drawView();
  }
}

JournalWindow* JediApplication::open(const JournalFilter& filter)
{
  JournalWindow* window;

  number  = std::min<short>(number + 1, 10);
  window  = new JournalWindow(deskTop->getExtent(), (number < 10) ? number : wnNoNumber, filter, history, DEFAULT_CAPACITY);

  deskTop->insert(window);
  tile();
  return window;
}

void JediApplication::clone()
{
  TWindow* window;
  JournalWindow* journal;
  TimelineWindow* timeline;

  journal  = dynamic_cast<JournalWindow*>(deskTop->current);
  timeline = dynamic_cast<TimelineWindow*>(deskTop->current);

  if (timeline != nullptr)
  {
    // Timelines go without numbers
    window = new TimelineWindow(timeline->getBounds(), *timeline->view);
  }
  else if (journal != nullptr)
  {
    number = std::min<short>(number + 1, 10);
    window = new JournalWindow(journal->getBounds(), (number < 10) ? number : wnNoNumber, *journal->view);
  }
  else
  {
    // Nothing focused to copy
    return;
  }

  deskTop->insert(window);
  tile();
}

static void CollectTitle(TView* view, void* argument)
{
  TWindow* window;

  if ((window = dynamic_cast<TWindow*>(view)) != nullptr)
  {
    // The desktop walks from the front, the focused window comes first
    static_cast<std::vector<TWindow*>*>(argument)->push_back(window);
  }
}

void JediApplication::initScreen()
{
  // A new mode of the screen sets the shadows of Turbo Vision again
  TProgram::initScreen();
  ApplyJediShadow();
}

// Shadows of every window and dialog, a level shows on the screen as soon as it is chosen

class ShadowDialog : public TDialog
{
  public:

    ShadowDialog();

    void handleEvent(TEvent& event) override;

  private:

    TRadioButtons* levels;
    ushort shown;  // The level the screen has now
};

ShadowDialog::ShadowDialog() :
  TWindowInit(&TDialog::initFrame),
  TDialog(TRect(0, 0, 34, 11), "Shadows")
{
  options |= ofCentered;
  levels   = new TRadioButtons(TRect(3, 2, 31, 6),
    new TSItem("O~f~f, flat",
    new TSItem("~L~ight",
    new TSItem("~M~edium, of Turbo Vision",
    new TSItem("~D~ark", nullptr)))));
  shown    = GetJediShadow();

  insert(levels);
  insert(new TButton(TRect(5, 7, 15, 9), "~O~K", cmOK, bfDefault));
  insert(new TButton(TRect(18, 7, 30, 9), "Cancel", cmCancel, bfNormal));
  selectNext(False);
}

void ShadowDialog::handleEvent(TEvent& event)
{
  ushort level;

  TDialog::handleEvent(event);
  levels->getData(&level);

  if (level != shown)
  {
    // A preview: kept by OK only
    shown = level;
    SetJediShadow(level, false);
  }
}

void JediApplication::chooseShadow()
{
  ushort level;
  int before;

  before = GetJediShadow();
  level  = before;

  // Cancel takes the level before back
  if (executeDialog(new ShadowDialog(), &level) == cmOK) SetJediShadow(level);
  else                                                SetJediShadow(before, false);
}

void JediApplication::chooseWindow()
{
  TWindow* window;
  WindowsDialog* dialog;
  std::vector<TWindow*> windows;

  deskTop->forEach(CollectTitle, &windows);

  dialog = new WindowsDialog(windows);

  if ((deskTop->execView(dialog) != cmCancel) &&
      ((window = dialog->selection()) != nullptr))
  {
    // Comes to the front along with the focus
    window->select();
  }

  TObject::destroy(dialog);
}

void JediApplication::raise()
{
  int number;
  ssize_t length;

  if ((number = TakePluginWatchRaise()) != 0)
  {
    // A line important to its plugin: the list of watches in front on its watch, with a bell straight to the terminal
    ShowWatchList(number);
    length = ::write(STDOUT_FILENO, "\a", 1);
    (void)length;
  }
}

void JediApplication::timeline(JournalWindow* current)
{
  TimelineWindow* window;

  if (current == nullptr)
  {
    // Counts belong to the filter of a journal window
    return;
  }

  window = new TimelineWindow(deskTop->getExtent(), current->view->getFilter(), 0, false, false);

  deskTop->insert(window);
  tile();
}

static void CollectWindow(TView* view, void* argument)
{
  TRect bounds;
  JournalWindow* window;
  TimelineWindow* timeline;
  WatchLogWindow* lines;
  JournalWatch* watch;
  JournalLayout layout;

  window   = dynamic_cast<JournalWindow*>(view);
  timeline = dynamic_cast<TimelineWindow*>(view);
  lines    = dynamic_cast<WatchLogWindow*>(view);

  if ((dynamic_cast<WatchWindow*>(view) != nullptr) ||
      ((lines != nullptr) && ((watch = FindPluginWatch(lines->view->number)) != nullptr)))
  {
    // The list of watches, or the lines of a watch by its plugin and title: its number is not the same next time
    bounds           = view->getBounds();
    layout.bounds[0] = bounds.a.x;
    layout.bounds[1] = bounds.a.y;
    layout.bounds[2] = bounds.b.x;
    layout.bounds[3] = bounds.b.y;
    layout.timeline    = false;
    layout.step        = 0;
    layout.logarithmic = false;
    layout.braille     = false;
    layout.watches   = (lines != nullptr) ? LAYOUT_WATCH_LINES : LAYOUT_WATCH_LIST;
    layout.plugin    = (lines != nullptr) ? watch->plugin : "";
    layout.title     = (lines != nullptr) ? watch->title : "";
    layout.index     = (lines != nullptr) ? IndexPluginWatch(watch) : 0;
    layout.key       = (lines != nullptr) ? watch->key : "";

    static_cast<std::vector<JournalLayout>*>(argument)->insert(static_cast<std::vector<JournalLayout>*>(argument)->begin(), layout);
    return;
  }

  if ((window != nullptr) ||
      (timeline != nullptr))
  {
    bounds             = view->getBounds();
    layout.bounds[0]   = bounds.a.x;
    layout.bounds[1]   = bounds.a.y;
    layout.bounds[2]   = bounds.b.x;
    layout.bounds[3]   = bounds.b.y;
    layout.filter      = (window != nullptr) ? window->view->getFilter() : timeline->view->getFilter();
    layout.timeline    = (timeline != nullptr);
    layout.step        = (timeline != nullptr) ? timeline->view->getStep() : 0;
    layout.logarithmic = (timeline != nullptr) && timeline->view->getLogarithmic();
    layout.braille     = (timeline != nullptr) && timeline->view->getBraille();
    layout.watches     = 0;
    layout.index       = 0;

    // The desktop walks from the front, the file keeps the order windows are opened in
    static_cast<std::vector<JournalLayout>*>(argument)->insert(static_cast<std::vector<JournalLayout>*>(argument)->begin(), layout);
  }
}

static void CollectView(TView* view, void* argument)
{
  JournalWindow* window;

  if ((window = dynamic_cast<JournalWindow*>(view)) != nullptr)
  {
    // In the order of the [journal] sections, which watches go by
    static_cast<std::vector<JournalView*>*>(argument)->insert(static_cast<std::vector<JournalView*>*>(argument)->begin(), window->view);
  }
}

static void CloseWindow(TView* view, void* argument)
{
  if ((dynamic_cast<JournalWindow*>(view) != nullptr) ||
      (dynamic_cast<TimelineWindow*>(view) != nullptr) ||
      (dynamic_cast<WatchWindow*>(view) != nullptr) ||
      (dynamic_cast<WatchLogWindow*>(view) != nullptr))
  {
    // Closed after the walk, the desktop must not change under it
    static_cast<std::vector<TView*>*>(argument)->push_back(view);
  }
}

bool JediApplication::load(const std::string& path, std::string& error)
{
  TRect bounds;
  TRect extent;
  bool fitting;
  TWindow* window;
  JournalWindow* journal;
  JournalWatch* watch;
  bool universal;
  std::vector<TView*> windows;
  std::vector<JournalView*> views;
  std::vector<std::string> watches;
  std::vector<JournalLayout> layout;

  if (!LoadJournalLayout(path, layout, watches, universal, error))
  {
    // Windows there are stay as they are
    return false;
  }

  deskTop->forEach(CloseWindow, &windows);

  for (TView* view : windows)
  {
    // The layout replaces the windows there are
    TObject::destroy(view);
  }

  // And the watches of plugins it has had, the global ones stay; the zone of their times is of the layout
  DropWorkspaceWatches();
  SetPluginUniversal(universal);

  extent  = deskTop->getExtent();
  fitting = true;
  number  = 0;

  for (const JournalLayout& item : layout)
  {
    bounds  = TRect(item.bounds[0], item.bounds[1], item.bounds[2], item.bounds[3]);
    fitting = fitting && (bounds.b.x > bounds.a.x) && (bounds.b.y > bounds.a.y) && extent.contains(bounds.a) && (bounds.b.x <= extent.b.x) && (bounds.b.y <= extent.b.y);

    if (item.watches != 0)
    {
      // After the watches are back, below
      continue;
    }

    if (item.timeline)
    {
      // Timelines go without numbers
      window = new TimelineWindow(fitting ? bounds : extent, item.filter, item.step, item.logarithmic, item.braille);
      deskTop->insert(window);
      continue;
    }

    number  = std::min<short>(number + 1, 10);
    journal = new JournalWindow(fitting ? bounds : extent, (number < 10) ? number : wnNoNumber, item.filter, history, DEFAULT_CAPACITY);

    deskTop->insert(journal);
    views.push_back(journal->view);
  }

  if (!fitting)
  {
    // Saved on a larger screen
    tile();
  }

  // Their plugins take the watches back, the problems are told once nothing modal is open
  RestorePluginWatches(watches, views, problems);

  for (const JournalLayout& item : layout)
  {
    // The windows of the watches over the journals, a window of the lines of a watch not there any more is left out
    bounds = TRect(item.bounds[0], item.bounds[1], item.bounds[2], item.bounds[3]);
    bounds = ((bounds.b.x > bounds.a.x) && (bounds.b.y > bounds.a.y) && extent.contains(bounds.a) && (bounds.b.x <= extent.b.x) && (bounds.b.y <= extent.b.y)) ? bounds : extent;

    if (item.watches == LAYOUT_WATCH_LIST)
    {
      PlaceWatchList(bounds);
    }

    // By its key when its plugin gives keys, by its title and its index among the ones of that title otherwise
    if ((item.watches == LAYOUT_WATCH_LINES) &&
        ((watch = item.key.empty() ? FindPluginWatch(item.plugin, item.title, item.index) : FindPluginWatch(item.plugin, item.key)) != nullptr))
    {
      PlaceWatchLog(watch->number, bounds);
    }
  }

  return true;
}

void JediApplication::tell(const std::vector<std::string>& problems)
{
  // getEvent() tells them once the windows are up and nothing modal is open, after the ones of the layout
  this->problems.insert(this->problems.begin(), problems.begin(), problems.end());
}

bool JediApplication::save(const std::string& path)
{
  std::vector<JournalView*> views;
  std::vector<JournalLayout> layout;

  deskTop->forEach(CollectWindow, &layout);
  deskTop->forEach(CollectView, &views);

  return SaveJournalLayout(path, layout, SavePluginWatches(views), GetPluginUniversal());
}

void JediApplication::recall(TFileDialog* dialog, bool named)
{
  char path[MAXPATH];
  const char* name;

  if (place.empty())
  {
    // Nothing opened or saved yet, the dialog stays in the working directory
    return;
  }

  // Files of the folder of the last layout, the dialog goes there for a wildcard with a path
  name = strrchr(place.c_str(), '/');
  snprintf(path, sizeof(path), "%.*s/*.jedi", (int)(name - place.c_str()), place.c_str());
  dialog->setData(path);

  if (named)
  {
    // Saved again to the same file unless another name is typed over it
    snprintf(dialog->fileName->data, MAXPATH, "%s", place.c_str());
    dialog->fileName->selectAll(True);
  }
}

void JediApplication::chooseOpen()
{
  char path[MAXPATH];
  std::string error;
  TFileDialog* dialog;

  dialog = new TFileDialog("*.jedi", "Open layout", "~N~ame", fdOpenButton, 1);
  recall(dialog, false);

  if (deskTop->execView(dialog) != cmCancel)
  {
    dialog->getFileName(path);

    if (!load(path, error))
    {
      messageBox(mfError | mfOKButton, "Cannot read a layout from %s, %s", path, error.c_str());
    }
    else
    {
      // The next dialog starts here
      place = path;
    }
  }

  TObject::destroy(dialog);
}

void JediApplication::chooseSave()
{
  char path[MAXPATH];
  const char* name;
  TFileDialog* dialog;

  dialog = new TFileDialog("*.jedi", "Save layout", "~N~ame", fdOKButton, 1);
  recall(dialog, true);

  if (deskTop->execView(dialog) != cmCancel)
  {
    dialog->getFileName(path);

    if (((name = strrchr(path, '/')) != nullptr) &&
        (strchr(name, '.') == nullptr))
    {
      // Layouts are told by their extension in the dialog
      strncat(path, ".jedi", sizeof(path) - strlen(path) - 1);
    }

    if (!save(path))
    {
      messageBox(mfError | mfOKButton, "Cannot write the layout to %s", path);
    }
    else
    {
      // The next dialog starts here
      place = path;
    }
  }

  TObject::destroy(dialog);
}

void JediApplication::showHelp()
{
  static const char* const keys[] =
  {
    "Windows",
    "  F2              New window with the filter of the command line, Shift-F2 copies one",
    "  Shift-F2        Clone of the focused window: its lines, filter, find, selection",
    "                  and place, or the counts, step, scale and cursor of a timeline;",
    "                  the journal goes on in both of them on their own",
    "  F6, Shift-F6    Next, previous window",
    "  Alt-0           List of the windows to go to, the filter narrows it down,",
    "                  the window used before is under the cursor",
    "  F12             Watches of plugins: Enter shows the lines of one, Delete or",
    "                  Backspace removes it, U turns their times to UTC and back;",
    "                  Watch 1/3 * in the status line tells about new lines",
    "  Alt-P           Plugins menu: what the plugins do without an entry, such as a search;",
    "                  then Watches, and Console: print() and log() of plugins, their errors,",
    "                  the problems of the start and calls of D-Bus, a watch of F12 that stays",
    "  F5, Ctrl-F5     Zoom, size or move the window",
    "  F9              Tile the windows",
    "  Alt-F3          Close the window",
    "  Window menu     Shadows of every window and dialog: off, light, medium or dark",
    "  Ctrl-O, Ctrl-S  Open, save the layout of all windows",
    "",
    "Filter of the window",
    "  F4              Filter: the simple one, a value of each field of Source, a text and",
    "                  the levels, Down or the arrow lists the values; Advanced... the rules",
    "                  of a field or a text with not before the value, Add puts one into",
    "                  the rules, Space or a double click on one puts it back to be changed,",
    "                  Delete takes it out; an entry has to pass all of them; * is any",
    "                  value, with not no such field. The levels and the times are there",
    "                  too. A filter of more opens in the rules at once. F3 opens either",
    "                  on the levels",
    "  F7              Source: the journals of this machine, of every machine or of a directory",
    "  Ctrl-T          Time range, in local time or with UTC checked in UTC: checking it",
    "                  turns the times over to the same moments, a day to its midnight;",
    "                  it starts in the zone of the range, or as the window shows times",
    "",
    "Lines",
    "  Ctrl-K          Columns, UTC and milliseconds",
    "  Ctrl-W          Wrap long messages",
    "  Ctrl-R          Newest entries on top or at the bottom, the lines of a message",
    "                  stay under it; also a click on \xe2\x96\xb2 or \xe2\x96\xbc at the end of the title",
    "  Ctrl-D          Marked only: the marked lines alone, the ones between them hidden;",
    "                  again, all of them; also a click on \xe2\x97\x87 or \xe2\x97\x86 in the title",
    "  Ctrl-L          Highlight rules: built-in, off or a rule file of grc",
    "  Space           Pause or follow the tail, also a click on \xe2\x96\xba or \xe2\x80\x96 in the title",
    "  Up, Down, PgUp, Move the cursor, it starts on the newest line of the screen;",
    "  PgDn, Home, End on the newest line the window follows the tail, anywhere else",
    "                  it pauses. Past the oldest line the older entries come in",
    "  Shift+arrows    Select lines from the cursor, also with the mouse",
    "  M, Insert       Begin marking from the cursor, the keys mark the lines they pass;",
    "                  M again ends it and they stay marked, so lines apart are marked",
    "                  one stroke after another. Begun on a marked line it takes the marks",
    "                  off instead. Shift is not needed, some terminals keep it for themselves",
    "  Click           Put the cursor on a line, the marks stay; in a stroke of M the click",
    "                  goes on with it as the keys do. Ctrl+click marks a line or takes",
    "                  its mark off, Shift+click and dragging select",
    "  Esc             Drop the selection and the marks, the cursor stays",
    "  Enter           All fields of the entry under the cursor, also double click;",
    "                  Show, Enter on a field there, narrows the window to the field,",
    "                  Hide leaves its value out; F4 shows the rules and takes one out",
    "  Alt-F10, A      Actions of the plugins for the entry under the cursor, also F11, Shift-F10",
    "                  and a right click on a line; see PLUGINS.md",
    "  Ctrl-F          Find and highlight, Ctrl-N and Ctrl-P go to the next and previous one,",
    "                  the search goes on into the older entries past the oldest line",
    "  Ctrl-G          Go to a time, the one of the line in the zone the window shows",
    "  Alt-G           Every other window goes to the time of the selected line",
    "  Ctrl-Z          Undo navigation: back along the moves of the window, every move",
    "                  of the cursor by the keys or the mouse, Ctrl-G, Alt-G and a find,",
    "                  the last 64 of them; a change of the filter, the journals or the",
    "                  range is one too, back to the filter before and the entry there;",
    "                  marks and lines are not undone. Also Alt-Left and Alt-Backspace",
    "  Ctrl-Y          Redo navigation: forward again where Ctrl-Z has come from, also",
    "                  Alt-Right; a new move after Ctrl-Z drops the way ahead",
    "  Alt-T           Timeline: entries of the filter of the window by intervals of time,",
    "                  errors, warnings and the rest stacked in a column per interval",
    "  Ctrl-Ins        Copy the selected lines or the line under the cursor",
    "  Ctrl-E          Export the selected lines or all of them to a file",
    "  F8              Clear the window",
    "",
    "  Alt-X           Exit, the layout is kept for the next start",
    "",
    "Timeline",
    "  Left, Right     Interval under the cursor, also with the mouse, PgUp, PgDn, Home, End",
    "  Shift-arrows    Select intervals, also Shift-PgUp and the like, dragging or",
    "                  Shift+click; Esc drops the selection",
    "  Enter           Every journal window goes to the first entry of the interval,",
    "                  also double click outside the selection",
    "  Z               Zoom into the selection, also double click in it; a selection",
    "                  up to the newest interval keeps following",
    "  Ctrl-T          Time range of the timeline, the one of the selection to correct",
    "  Ctrl-Z, Ctrl-Y  Back and forward along the ranges and the steps, the cursor goes",
    "                  back to its time; Ctrl-Z also by a right click",
    "  +, -            Finer or coarser intervals; hours above one and days go by the",
    "                  wall clock, a day the clocks change has 23 or 25 hours",
    "  L               Linear or logarithmic scale",
    "  B               Bars of blocks, or of Braille dots with two intervals a cell",
    "  U               Hours and days of UTC or of the local zone; a timeline starts",
    "                  in the one its window shows times in"
  };

  TRect bounds;
  PageDialog* dialog;

  bounds = deskTop->getExtent();
  bounds.grow(-2, -1);
  dialog = new PageDialog(bounds, "Keys", std::vector<std::string>(std::begin(keys), std::end(keys)));

  deskTop->execView(dialog);
  TObject::destroy(dialog);
}

void JediApplication::showAbout()
{
  TRect bounds;
  std::string link;
  std::string text;

  // The repository the build comes from, a build without one leaves the line out
  link = REPOSITORY;
  text = "\003TurboJedi " VERSION "\n\003Turbo Journald Interface\n\003Artem Prilutskiy, 2026";
  text = link.empty() ? text : (text + "\n\n\003" + link);

  // Wider than a message box usually is, the address fits on its line, an empty row stays above the button
  bounds = TRect(0, 0, std::max<int>(44, link.size() + 8), link.empty() ? 9 : 11);
  bounds.move((deskTop->size.x - bounds.b.x) / 2, (deskTop->size.y - bounds.b.y) / 2);

  messageBoxRect(bounds, text, mfInformation | mfOKButton);
}

#ifdef USE_UPDATE

void JediApplication::askUpdate()
{
  TRect bounds;
  ushort answer;

  // Rows of the text and an empty one above the buttons
  bounds = TRect(0, 0, 54, 12);
  bounds.move((deskTop->size.x - bounds.b.x) / 2, (deskTop->size.y - bounds.b.y) / 2);
  answer = messageBoxRect(bounds,
    "Check for updates on start, once a day?\n\n"
    "TurboJedi asks GitHub for the latest release and tells about a newer one, nothing is installed.\n\n"
    "Help \xe2\x86\x92 Check for updates changes it later.",
    mfConfirmation | mfYesButton | mfNoButton);

  // Asked once: a refusal is kept as well, Esc counts as one; the check begins at once when chosen
  update.startup = (answer == cmYes);
  update.save();
  automatic = update.due() && update.start();
}

void JediApplication::checkUpdate()
{
  if ((!update.busy()) &&
      (!update.start()))
  {
    messageBox("Cannot check for updates: libcurl cannot be set up", mfError | mfOKButton);
    return;
  }

  // A check of the start running already tells how it went as this one would
  automatic = false;
}

void JediApplication::showUpdate()
{
  bool newer;
  bool moved;
  std::string key;
  std::string system;
  UpdateDialog* dialog;
  std::vector<std::string> lines;

  // A package knows the distribution it is built for, after an upgrade of the distribution its package for the new one is due
  system = JediUpdate::system();
  newer  = update.error.empty() && (JediUpdate::compare(VERSION, update.tag) < 0);
  moved  = update.error.empty() && (BUILT_FOR[0] != '\0') && (!system.empty()) && (system != BUILT_FOR);
  key    = update.tag + " " + system;

  if ((automatic) &&
      (((!newer) && (!moved)) || (key == update.shown)))
  {
    // A check on start keeps quiet about a failure, the latest release and what it has told about already
    automatic = false;
    update.save();
    return;
  }

  if (!update.error.empty())
  {
    // No way out to the network is usual for a server
    update.save();
    messageBox(mfError | mfOKButton, "Cannot check for updates: %s", update.error.c_str());
    return;
  }

  if (newer || moved)
  {
    if (newer) lines.push_back("TurboJedi " + update.tag + " is out, this build is " VERSION);
    if (moved) lines.push_back("The package is built for " BUILT_FOR ", the system is " + system + " now");

    lines.push_back("");
    lines.push_back("The release and its packages:");
    lines.push_back("  " JEDI_UPDATE_REPOSITORY "/releases/tag/" + update.tag);
    lines.push_back("");
    lines.push_back("Debian, Ubuntu, Fedora, RHEL, Amazon Linux, openSUSE and Arch update with the install script:");
    lines.push_back("  " JEDI_UPDATE_COMMAND);

    dialog = new UpdateDialog(lines, JEDI_UPDATE_REPOSITORY "/releases/tag/" + update.tag, JEDI_UPDATE_COMMAND, update.startup, deskTop->size.x);
  }
  else
  {
    // A build after the latest release counts as that release
    lines.push_back("TurboJedi " VERSION " is up to date,");
    lines.push_back("the latest release is " + update.tag);

    dialog = new UpdateDialog(lines, std::string(), std::string(), update.startup, deskTop->size.x);
  }

  deskTop->execView(dialog);

  // What has been seen once is not told about again on start, a manual check tells every time
  update.startup = dialog->startup();
  update.shown   = (newer || moved) ? key : update.shown;
  automatic      = false;
  update.save();

  TObject::destroy(dialog);
}

#endif
