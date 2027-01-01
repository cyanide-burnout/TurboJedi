#ifndef JEDITERMINAL_H
#define JEDITERMINAL_H

// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

#include <string>

// What the terminal takes beyond Turbo Vision, asked once at the start: by the questions of the protocols that have
// one, else by the name and version the terminal gives. Over SSH too. Behind tmux asked of the terminal through it when
// tmux says it passes the sequences of the pane on, allow-passthrough on or all; screen and tmux without it answer for
// themselves and pass none of it on
enum
{
  TERMINAL_STATUS       = 1 << 0,  // Records of OSC 7501 on the tab, the Program Status Protocol of Rex
  TERMINAL_NOTIFICATION = 1 << 1,  // Notifications of OSC 99 replaced and closed, kitty and the ones that answer
  TERMINAL_MESSAGE      = 1 << 2,  // Notifications of OSC 9 of iTerm2: iTerm2, Ghostty, WezTerm, kitty
  TERMINAL_TITLED       = 1 << 3,  // Notifications of OSC 777 with a title: foot, VTE with the patch of Fedora and Ubuntu
  TERMINAL_ATTENTION    = 1 << 4,  // RequestAttention and a badge, OSC 1337 of iTerm2
  TERMINAL_VARIABLE     = 1 << 5,  // SetUserVar for the scripts of the user, OSC 1337 of iTerm2 and WezTerm
  TERMINAL_PROGRESS     = 1 << 6,  // A progress bar of OSC 9;4 of ConEmu: Ghostty 1.2, kitty 0.47, iTerm2 3.6.6
  TERMINAL_TMUX         = 1 << 7   // The terminal is behind tmux, which passes the sequences on
};

// Asks the terminal before Turbo Vision takes it. Keys pressed while it answers are lost, a round trip to the terminal
void DetectTerminal();

// What it has answered, zero for a terminal that has not or for no terminal at all
int GetTerminalFeatures();

// Straight to the terminal between the frames of Turbo Vision, as Turbo Vision writes its own sequences; behind tmux to
// tmux, as the title goes
void WriteTerminal(const std::string& sequence);

// To the terminal itself, through tmux when it is behind it: what tmux does not know of, the reports and the progress bar
void PassTerminal(const std::string& sequence);

#endif
