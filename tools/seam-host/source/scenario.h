// seam-host — scenarios: the text files `check` executes. SDK-free.
//
// One statement per line; `#` starts a comment; blank lines are ignored;
// `scenario <name>` comes first. Times are in seconds.
//
//   scenario <name>
//   signal silence | sine <hz> <dbfs> | white <dbfs> | pink <dbfs> | impulse <dbfs>  [seed <n>]
//   length <seconds>                    (default 3)
//   rates <hz>...                       (default 48000)
//   blocks <n>...                       (default 512)
//   when generator | seam | bypass      (run only if the plugin has it)
//   at <seconds> <gesture>
//   expect finite | fresh-return | input-unread | state-roundtrip | block-invariant
//
// Gestures:
//   signal on|off            transport play|stop
//   bus in|out <i|*> on|off  active on|off       processing on|off
//   bypass on|off            power on|off        rate <hz>
//   param <id|*> <norm|default>
//   param <id|*> walk <from> <to> <seconds>
//
// The parser checks shape and order; `*` is expanded by the engine, which
// knows the plugin's buses and parameters.
#pragma once

#include "signals.h"

#include <optional>
#include <string>
#include <vector>

namespace seamhost {

struct Gesture {
    double t = 0;
    std::string what;              // signal, transport, bus, active, ...
    std::vector<std::string> args; // the words after it
    int line = 0;
};

struct Scenario {
    std::string name, file;
    SignalSpec signal;
    double length = 3.0;
    std::vector<double> rates{48000};
    std::vector<int> blocks{512};
    std::vector<Gesture> gestures;
    std::vector<std::string> expects;
    std::vector<std::string> when;
};

// nullopt, with `error` as "<file>:<line>: <message>", when the text is
// not a valid scenario.
std::optional<Scenario> parseScenario(const std::string& text, const std::string& file,
                                      std::string& error);

} // namespace seamhost
