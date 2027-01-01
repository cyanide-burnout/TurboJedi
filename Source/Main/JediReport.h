#ifndef JEDIREPORT_H
#define JEDIREPORT_H

// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

// The watches that call for the user, told to the terminal as DetectTerminal() has found it. By the Program Status
// Protocol, OSC 7501, when the terminal takes it: Rex shows them on the tab of TurboJedi and in its list of sessions
// while the user is somewhere else. Else by notifications: of OSC 99, kitty, shown while the window is not in focus
// and closed once read; of OSC 9 in iTerm2, Ghostty and WezTerm and of OSC 777 in foot and VTE; iTerm2 jumps in the
// dock and shows the count in a badge, iTerm2 and WezTerm keep it in the user variable turbojedi_watches for the
// scripts of the user. The title of the window has their count in every terminal: TurboJedi (2)

// Every watch a line has raised the list for and every one that has failed or lost its journal: a record, done or
// error, that goes once its lines are read or the watch is removed; a notification of each new line raised and of each
// failure; their count in the title. Nothing is written while nothing has changed
void ReportWatches();

// The records, the notifications of OSC 99, the count in the title, the badge and the variable go with TurboJedi, they
// would outlive it
void ClearReports();

#endif
