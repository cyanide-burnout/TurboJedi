#ifndef JEDIAPPLICATION_H
#define JEDIAPPLICATION_H

// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

#define Uses_TApplication
#define Uses_TMenuBar
#define Uses_TStatusLine
#define Uses_TFileDialog
#include <tvision/tv.h>

#include <stdint.h>

#include <string>

#include "JediClock.h"
#include "JournalTools.h"
#include "JournalWindow.h"

class JediApplication : public TApplication
{
  public:

    JediApplication(const JournalFilter& filter, int history, const std::string& layout);

    void getEvent(TEvent& event) override;
    void handleEvent(TEvent& event) override;
    void idle() override;
    void initScreen() override;

    bool save(const std::string& path);

    void tell(const std::vector<std::string>& problems);  // Of the plugins at start

  private:

    JournalFilter filter;
    int history;

    JediClock* clock;
    TView* focused;
    short number;
    MouseEventType held;  // The mouse with a button held, buttons are zero when none is
    uint64_t repeat;      // Milliseconds of Turbo Vision when the held button repeats
    std::string place;    // Path of the layout opened or saved the last time, empty before
    std::vector<std::string> problems;  // Of the plugins at start
    std::vector<std::string> reports;   // Of the commands in the background that have ended badly

    JournalWindow* open(const JournalFilter& filter);
    void clone();
    void chooseWindow();
    void chooseShadow();
    bool load(const std::string& path, std::string& error);
    void recall(TFileDialog* dialog, bool named);
    void chooseOpen();
    void chooseSave();
    void showHelp();
    void showAbout();
    void timeline(JournalWindow* current);
    void raise();  // The list of watches for a line that has asked for it

    static TStatusLine* initStatusLine(TRect bounds);
    static TMenuBar* initMenuBar(TRect bounds);
};

#endif
