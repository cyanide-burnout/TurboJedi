#ifndef JEDIREPORT_H
#define JEDIREPORT_H

// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026

// The watches that call for the user, told to the terminal: by the Program Status Protocol, OSC 7501, when the terminal
// says it takes it, Rex shows them on the tab of TurboJedi and in its list of sessions while the user is somewhere else;
// else by a notification of OSC 9 when the terminal is one known to show them, iTerm2, Ghostty, WezTerm or kitty. Over
// SSH too; other terminals are told nothing

// Asks the terminal before Turbo Vision takes it: true when it takes one of the two. Without it nothing is reported
bool DetectReports();

// A record of every watch a line has raised the list for, done, and of every one that has failed or lost its journal,
// error; a record goes once its lines are read or the watch is removed. A notification of each new line raised and of
// each failure instead, which stays. Nothing is written while nothing has changed
void ReportWatches();

// The records go with TurboJedi, done and error would outlive it otherwise
void ClearReports();

#endif
