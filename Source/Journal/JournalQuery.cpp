// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

#define Uses_TProgram
#define Uses_TDeskTop
#define Uses_TDialog
#define Uses_TButton
#define Uses_TStaticText
#define Uses_TDrawBuffer
#define Uses_TEvent
#include <tvision/tv.h>

#include "JournalQuery.h"
#include "JournalSource.h"
#include "Commands.h"
#include "JediTerminal.h"

#include <time.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#define STEP_QUIET    250  // Milliseconds a long work may take before its dialog is shown
#define STEP_TIME     20   // Milliseconds of it between the events
#define STEP_PROGRESS 1000 // Milliseconds between the repeats of the progress bar, Ghostty drops one not repeated for 15 s
#define QUERY_BATCH   256  // Entries read between two looks at the clock

#define cmStepsDone   1310
#define cmStepsTime   1311

int64_t GetQueryMilliseconds()
{
  struct timespec now;

  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec * 1000LL + now.tv_nsec / 1000000;
}

size_t GetRecordSize(const JournalRecord& record)
{
  size_t size;

  size = 0;

  for (const std::pair<std::string, std::string>& field : record)
  {
    // The type and the paddings of D-Bus included
    size += field.first.size() + field.second.size() + 32;
  }

  return size;
}

// JournalQuery

JournalQuery::JournalQuery()
{
  journal = nullptr;
  stopped = nullptr;
  scanned = 0;
  room    = SIZE_MAX;
  over    = true;
  held    = false;
}

JournalQuery::~JournalQuery()
{
  if (journal != nullptr)
  {
    sd_journal_close(journal);
  }
}

bool JournalQuery::start(const JournalFilter& filter, const std::string& cursor, bool older, size_t limit, size_t scan, std::string& error)
{
  int result;

  this->older = older;
  this->limit = limit;
  this->scan  = scan;
  since       = 0;
  until       = 0;

  if ((!filter.since.empty() && !ParseJournalTime(filter.since, &since)) ||
      (!filter.until.empty() && !ParseJournalTime(filter.until, &until)) ||
      (!chain.set(filter)))
  {
    error = "the time or a text of the filter is wrong";
    return false;
  }

  // What is there now, FIELD=* by the indexes of the journal as the history of a window
  if ((result = OpenJournalHistory(&journal, filter)) < 0)
  {
    error = strerror(-result);
    journal = nullptr;
    return false;
  }

  if (!cursor.empty())
  {
    // The entry of the cursor itself is a bound, not a result: the first step lands on it, or on the nearest one when it
    // is gone, which is a result then
    if ((sd_journal_seek_cursor(journal, cursor.c_str()) < 0) ||
        ((older ? sd_journal_previous(journal) : sd_journal_next(journal)) <= 0))
    {
      over = false;
      stop(nullptr);
      return true;
    }

    held = (sd_journal_test_cursor(journal, cursor.c_str()) <= 0);
  }
  else if (older)
  {
    // The newest of the range first
    (until != 0) ? sd_journal_seek_realtime_usec(journal, until) : sd_journal_seek_tail(journal);
  }
  else
  {
    (since != 0) ? sd_journal_seek_realtime_usec(journal, since) : sd_journal_seek_head(journal);
  }

  over = false;
  return true;
}

void JournalQuery::stop(const char* reason)
{
  if (!over)
  {
    stopped = reason;
    over    = true;
  }
}

bool JournalQuery::step(int64_t deadline)
{
  int count;
  int result;
  size_t size;
  uint64_t stamp;

  while (!over)
  {
    if (GetQueryMilliseconds() >= deadline)
    {
      // The caller tells whether it goes on
      return false;
    }

    for (count = 0; (count < QUERY_BATCH) && (!over); count ++)
    {
      if (held)
      {
        // Landed on by the start, not looked at yet
        held = false;
      }
      else if ((result = (older ? sd_journal_previous(journal) : sd_journal_next(journal))) <= 0)
      {
        // The end of the journal, or one that cannot be read on
        stop(nullptr);
        break;
      }

      if (sd_journal_get_realtime_usec(journal, &stamp) >= 0)
      {
        if (older ? ((since != 0) && (stamp < since)) : ((until != 0) && (stamp > until)))
        {
          // Past the range
          stop(nullptr);
          break;
        }

        if (older ? ((until != 0) && (stamp > until)) : ((since != 0) && (stamp < since)))
        {
          // Not in the range yet
          continue;
        }
      }

      if (scanned >= scan)
      {
        stop("scan");
        break;
      }

      scanned ++;

      if (!chain.pass(journal))
      {
        continue;
      }

      records.push_back(CollectJournalFields(journal));
      size = GetRecordSize(records.back());

      if ((size > room) &&
          (records.size() > 1))
      {
        // The next query begins with it, a single one goes in whatever its size is
        records.pop_back();
        stop("limit");
        break;
      }

      room -= std::min(room, size);

      if ((records.size() >= limit) ||
          (room == 0))
      {
        stop("limit");
      }
    }
  }

  return true;
}

// StepClock

// A spinner and the seconds a long work has taken so far, so that the wait is seen to go on
class StepClock : public TView
{
  public:

    StepClock(const TRect& bounds);

    void draw() override;
    void tick();

  private:

    int64_t start;
    int64_t shown;  // The frame of the spinner drawn last, an eighth of a second each
};

// ASCII, which every font has; Braille or other dots are not in all of them
static const char* const spinner[] = { "|", "/", "-", "\\" };

StepClock::StepClock(const TRect& bounds) :
  TView(bounds),
  start(GetQueryMilliseconds() - STEP_QUIET),
  shown(-1)
{
}

void StepClock::draw()
{
  TDrawBuffer buffer;
  char text[32];
  int64_t elapsed;

  elapsed = GetQueryMilliseconds() - start;
  snprintf(text, sizeof(text), "%s %lld s", spinner[(elapsed / 125) % 4], (long long)(elapsed / 1000));
  buffer.moveChar(0, ' ', getColor(1), size.x);
  buffer.moveStr(0, text, getColor(1));
  writeLine(0, 0, size.x, 1, buffer);
}

void StepClock::tick()
{
  int64_t frame;

  if ((frame = (GetQueryMilliseconds() - start) / 125) != shown)
  {
    shown = frame;
    drawView();
  }
}

// The progress bar of the terminal, one without an end while the dialog is up: seen from another tab or window
static void ShowProgress(bool shown)
{
  if (GetTerminalFeatures() & TERMINAL_PROGRESS)
  {
    PassTerminal(shown ? "\x1b]9;4;3;0\x1b\\" : "\x1b]9;4;0;0\x1b\\");
  }
}

// StepDialog

class StepDialog : public TDialog
{
  public:

    StepDialog(const char* text, const std::function<bool(int64_t)>& step, int64_t deadline, const char* title);

    void handleEvent(TEvent& event) override;

  private:

    const std::function<bool(int64_t)>& step;
    int64_t deadline;
    int64_t progress;  // When the progress bar was shown last
    StepClock* clock;
};

StepDialog::StepDialog(const char* text, const std::function<bool(int64_t)>& step, int64_t deadline, const char* title) :
  TWindowInit(&TDialog::initFrame),
  TDialog(TRect(0, 0, 50, 9), title),
  step(step)
{
  this->deadline = deadline;
  this->progress = GetQueryMilliseconds();

  options |= ofCentered;
  insert(new TStaticText(TRect(2, 2, 48, 3), text));
  insert(clock = new StepClock(TRect(2, 3, 48, 4)));
  insert(new TButton(TRect(19, 6, 31, 8), "Cancel", cmCancel, bfDefault));
}

void StepDialog::handleEvent(TEvent& event)
{
  JournalPoll* poll;

  if ((event.what == evBroadcast) &&
      (event.message.command == cmJournalPoll))
  {
    // Between the events, the windows go on
    poll          = static_cast<JournalPoll*>(event.message.infoPtr);
    poll->timeout = 0;
    clock->tick();

    if (GetQueryMilliseconds() - progress >= STEP_PROGRESS)
    {
      progress = GetQueryMilliseconds();
      ShowProgress(true);
    }

    if (step(std::min(GetQueryMilliseconds() + STEP_TIME, (deadline > 0) ? deadline : INT64_MAX)))
    {
      endModal(cmStepsDone);
    }
    else if ((deadline > 0) &&
             (GetQueryMilliseconds() >= deadline))
    {
      endModal(cmStepsTime);
    }

    return;
  }

  TDialog::handleEvent(event);
}

int RunSteps(const char* text, const std::function<bool(int64_t)>& step, int timeout, const char* title)
{
  int result;
  int64_t deadline;
  StepDialog* dialog;

  deadline = (timeout > 0) ? (GetQueryMilliseconds() + timeout * 1000LL) : 0;

  if (step(GetQueryMilliseconds() + STEP_QUIET))
  {
    // A short one ends before anything is shown
    return STEPS_DONE;
  }

  ShowProgress(true);

  dialog = new StepDialog(text, step, deadline, title);
  result = TProgram::deskTop->execView(dialog);
  TObject::destroy(dialog);

  ShowProgress(false);

  return (result == cmStepsDone) ? STEPS_DONE : (result == cmStepsTime) ? STEPS_TIME : STEPS_CANCEL;
}

void RunJournalQuery(JournalQuery& query, int timeout)
{
  switch (RunSteps("Reading the journal for a plugin", [&query] (int64_t deadline) { return query.step(deadline); }, timeout))
  {
    case STEPS_TIME:   query.stop("time");   break;
    case STEPS_CANCEL: query.stop("cancel"); break;
  }
}
