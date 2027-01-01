#ifndef JOURNALQUERY_H
#define JOURNALQUERY_H

// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

#include <stdint.h>

#include <vector>
#include <functional>
#include <string>

#include "JournalTools.h"
#include "JournalMatcher.h"
#include "JournalChain.h"

typedef std::vector<std::pair<std::string, std::string>> JournalRecord;

// Entries of a filter read for a plugin, the way a window reads them: the journal applies the matches, the chain of the
// rest is applied here, the times bound the range. Bounded by the entries kept and the entries looked at,
// read in steps so that the screen goes on meanwhile

class JournalQuery
{
  public:

    JournalQuery();
    ~JournalQuery();

    // From the entry of a cursor, which is left out, or from the end the direction starts at: the newest one going older,
    // the oldest one going newer; false and the reason when the journal cannot be read
    bool start(const JournalFilter& filter, const std::string& cursor, bool older, size_t limit, size_t scan, std::string& error);

    // Reads up to the deadline in milliseconds of CLOCK_MONOTONIC, true once over
    bool step(int64_t deadline);
    void stop(const char* reason);

    std::vector<JournalRecord> records;
    const char* stopped;  // Why it has ended before the journal or the range: limit, scan, time, cancel; nullptr when it has not
    size_t scanned;       // Entries of the matches looked at
    size_t room;          // Bytes of the entries kept at most, whatever the limit of their count; the first one goes in any case
    bool over;

  private:

    sd_journal* journal;
    JournalChain chain;
    bool older;
    bool held;            // The journal is on an entry not looked at yet
    size_t limit;
    size_t scan;
    uint64_t since;       // Microseconds, zero for an open end
    uint64_t until;
};

int64_t GetQueryMilliseconds();

// Bytes of an entry, near enough to bound an answer
size_t GetRecordSize(const JournalRecord& record);

#define STEPS_DONE    0
#define STEPS_TIME    1
#define STEPS_CANCEL  2

// A long work for a plugin by steps: each runs up to the deadline in milliseconds of CLOCK_MONOTONIC and tells whether the
// work is over. Without a word for a moment, then with a dialog of the title, the text, the seconds so far and Cancel while
// the windows go on, until the timeout in seconds, zero for none
int RunSteps(const char* text, const std::function<bool(int64_t)>& step, int timeout, const char* title = "Reading");

// A query read through for an action that way. A handler making the menu calls step() with the deadline of the menu instead
void RunJournalQuery(JournalQuery& query, int timeout);

#endif
