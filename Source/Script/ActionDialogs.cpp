// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

#define Uses_TProgram
#define Uses_TDeskTop
#define Uses_TDialog
#define Uses_TButton
#define Uses_TStaticText
#define Uses_TInputLine
#define Uses_TLabel
#define Uses_TListViewer
#define Uses_TScrollBar
#define Uses_TEvent
#define Uses_TKeys
#define Uses_TMenu
#define Uses_TMenuItem
#define Uses_TMenuPopup
#define Uses_TDrawBuffer
#include <tvision/tv.h>

#include "ActionDialogs.h"
#include "PageDialog.h"
#include "PageView.h"
#include "Commands.h"
#include "JediClipboard.h"

#include <string.h>

#include <algorithm>
#include <numeric>

#define INPUT_LENGTH   4096  // Bytes of a line to edit
#define cmActionPopup  1400  // The first item of a menu of popup(), one per item
#define cmActionButton 1500  // The first button of a message with buttons of its own, one per button

// Helpers

static std::vector<std::string> Split(const std::string& text)
{
  size_t start;
  size_t end;
  std::vector<std::string> lines;

  for (start = 0; start <= text.size(); start = end + 1)
  {
    end = std::min(text.find('\n', start), text.size());
    lines.push_back(text.substr(start, end - start));
  }

  return lines;
}

// Rows the text takes in a static text of the width, its words wrap there
static int CountRows(const std::vector<std::string>& lines, int width)
{
  int rows;

  rows = 0;

  for (const std::string& line : lines)
  {
    // Words may leave a row a little short, one more is spare
    rows += std::max(1, (strwidth(line) + width - 1) / width) + ((strwidth(line) > width) ? 1 : 0);
  }

  return rows;
}

// The words of the lines in rows of the width at most, a word wider than it on a row of its own; the spaces a line
// starts with stay
static std::vector<std::string> Wrap(const std::vector<std::string>& lines, int width)
{
  size_t start;
  size_t end;
  bool fresh;
  std::string row;
  std::string word;
  std::string next;
  std::vector<std::string> rows;

  for (const std::string& line : lines)
  {
    row   = std::string();
    fresh = true;

    for (start = 0; start < line.size(); start = end + 1)
    {
      end  = std::min(line.find(' ', start), line.size());
      word = line.substr(start, end - start);
      next = fresh ? word : row + " " + word;

      if ((!fresh) &&
          (!row.empty()) &&
          (!word.empty()) &&
          (strwidth(next) > width))
      {
        rows.push_back(row);
        next = word;
      }

      row   = next;
      fresh = false;
    }

    rows.push_back(row);
  }

  return rows;
}

static TRect Measure(const std::vector<std::string>& lines, int least, int rows)
{
  int width;
  int height;
  TRect desktop;

  desktop = TProgram::deskTop->getExtent();
  width   = least;

  for (const std::string& line : lines)
  {
    width = std::max(width, strwidth(line) + 4);
  }

  width  = std::min(width, desktop.b.x - 4);
  height = std::min(CountRows(lines, width - 4) + rows, desktop.b.y - 2);

  return TRect(0, 0, width, height);
}

// Text with buttons under it, the result is the command of the button
static ushort Ask(const char* title, const std::string& text, bool question)
{
  ushort result;
  TRect bounds;
  TDialog* dialog;
  TButton* button;
  std::vector<std::string> lines;

  lines  = Split(text);
  bounds = Measure(lines, 40, 7);
  dialog = new TDialog(bounds, title);

  dialog->options |= ofCentered;
  dialog->insert(new TStaticText(TRect(2, 2, bounds.b.x - 2, bounds.b.y - 4), text));

  if (question)
  {
    dialog->insert(new TButton(TRect(bounds.b.x / 2 - 12, bounds.b.y - 3, bounds.b.x / 2 - 2, bounds.b.y - 1), "~Y~es", cmYes, bfNormal));
    dialog->insert(button = new TButton(TRect(bounds.b.x / 2 + 2, bounds.b.y - 3, bounds.b.x / 2 + 12, bounds.b.y - 1), "~N~o", cmNo, bfDefault));
  }
  else
  {
    dialog->insert(button = new TButton(TRect(bounds.b.x / 2 - 5, bounds.b.y - 3, bounds.b.x / 2 + 5, bounds.b.y - 1), "O~K~", cmOK, bfDefault));
  }

  button->select();
  result = TProgram::deskTop->execView(dialog);
  TObject::destroy(dialog);

  return result;
}

// ChoiceList

// Items to choose one of, or with marks to tick several: Space or a double click ticks the one under the cursor then
// instead of choosing it, Enter is OK of the dialog
class ChoiceList : public TListViewer
{
  public:

    ChoiceList(const TRect& bounds, TScrollBar* vertical, const std::vector<std::string>& items, std::vector<bool>* marks = nullptr);

    void getText(char* destination, short item, short length) override;
    void selectItem(short item) override;

  private:

    const std::vector<std::string>& items;
    std::vector<bool>* marks;
};

ChoiceList::ChoiceList(const TRect& bounds, TScrollBar* vertical, const std::vector<std::string>& items, std::vector<bool>* marks) :
  TListViewer(bounds, 1, nullptr, vertical),
  items(items),
  marks(marks)
{
  setRange(items.size());
}

void ChoiceList::getText(char* destination, short item, short length)
{
  std::string text;

  if ((item >= 0) &&
      ((size_t)item < items.size()))
  {
    text = (marks != nullptr) ? (((*marks)[item] ? "[X] " : "[ ] ") + items[item]) : items[item];
    strnzcpy(destination, text.c_str(), length);
    return;
  }

  *destination = '\0';
}

void ChoiceList::selectItem(short item)
{
  if (marks == nullptr)
  {
    TListViewer::selectItem(item);
    return;
  }

  if ((item >= 0) &&
      ((size_t)item < marks->size()))
  {
    (*marks)[item] = !(*marks)[item];
    drawView();
  }
}

// ChoiceDialog

class ChoiceDialog : public TDialog
{
  public:

    ChoiceDialog(const TRect& bounds, const char* title);

    void handleEvent(TEvent& event) override;
};

ChoiceDialog::ChoiceDialog(const TRect& bounds, const char* title) :
  TWindowInit(&TDialog::initFrame),
  TDialog(bounds, title)
{
}

void ChoiceDialog::handleEvent(TEvent& event)
{
  TDialog::handleEvent(event);

  if ((event.what == evBroadcast) &&
      (event.message.command == cmListItemSelected))
  {
    // Enter or a double click on an item
    endModal(cmOK);
    clearEvent(event);
  }
}

// AnswerPage

// The text of an answer: the cursor stays in the line of the question, the bar of a long text shows where it is all the
// same, which a scroller of Turbo Vision hides without the focus
class AnswerPage : public PageView
{
  public:

    AnswerPage(const TRect& bounds, TScrollBar* vertical, const std::vector<std::string>& lines);

    void setState(ushort state, Boolean enable) override;

  private:

    TScrollBar* bar;
};

AnswerPage::AnswerPage(const TRect& bounds, TScrollBar* vertical, const std::vector<std::string>& lines) :
  PageView(bounds, nullptr, vertical, lines, false),
  bar(vertical)
{
}

void AnswerPage::setState(ushort state, Boolean enable)
{
  PageView::setState(state, enable);

  if ((bar != nullptr) &&
      (state & (sfActive | sfSelected)))
  {
    // Only for a text longer than the room it has
    if (limit.y > size.y) bar->show();
    else                  bar->hide();
  }
}

// AnswerDialog

// The text, a line for a question and Ask, Copy, Close: the keys that scroll the text do it while the line has the focus,
// Copy puts the whole text to the clipboard as it has come, not as it is wrapped
class AnswerDialog : public TDialog
{
  public:

    AnswerDialog(const TRect& bounds, const char* title, const std::string& text);

    void handleEvent(TEvent& event) override;

    TScrollBar* bar;
    TView* list;

  private:

    std::string text;
};

AnswerDialog::AnswerDialog(const TRect& bounds, const char* title, const std::string& text) :
  TWindowInit(&TDialog::initFrame),
  TDialog(bounds, title),
  bar(nullptr),
  list(nullptr),
  text(text)
{
}

void AnswerDialog::handleEvent(TEvent& event)
{
  int step;

  if ((event.what == evCommand) &&
      (event.message.command == cmPageCopy))
  {
    // A command of the user or the clipboard of Turbo Vision, either may block for a while
    CopyClipboardText(text);
    clearEvent(event);
    return;
  }

  if (((event.what == evBroadcast) &&
       (event.message.command == cmListItemSelected) &&
       (list != nullptr) &&
       (event.message.infoPtr == list)) ||
      ((event.what == evKeyDown) &&
       (event.keyDown.keyCode == kbEnter) &&
       (list != nullptr) &&
       (current == list)))
  {
    // Enter or a double click on an item of the list, not the default button Ask
    endModal(cmAnswerItem);
    clearEvent(event);
    return;
  }

  if ((event.what == evKeyDown) &&
      (bar != nullptr) &&
      ((list == nullptr) || (current != list)))
  {
    // The keys of the list are its own while it has the cursor
    switch (event.keyDown.keyCode)
    {
      case kbUp:    step = -1;               break;
      case kbDown:  step = 1;                break;
      case kbPgUp:  step = -bar->pgStep;     break;
      case kbPgDn:  step = bar->pgStep;      break;
      default:      step = 0;                break;
    }

    if (step != 0)
    {
      bar->setValue(bar->value + step);
      clearEvent(event);
      return;
    }
  }

  TDialog::handleEvent(event);
}

// Interface

// ButtonDialog

// A dialog that closes with the command of a button of its own as well as with the ones of Turbo Vision
class ButtonDialog : public TDialog
{
  public:

    ButtonDialog(const TRect& bounds, const char* title, int count);

    void handleEvent(TEvent& event) override;

  private:

    int count;
};

ButtonDialog::ButtonDialog(const TRect& bounds, const char* title, int count) :
  TWindowInit(&TDialog::initFrame),
  TDialog(bounds, title),
  count(count)
{
}

void ButtonDialog::handleEvent(TEvent& event)
{
  TDialog::handleEvent(event);

  if ((event.what == evCommand) &&
      (event.message.command >= cmActionButton) &&
      (event.message.command < (cmActionButton + count)))
  {
    endModal(event.message.command);
    clearEvent(event);
  }
}

int AskActionButton(const char* title, const std::string& text, const std::vector<std::string>& buttons)
{
  int gap;
  int left;
  int room;
  int total;
  int count;
  ushort result;
  TRect bounds;
  ButtonDialog* dialog;
  TButton* button;
  TButton* first;
  std::vector<int> widths;
  std::vector<std::string> lines;

  // The buttons in a row under the text, Close the last one, two columns between them
  for (const std::string& label : buttons)
  {
    widths.push_back(std::max(10, cstrlen(label.c_str()) + 4));
  }

  widths.push_back(10);
  count = widths.size();
  gap   = 2;
  total = std::accumulate(widths.begin(), widths.end(), 0) + (gap * (count - 1));

  lines  = Split(text);
  bounds = Measure(lines, std::min(total + 4, TProgram::deskTop->getExtent().b.x - 4), 7);
  room   = bounds.b.x - 4;

  if (total > room)
  {
    // A terminal too narrow for the row: one column between the buttons, then the buttons share the width, their
    // titles cut
    gap   = 1;
    total = std::accumulate(widths.begin(), widths.end(), 0) + (gap * (count - 1));

    if (total > room)
    {
      widths.assign(count, std::max(4, (room - (gap * (count - 1))) / count));
      total = (widths.front() * count) + (gap * (count - 1));
    }
  }

  dialog = new ButtonDialog(bounds, title, buttons.size());
  left   = std::max(2, (bounds.b.x - total) / 2);
  first  = nullptr;

  dialog->options |= ofCentered;
  dialog->insert(new TStaticText(TRect(2, 2, bounds.b.x - 2, bounds.b.y - 4), text));

  for (size_t index = 0; index < buttons.size(); index ++)
  {
    // The first one is the default one, Enter presses it
    dialog->insert(button = new TButton(TRect(left, bounds.b.y - 3, left + widths[index], bounds.b.y - 1), buttons[index].c_str(), cmActionButton + index, (index == 0) ? bfDefault : bfNormal));
    left += widths[index] + gap;

    if (index == 0)
    {
      first = button;
    }
  }

  dialog->insert(button = new TButton(TRect(left, bounds.b.y - 3, left + widths.back(), bounds.b.y - 1), "C~l~ose", cmCancel, buttons.empty() ? bfDefault : bfNormal));
  ((first != nullptr) ? first : button)->select();

  result = TProgram::deskTop->execView(dialog);
  TObject::destroy(dialog);

  return ((result >= cmActionButton) && (result < (cmActionButton + (int)buttons.size()))) ? (result - cmActionButton) : -1;
}

void ShowActionText(const char* title, const std::string& text)
{
  TRect bounds;
  PageDialog* dialog;
  std::vector<std::string> lines;

  lines = Split(text);

  if (CountRows(lines, TProgram::deskTop->getExtent().b.x - 8) + 7 <= TProgram::deskTop->getExtent().b.y - 2)
  {
    Ask(title, text, false);
    return;
  }

  // Too long for a box, it scrolls
  bounds = TProgram::deskTop->getExtent();
  bounds.grow(-2, -1);
  dialog = new PageDialog(bounds, title, lines);
  TProgram::deskTop->execView(dialog);
  TObject::destroy(dialog);
}

bool AskActionText(const char* title, const std::string& text, const std::string& prompt, const std::vector<std::string>& items,
                   const std::string& label, std::string& value, int& chosen)
{
  int width;
  int height;
  int shown;
  int under;
  ushort result;
  TRect desktop;
  AnswerDialog* dialog;
  TInputLine* line;
  TScrollBar* bar;
  TScrollBar* side;
  ChoiceList* list;
  std::vector<std::string> rows;
  char data[INPUT_LENGTH + 1];

  // As wide as the desktop lets a text be read, as high as its rows, the list and the line under them need, a blank row
  // between the text and them and one between the list and the line; the list shows 5 items at most, fewer when
  // the desktop is low, one at least, and scrolls past them
  desktop = TProgram::deskTop->getExtent();
  width   = std::min(100, desktop.b.x - 4);

  for (const std::string& item : items)
  {
    width = std::max(width, std::min(strwidth(item) + 8, desktop.b.x - 4));
  }

  width   = std::max(width, std::min(40, desktop.b.x));
  shown   = items.empty() ? 0 : std::max(1, std::min<int>({ (int)items.size(), 5, desktop.b.y - 14 }));
  under   = shown ? (shown + 2) : 0;
  rows    = Wrap(Split(text), width - 5);
  height  = std::max(std::min((int)rows.size() + 9 + under, desktop.b.y - 2), std::min(12 + under, desktop.b.y));
  dialog  = new AnswerDialog(TRect(0, 0, width, height), title, text);
  bar     = new TScrollBar(TRect(width - 2, 1, width - 1, height - 8 - under));
  line    = new TInputLine(TRect(3, height - 6, width - 3, height - 5), INPUT_LENGTH);
  list    = nullptr;
  chosen  = -1;

  dialog->options |= ofCentered;
  dialog->insert(bar);
  dialog->insert(new AnswerPage(TRect(1, 1, width - 2, height - 8 - under), bar, rows));

  if (shown > 0)
  {
    side = ((int)items.size() > shown) ? new TScrollBar(TRect(width - 3, height - 8 - shown, width - 2, height - 8)) : nullptr;
    list = new ChoiceList(TRect(3, height - 8 - shown, width - 3, height - 8), side, items);

    if (side != nullptr) dialog->insert(side);
    dialog->insert(list);
    dialog->insert(new TLabel(TRect(2, height - 9 - shown, width - 2, height - 8 - shown), label.c_str(), list));
    dialog->list = list;
  }

  dialog->insert(line);
  dialog->insert(new TLabel(TRect(2, height - 7, width - 2, height - 6), prompt.c_str(), line));
  dialog->insert(new TButton(TRect(width / 2 - 17, height - 4, width / 2 - 7, height - 2), "~A~sk", cmOK, bfDefault));
  dialog->insert(new TButton(TRect(width / 2 - 5, height - 4, width / 2 + 5, height - 2), "~C~opy", cmPageCopy, bfNormal));
  dialog->insert(new TButton(TRect(width / 2 + 7, height - 4, width / 2 + 17, height - 2), "C~l~ose", cmCancel, bfNormal));
  dialog->bar = bar;

  strnzcpy(data, value.c_str(), sizeof(data));
  line->setData(data);
  line->select();

  result = TProgram::deskTop->execView(dialog);

  if (result == cmOK)
  {
    line->getData(data);
    value = data;
  }

  if ((result == cmAnswerItem) &&
      (list != nullptr))
  {
    chosen = list->focused;
  }

  TObject::destroy(dialog);
  return result == cmOK;
}

bool AskActionConfirm(const std::string& text)
{
  return Ask("Confirm", text, true) == cmYes;
}

bool AskActionInput(const std::string& prompt, std::string& value)
{
  int width;
  ushort result;
  TRect bounds;
  TDialog* dialog;
  TInputLine* line;
  char data[INPUT_LENGTH + 1];

  bounds = TProgram::deskTop->getExtent();
  width  = std::min(std::max(60, std::max(strwidth(prompt), strwidth(value)) + 8), bounds.b.x - 4);
  dialog = new TDialog(TRect(0, 0, width, 9), "Input");
  line   = new TInputLine(TRect(3, 3, width - 3, 4), INPUT_LENGTH);

  dialog->options |= ofCentered;
  dialog->insert(line);
  dialog->insert(new TLabel(TRect(2, 2, width - 2, 3), prompt.c_str(), line));
  dialog->insert(new TButton(TRect(width / 2 - 12, 6, width / 2 - 2, 8), "O~K~", cmOK, bfDefault));
  dialog->insert(new TButton(TRect(width / 2 + 2, 6, width / 2 + 12, 8), "Cancel", cmCancel, bfNormal));

  strnzcpy(data, value.c_str(), sizeof(data));
  line->setData(data);
  line->select();

  result = TProgram::deskTop->execView(dialog);

  if (result == cmOK)
  {
    line->getData(data);
    value = data;
  }

  TObject::destroy(dialog);
  return result == cmOK;
}

int AskActionChoice(const std::string& title, const std::vector<std::string>& items, int initial, std::vector<bool>* marks)
{
  int width;
  int height;
  int chosen;
  ushort result;
  TRect desktop;
  TScrollBar* bar;
  ChoiceList* list;
  ChoiceDialog* dialog;

  desktop = TProgram::deskTop->getExtent();
  // The frame shows a title of up to its width less 10 in the middle, clear of the close box on the left: a session or a
  // context with its UUID is named whole
  width   = std::max(40, strwidth(title) + 14);

  for (const std::string& item : items)
  {
    width = std::max(width, strwidth(item) + ((marks != nullptr) ? 11 : 7));
  }

  if (marks != nullptr)
  {
    marks->resize(items.size(), false);
  }

  width  = std::min(width, desktop.b.x - 4);
  height = std::min<int>(items.size() + 7, desktop.b.y - 2);
  dialog = new ChoiceDialog(TRect(0, 0, width, height), title.c_str());
  bar    = new TScrollBar(TRect(width - 3, 2, width - 2, height - 4));
  list   = new ChoiceList(TRect(2, 2, width - 3, height - 4), bar, items, marks);

  dialog->options |= ofCentered;
  dialog->insert(bar);
  dialog->insert(list);
  dialog->insert(new TButton(TRect(width / 2 - 12, height - 3, width / 2 - 2, height - 1), "O~K~", cmOK, bfDefault));
  dialog->insert(new TButton(TRect(width / 2 + 2, height - 3, width / 2 + 12, height - 1), "Cancel", cmCancel, bfNormal));

  if ((initial >= 0) &&
      ((size_t)initial < items.size()))
  {
    list->focusItem(initial);
  }

  list->select();

  result = TProgram::deskTop->execView(dialog);
  chosen = list->focused;

  TObject::destroy(dialog);
  return ((result == cmOK) && (!items.empty())) ? chosen : -1;
}

// Menus

class ActionMenu : public TMenuPopup
{
  public:

    ActionMenu(const TRect& bounds, TMenu* menu, const std::string& title);

    void draw() override;

  private:

    std::string title;
};

// What a box of a menu has under its cursor: Turbo Vision keeps it to the menus, a class of its own may name it
class MenuCursor : public TMenuView
{
  public:

    static TMenuItem* Of(TMenuView* view)
    {
      return view->*(&MenuCursor::current);
    }
};

ActionMenu::ActionMenu(const TRect& bounds, TMenu* menu, const std::string& title) :
  TMenuPopup(bounds, menu),
  title(title)
{
}

void TranslateMenuKey(TEvent& event, TView* top)
{
  TMenuBox* box;
  TMenuItem* item;

  if ((event.what != evKeyDown) ||
      (event.keyDown.keyCode != kbRight) ||
      ((box = dynamic_cast<TMenuBox*>(top)) == nullptr))
  {
    return;
  }

  item = MenuCursor::Of(box);

  if ((item != nullptr) &&
      (item->name != nullptr) &&
      (item->command == 0) &&
      (!item->disabled))
  {
    // A box of Turbo Vision opens a submenu by Enter only, goes back by Right as well as by Left, and one of the menu
    // bar goes on to the next menu: Right goes into a submenu as in the menus of a desktop, at any depth, and on to the
    // next menu from any other item
    event.keyDown.keyCode = kbEnter;
  }
}

void ActionMenu::draw()
{
  TDrawBuffer buffer;
  std::string text;

  TMenuBox::draw();

  if (!title.empty())
  {
    // As the frame of a window has its title, ~ shown as it is
    text = " " + title + " ";
    buffer.moveStr(0, text.c_str(), getColor(0x0301));
    writeLine(2, 0, std::min<int>(strwidth(text), size.x - 4), 1, buffer);
  }
}

unsigned short ShowActionMenu(TPoint where, TMenuItem& items, const std::string& title, bool keyboard)
{
  TPoint place;
  TRect bounds;
  TEvent event;
  ActionMenu* menu;
  TGroup* application;
  unsigned short command;

  application = TProgram::application;
  place       = application->makeLocal(where);
  menu        = new ActionMenu(TRect(place, place), new TMenu(items), title);
  bounds      = menu->getBounds();

  // Wide enough for its title, within the screen
  bounds.b.x = bounds.a.x + std::min<int>(std::max<int>(menu->size.x, strwidth(title) + 6), application->size.x);

  if (where.x < 0)
  {
    // In the middle, where the dialog before it has been
    bounds.move((application->size.x - (bounds.b.x - bounds.a.x)) / 2 - bounds.a.x,
                (application->size.y - (bounds.b.y - bounds.a.y)) / 2 - bounds.a.y);
  }
  else
  {
    // Under the point and within the screen, above it when there is no room below, as popupMenu() places it
    bounds.move(std::min<int>(bounds.b.x - bounds.a.x, application->size.x - place.x),
                std::min<int>(bounds.b.y - bounds.a.y + 1, application->size.y - place.y));

    if ((bounds.contains(place)) &&
        (bounds.b.y - bounds.a.y < place.y))
    {
      bounds.move(0, -(bounds.b.y - place.y));
    }
  }

  menu->setBounds(bounds);

  if (keyboard)
  {
    // A popup of Turbo Vision opens on no item, the first step down takes the first one
    event                 = TEvent {};
    event.what            = evKeyDown;
    event.keyDown.keyCode = kbDown;
    TProgram::application->putEvent(event);
  }

  command = application->execView(menu);
  TObject::destroy(menu);
  return command;
}

int AskActionPopup(const std::string& title, const std::vector<std::string>& items)
{
  int index;
  TMenuItem* first;
  TMenuItem* last;
  TMenuItem* item;
  unsigned short command;

  first = nullptr;
  last  = nullptr;

  for (index = 0; index < (int)items.size(); index ++)
  {
    item  = new TMenuItem(items[index].c_str(), cmActionPopup + index, kbNoKey, hcNoContext);
    first = (first == nullptr) ? item : first;

    if (last != nullptr)
    {
      last->next = item;
    }

    last = item;
  }

  if (first == nullptr)
  {
    return -1;
  }

  command = ShowActionMenu(TPoint { -1, -1 }, *first, title, true);

  return ((command >= cmActionPopup) &&
          (command < cmActionPopup + items.size())) ? command - cmActionPopup : -1;
}
