// seam-host — scenario parser. See scenario.h.
#include "scenario.h"

#include <cstdlib>
#include <sstream>

namespace seamhost {

namespace {

bool number(const std::string& s, double& v) {
    if (s.empty())
        return false;
    char* end = nullptr;
    v = std::strtod(s.c_str(), &end);
    return end && *end == '\0';
}

bool integer(const std::string& s, long& v) {
    if (s.empty())
        return false;
    char* end = nullptr;
    v = std::strtol(s.c_str(), &end, 10);
    return end && *end == '\0';
}

bool onOff(const std::string& s) { return s == "on" || s == "off"; }

bool indexOrStar(const std::string& s) {
    long v;
    return s == "*" || (integer(s, v) && v >= 0);
}

// The shape of a gesture's arguments; empty string when fine.
std::string checkGesture(const std::string& what, const std::vector<std::string>& a) {
    double d;
    if (what == "signal" || what == "active" || what == "processing" || what == "bypass" ||
        what == "power")
        return a.size() == 1 && onOff(a[0]) ? "" : what + " takes on or off";
    if (what == "transport")
        return a.size() == 1 && (a[0] == "play" || a[0] == "stop") ? "" : "transport takes play or stop";
    if (what == "bus")
        return a.size() == 3 && (a[0] == "in" || a[0] == "out") && indexOrStar(a[1]) && onOff(a[2])
                   ? ""
                   : "bus takes in|out <index|*> on|off";
    if (what == "rate")
        return a.size() == 1 && number(a[0], d) && d > 0 ? "" : "rate takes a sample rate in Hz";
    if (what == "param") {
        if (a.size() == 2 && indexOrStar(a[0]) &&
            (a[1] == "default" || (number(a[1], d) && d >= 0 && d <= 1)))
            return "";
        double f, t, s;
        if (a.size() == 5 && indexOrStar(a[0]) && a[1] == "walk" && number(a[2], f) &&
            number(a[3], t) && number(a[4], s) && f >= 0 && f <= 1 && t >= 0 && t <= 1 && s > 0)
            return "";
        return "param takes <id|*> <0..1|default> or <id|*> walk <from> <to> <seconds>";
    }
    return "unknown gesture '" + what + "'";
}

} // namespace

std::optional<Scenario> parseScenario(const std::string& text, const std::string& file,
                                      std::string& error) {
    Scenario sc;
    sc.file = file;
    bool named = false;
    std::istringstream in(text);
    std::string raw;
    int line = 0;
    auto fail = [&](const std::string& msg) {
        error = file + ":" + std::to_string(line) + ": " + msg;
        return std::nullopt;
    };
    while (std::getline(in, raw)) {
        ++line;
        if (auto h = raw.find('#'); h != std::string::npos)
            raw.erase(h);
        std::istringstream ws(raw);
        std::vector<std::string> w;
        for (std::string x; ws >> x;)
            w.push_back(x);
        if (w.empty())
            continue;
        const std::string& kw = w[0];
        if (!named && kw != "scenario")
            return fail("the first statement must be 'scenario <name>'");
        if (kw == "scenario") {
            if (named)
                return fail("'scenario' appears twice");
            if (w.size() != 2)
                return fail("scenario takes one name");
            sc.name = w[1];
            named = true;
        } else if (kw == "signal") {
            SignalSpec s;
            size_t next = 2;
            double a = 0, b = 0;
            if (w.size() < 2)
                return fail("signal takes a kind");
            if (w[1] == "silence") {
                s.kind = SignalSpec::Silence;
            } else if (w[1] == "sine") {
                if (w.size() < 4 || !number(w[2], a) || !number(w[3], b) || a <= 0)
                    return fail("signal sine takes <hz> <dbfs>");
                s.kind = SignalSpec::Sine;
                s.hz = a;
                s.dbfs = b;
                next = 4;
            } else if (w[1] == "white" || w[1] == "pink" || w[1] == "impulse") {
                if (w.size() < 3 || !number(w[2], b))
                    return fail("signal " + w[1] + " takes <dbfs>");
                s.kind = w[1] == "white" ? SignalSpec::White
                       : w[1] == "pink"  ? SignalSpec::Pink
                                         : SignalSpec::Impulse;
                s.dbfs = b;
                next = 3;
            } else {
                return fail("unknown signal '" + w[1] + "'");
            }
            if (w.size() == next + 2 && w[next] == "seed") {
                long seed;
                if (!integer(w[next + 1], seed) || seed < 0)
                    return fail("seed takes a non-negative integer");
                s.seed = uint32_t(seed);
            } else if (w.size() != next) {
                return fail("unexpected words after signal");
            }
            sc.signal = s;
        } else if (kw == "length") {
            double v;
            if (w.size() != 2 || !number(w[1], v) || v <= 0)
                return fail("length takes seconds");
            sc.length = v;
        } else if (kw == "rates") {
            sc.rates.clear();
            for (size_t k = 1; k < w.size(); ++k) {
                double v;
                if (!number(w[k], v) || v <= 0)
                    return fail("rates takes sample rates in Hz");
                sc.rates.push_back(v);
            }
            if (sc.rates.empty())
                return fail("rates takes at least one rate");
        } else if (kw == "blocks") {
            sc.blocks.clear();
            for (size_t k = 1; k < w.size(); ++k) {
                long v;
                if (!integer(w[k], v) || v < 1 || v > 8192)
                    return fail("blocks takes sizes from 1 to 8192");
                sc.blocks.push_back(int(v));
            }
            if (sc.blocks.empty())
                return fail("blocks takes at least one size");
        } else if (kw == "when") {
            if (w.size() != 2 || (w[1] != "generator" && w[1] != "seam" && w[1] != "bypass"))
                return fail("when takes generator, seam or bypass");
            sc.when.push_back(w[1]);
        } else if (kw == "expect") {
            static const char* known[] = {"finite", "fresh-return", "input-unread",
                                          "state-roundtrip", "block-invariant"};
            bool ok = false;
            for (auto* k : known)
                ok = ok || (w.size() == 2 && w[1] == k);
            if (!ok)
                return fail("expect takes finite, fresh-return, input-unread, state-roundtrip or block-invariant");
            sc.expects.push_back(w[1]);
        } else if (kw == "at") {
            double t;
            if (w.size() < 3 || !number(w[1], t) || t < 0)
                return fail("at takes <seconds> <gesture>");
            Gesture g;
            g.t = t;
            g.what = w[2];
            g.args.assign(w.begin() + 3, w.end());
            g.line = line;
            if (auto e = checkGesture(g.what, g.args); !e.empty())
                return fail(e);
            if (!sc.gestures.empty() && t < sc.gestures.back().t)
                return fail("gestures must be in time order");
            sc.gestures.push_back(g);
        } else {
            return fail("unknown statement '" + kw + "'");
        }
    }
    if (!named) {
        line = 0;
        return fail("no 'scenario <name>' statement");
    }
    for (auto& g : sc.gestures)
        if (g.t > sc.length) {
            line = g.line;
            return fail("gesture at " + std::to_string(g.t) + " s is beyond length");
        }
    return sc;
}

} // namespace seamhost
