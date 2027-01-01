#ifndef PAGEDIALOG_H
#define PAGEDIALOG_H

// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

#define Uses_TDialog
#define Uses_TButton
#include <tvision/tv.h>

#include <vector>
#include <string>

#include "PageView.h"

// Read-only text in a dialog almost as large as the desktop, Copy puts all of it to the clipboard,
// choosing adds a cursor, Show and Hide end the dialog with cmPageShow and cmPageHide, off on a line that may not be chosen

class PageDialog : public TDialog
{
  public:

    PageDialog(const TRect& bounds, const char* title, const std::vector<std::string>& lines, bool choosing = false, const std::vector<bool>& choosable = { });

    void handleEvent(TEvent& event) override;
    int chosen();  // Index of the given line under the cursor, -1 without choosing

  private:

    PageView* page;
    TButton* show;
    TButton* hide;

    void copy();
    void follow();
};

#endif
