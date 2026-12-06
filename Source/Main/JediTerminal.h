#ifndef JEDITERMINAL_H
#define JEDITERMINAL_H

// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026

#include <string>

// What the terminal takes beyond Turbo Vision, asked once at the start: by the questions of the protocols that have
// one, else by the name and version the terminal gives. Over SSH too; tmux and screen answer for themselves and pass
// none of it on
enum
{
  TERMINAL_STATUS       = 1 << 0,  // Records of OSC 7501 on the tab, the Program Status Protocol of Rex
  TERMINAL_NOTIFICATION = 1 << 1,  // Notifications of OSC 99 replaced and closed, kitty and the ones that answer
  TERMINAL_MESSAGE      = 1 << 2,  // Notifications of OSC 9 of iTerm2: iTerm2, Ghostty, WezTerm, kitty
  TERMINAL_TITLED       = 1 << 3,  // Notifications of OSC 777 with a title: foot, VTE with the patch of Fedora and Ubuntu
  TERMINAL_ATTENTION    = 1 << 4,  // RequestAttention and a badge, OSC 1337 of iTerm2
  TERMINAL_VARIABLE     = 1 << 5,  // SetUserVar for the scripts of the user, OSC 1337 of iTerm2 and WezTerm
  TERMINAL_PROGRESS     = 1 << 6   // A progress bar of OSC 9;4 of ConEmu: Ghostty 1.2, kitty 0.47, iTerm2 3.6.6
};

// Asks the terminal before Turbo Vision takes it. Keys pressed while it answers are lost, a round trip to the terminal
void DetectTerminal();

// What it has answered, zero for a terminal that has not or for no terminal at all
int GetTerminalFeatures();

// Straight to the terminal between the frames of Turbo Vision, as Turbo Vision writes its own sequences
void WriteTerminal(const std::string& sequence);

#endif
