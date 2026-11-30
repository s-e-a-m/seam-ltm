#!/usr/bin/env python3
"""SEAM-LTM UI standard lint.

Checks every plugins/*/resource/*.uidesc against doc/style/ui-style.md, and
sweeps plugins/*/source/ for the one colour name the standard removed, for
the display name each plugin registers with the VST3 factory, and (with each
plugin's CMakeLists.txt) for the same name in the two build-metadata files
that carry it. A last sweep checks that every plugin with a GUI is
photographed under docs/img/ and shown in the README gallery.
Standard library only: this must run from a bare python3, with no pip step,
on any machine that can build the suite.

Exit code 0 when no ERROR was reported (WARNs do not fail the run), 1 otherwise.
"""
import glob
import os
import re
import sys
import xml.etree.ElementTree as ET

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

ERROR = "ERROR"
WARN = "WARN"


class Message(str):
    """One lint finding, carrying its severity as data.

    The printed form is exactly '<path>: <LEVEL> <text>', which is what the
    documentation quotes and what a reader greps for. The severity is also
    kept in .level, so main() decides the exit code by asking the message
    what it is instead of searching its prose for the word ERROR: rewording
    a message must never be able to switch the ctest off.

    Subclassing str keeps every rule function returning something that reads,
    compares and formats as a plain string, so the rules and their tests are
    untouched by the severity becoming explicit.
    """

    def __new__(cls, path, level, text):
        message = super().__new__(cls, "%s: %s %s" % (path, level, text))
        message.level = level
        return message


def error(path, text):
    """An ERROR: it fails the run."""
    return Message(path, ERROR, text)


def warn(path, text):
    """A WARN: it is printed and counted, and the run still passes."""
    return Message(path, WARN, text)


def parse_uidesc(path):
    """Parse one .uidesc.

    Returns (root, errors). XML validity is checked first and on its own:
    a .uidesc is parsed by nobody in the build (not the compiler, not the
    VST3 validator), so a malformed file ships an EMPTY editor and the
    breakage only surfaces when a host opens the GUI. A '--' inside a
    comment did exactly that on 2026-07-21.
    """
    try:
        with open(path, "r", encoding="utf-8") as f:
            return ET.fromstring(f.read()), []
    except ET.ParseError as exc:
        return None, [error(path, "malformed XML: %s" % exc)]
    except OSError as exc:
        return None, [error(path, "cannot read file: %s" % exc)]


def _title_labels(root):
    """Every CTextLabel view drawn in TitleFont.

    The window title is unique by definition in the UI standard, so this
    returns *all* matches rather than the first: check_title uses the full
    list to flag a second TitleFont label as a violation instead of silently
    checking one of the two and ignoring the other.
    """
    return [view for view in root.iter("view")
            if view.get("class") == "CTextLabel" and view.get("font") == "TitleFont"]


def check_title(root, plugin_name, path):
    """Title must read 'SEAM ' + the plugin directory name, uppercased.

    There must be exactly one TitleFont label: zero is a missing title,
    more than one means the title is ambiguous (which one is *the* title?)
    and is itself a standard violation, not just a lint inconvenience.
    """
    expected = "SEAM " + plugin_name.upper()
    labels = _title_labels(root)
    if not labels:
        return [error(path, "no TitleFont label found (expected title %r)"
                      % expected)]
    if len(labels) > 1:
        titles = ", ".join(repr(label.get("title") or "") for label in labels)
        return [error(path, "%d TitleFont labels found, expected exactly 1 "
                            "(titles: %s)" % (len(labels), titles))]
    actual = labels[0].get("title") or ""
    if actual != expected:
        return [error(path, "title is %r, expected %r" % (actual, expected))]
    return []


# The standard's palette. A name that appears here must carry exactly this
# rgba; a colour name absent from both tables is a drift and an error.
CANONICAL_COLORS = {
    "BgDark":       "#292c2fff",
    "TextLight":    "#fcfbfdff",
    "SliderTrack":  "#444444ff",
    "SliderActive": "#4a9ec8ff",
}
# Functional accents: allowed, but only where a plugin genuinely needs them.
# Structure is graphic structure (frames, axes, circles) and never text.
ACCENT_COLORS = {
    "MeterFill": "#c8a24aff",
    "MeterInv":  "#c04040ff",
    "SliderDiv": "#c8874aff",
    "Structure": "#888888ff",
    "Ready":     "#5fb36aff",
}
# Views that render text and must therefore declare an explicit font-color.
TEXT_CLASSES = ("CTextLabel", "CTextEdit", "CParamDisplay",
                "COptionMenu", "CCheckBox")
# The one name the standard deleted rather than redefined, so that it cannot
# creep back one plugin at a time. It is banned in the .uidesc and in the C++
# that asks the description for a colour by name.
FORBIDDEN_COLOR = "TextDim"


def check_palette(root, path):
    """Colour definitions match the canonical values; no unknown names."""
    errors = []
    for color in root.iter("color"):
        name, rgba = color.get("name"), color.get("rgba")
        expected = CANONICAL_COLORS.get(name) or ACCENT_COLORS.get(name)
        if expected is None:
            errors.append(error(path, "unknown colour %r (not in the standard "
                                      "palette; see doc/style/ui-style.md)" % name))
        elif rgba != expected:
            errors.append(error(path, "colour %r is %s, expected %s"
                                % (name, rgba, expected)))
    return errors


def check_no_textdim(root, path):
    """TextDim is gone from the standard: definition and every use of it.

    Text is white (TextLight); the grey that used to frame checkboxes is
    graphic structure and is now named Structure. Checking for the absence
    of the definition, not just of its uses, is what stops it creeping back.
    """
    errors = []
    for color in root.iter("color"):
        if color.get("name") == FORBIDDEN_COLOR:
            errors.append(error(path, "TextDim colour definition present — "
                                      "remove it (text is TextLight, frames "
                                      "are Structure)"))
    for view in root.iter("view"):
        for attribute, value in view.attrib.items():
            if value == FORBIDDEN_COLOR:
                errors.append(error(path, "%s=\"TextDim\" on %s — use TextLight "
                                          "for text, Structure for frames"
                                    % (attribute, view.get("class"))))
    return errors


def check_value_bar_direction(root, path):
    """A value bar that must grow from the right says draw-value-inverted.

    reverse-orientation flips how the mouse and the handle map onto a
    CSlider; CSlider::draw fills the value bar from the left unless
    kDrawInverted (draw-value-inverted) is set. On a meter, then,
    reverse-orientation alone looks right in the XML and draws the bar the
    wrong way: delrm's gain-reduction meters did, in Reaper (2026-10-02).
    """
    errors = []
    for view in root.iter("view"):
        if view.get("class") != "CSlider" or view.get("draw-value") != "true":
            continue
        if (view.get("reverse-orientation") == "true"
                and view.get("draw-value-inverted") != "true"):
            errors.append(error(path, "CSlider %s: reverse-orientation does "
                                      "not move its value bar — add "
                                      "draw-value-inverted=\"true\" to fill "
                                      "it from the right"
                                % (view.get("control-tag") or "(untagged)")))
    return errors


def check_font_colors(root, path):
    """Every text-bearing view declares font-color, and it is TextLight.

    A CCheckBox with no title draws no text of its own (its caption is a
    separate label), so it is exempt.
    """
    errors = []
    for view in root.iter("view"):
        klass = view.get("class")
        if klass not in TEXT_CLASSES:
            continue
        if klass == "CCheckBox" and not (view.get("title") or ""):
            continue
        font_color = view.get("font-color")
        name = view.get("title") or view.get("control-tag")
        if font_color is None:
            errors.append(error(path, "%s %r declares no font-color"
                                % (klass, name)))
        elif font_color != "TextLight":
            errors.append(error(path, "%s %r uses font-color=%r — all text is "
                                      "TextLight (accents are for graphics, "
                                      "not text)" % (klass, name, font_color)))
    return errors


def _first_y(root, predicate):
    """Smallest y origin among views matching predicate, or None."""
    ys = []
    for view in root.iter("view"):
        if not predicate(view):
            continue
        origin = (view.get("origin") or "").split(",")
        if len(origin) == 2:
            try:
                ys.append(float(origin[1]))
            except ValueError:
                pass
    return min(ys) if ys else None


#  The operational vocabulary (doc/style/ui-style.md, "Operational
# vocabulary"): the control-tag names an OPS view carries regardless of how
# its caption is drawn.
OPS_CONTROL_TAGS = ("Power", "Reset", "Loop")


def _is_ops_view(view):
    """A view belongs to the OPS zone.

    Two independent ways to recognise it, because the zone is drawn two
    different ways across the suite:

    - By control-tag: POWER, RESET and LOOP are the standard's operational
      vocabulary, and the control-tag carries that name even when the
      caption is a separate CTextLabel next to an untitled CCheckBox (dslar,
      and the _template skeleton) — a layout that lets the caption sit in
      its own column. dslar's Reset is a custom view with no control-tag at
      all, so it is invisible either way; its Power box is enough to place
      the zone.
    - By title: a CCheckBox whose own title is non-empty and all-caps
      (ltglide's LOOP) draws its own caption. The title alone is enough,
      whether or not the control-tag names one of the vocabulary words,
      so a plugin that labels a switch outside the vocabulary still has
      its OPS zone placed.

    Keeping both means a plugin that captions its own checkbox is not
    suddenly invisible just because the vocabulary check doesn't name it.
    """
    if view.get("control-tag") in OPS_CONTROL_TAGS:
        return True
    title = view.get("title") or ""
    return view.get("class") == "CCheckBox" and title != "" and title.isupper()


def check_zone_order(root, path):
    """SETUP above OPS above FINE.

    A warning, not an error: zones are recognised by convention (the StoneId
    menu is SETUP, an operational view is OPS, the first slider opens FINE)
    and a future plugin may legitimately not fit that shape. It is here to
    catch the accidental reordering, not to legislate layout.

    OPS is optional (a passive converter may declare a STONE identity with
    no operational toggle at all), so the SETUP-OPS and OPS-FINE checks below
    both go silent when ops_y is None. Without a direct SETUP-vs-FINE check,
    a plugin missing OPS could put SETUP below its fine controls and this
    rule would never notice — exactly the mistake it exists to catch. That
    comparison only runs when OPS is absent: when OPS is present, a SETUP
    below FINE violation is already implied by (and reported through) the
    SETUP-vs-OPS and OPS-vs-FINE messages, so adding a third overlapping
    complaint about the same layout would just be noise.
    """
    setup_y = _first_y(root, lambda v: v.get("control-tag") == "StoneId")
    ops_y = _first_y(root, _is_ops_view)
    fine_y = _first_y(root, lambda v: v.get("class") == "CSlider")

    messages = []
    if setup_y is not None and ops_y is not None and setup_y > ops_y:
        messages.append(warn(path, "SETUP (StoneId, y=%g) sits below OPS (y=%g) — "
                                   "identity is set before working"
                             % (setup_y, ops_y)))
    if ops_y is not None and fine_y is not None and ops_y > fine_y:
        messages.append(warn(path, "OPS (y=%g) sits below the first fine control "
                                   "(y=%g)" % (ops_y, fine_y)))
    if (ops_y is None and setup_y is not None and fine_y is not None
            and setup_y > fine_y):
        messages.append(warn(path, "SETUP (StoneId, y=%g) sits below the first "
                                   "fine control (y=%g) — identity is set before "
                                   "fine tuning, and no OPS zone was found to "
                                   "separate them" % (setup_y, fine_y)))
    return messages


# C++ that draws its own text asks the description for a colour by name, so
# the rules above — which read .uidesc files — never see it.
SOURCE_SUFFIXES = (".h", ".cpp")


def check_source_colors(plugins_dir):
    """The forbidden colour name in the C++ that the .uidesc rules cannot see.

    Five plugins (strx, dslar, hilbert, x2uhj, ltglide) draw text from custom
    views, naming their colours in C++ rather than in the XML. That is exactly
    where TextDim survived the previous suite-wide tidy-up: the greys came
    back through getColor("TextDim", ...) calls no .uidesc rule could reach.

    This is a name scan over the source text, not a parse of it, so a comment
    that merely mentions TextDim is reported too. That is deliberate: the
    standard removed the name itself, and a comment still explaining a colour
    tier that no longer exists is drift in the prose students read.
    """
    messages = []
    for path in sorted(glob.glob(os.path.join(plugins_dir, "*", "source", "*"))):
        if not path.endswith(SOURCE_SUFFIXES):
            continue
        try:
            with open(path, "r", encoding="utf-8") as f:
                lines = f.read().splitlines()
        except OSError as exc:
            messages.append(error(path, "cannot read file: %s" % exc))
            continue
        for number, line in enumerate(lines, 1):
            if FORBIDDEN_COLOR in line:
                messages.append(error(path, "line %d names TextDim — text is "
                                            "TextLight, graphic structure is "
                                            "Structure" % number))
    return messages


PLAIN_EDITOR = re.compile(r"new\s+(VSTGUI::)?VST3Editor\s*\(")


def check_fixed_editor(plugins_dir):
    """Every editor is a Seam::FixedEditor (plugins/_common/seam_editor.h).

    Every window of the suite has one size, minSize = maxSize, but VSTGUI's
    VST3Editor answers canResize() with yes whatever the template says, and
    Reaper then lets the corner be dragged (Giuseppe, 2026-11-30).
    """
    messages = []
    for path in sorted(glob.glob(os.path.join(plugins_dir, "*", "source", "*"))):
        if not path.endswith(SOURCE_SUFFIXES):
            continue
        try:
            with open(path, "r", encoding="utf-8") as f:
                lines = f.read().splitlines()
        except OSError as exc:
            messages.append(error(path, "cannot read file: %s" % exc))
            continue
        for number, line in enumerate(lines, 1):
            if PLAIN_EDITOR.search(line):
                messages.append(error(path, "line %d creates a VST3Editor: use "
                                            "Seam::FixedEditor, so the host cannot "
                                            "resize the window" % number))
    return messages


# The VST3 factory macro and the shape of its argument list. DEF_CLASS2 takes
# (cid, cardinality, category, name, classFlags, subCategories, version,
# sdkVersion, createMethod), so the display name is argument 3 and the class
# category — which says whether this registration is the audio effect or its
# controller — is argument 2.
FACTORY_MACRO = "DEF_CLASS2"
FACTORY_CATEGORY_ARGUMENT = 2
FACTORY_NAME_ARGUMENT = 3
AUDIO_EFFECT_CLASS = "kVstAudioEffectClass"


def _macro_arguments(text, paren_index):
    """The argument list of a macro invocation whose '(' is at paren_index.

    Commas are split at depth 1 only, so the nested INLINE_UID_FROM_FUID(...)
    call stays one argument, and commas inside a string literal are ignored.
    Returns None when the parentheses never close, which the caller reports
    rather than guessing at.
    """
    depth = 0
    index = paren_index
    argument = []
    arguments = []
    in_string = False
    while index < len(text):
        char = text[index]
        if in_string:
            if char == "\\":
                argument.append(text[index:index + 2])
                index += 2
                continue
            if char == '"':
                in_string = False
            argument.append(char)
        elif char == '"':
            in_string = True
            argument.append(char)
        elif char == "(":
            depth += 1
            if depth > 1:
                argument.append(char)
        elif char == ")":
            depth -= 1
            if depth == 0:
                arguments.append("".join(argument).strip())
                return arguments
            argument.append(char)
        elif char == "," and depth == 1:
            arguments.append("".join(argument).strip())
            argument = []
        else:
            argument.append(char)
        index += 1
    return None


def _string_literal(argument):
    """The text of a C++ string literal argument, or None if it is not one.

    Adjacent literals concatenate in C++ ("SEAM " "DDELAY"), so the pieces are
    joined the way the compiler joins them. An argument that is a macro or an
    identifier has no text to check and returns None.
    """
    pieces = []
    index = 0
    while index < len(argument):
        char = argument[index]
        if char.isspace():
            index += 1
            continue
        if char != '"':
            return None
        index += 1
        piece = []
        while index < len(argument) and argument[index] != '"':
            if argument[index] == "\\":
                piece.append(argument[index:index + 2])
                index += 2
                continue
            piece.append(argument[index])
            index += 1
        if index >= len(argument):
            return None                     # unterminated literal
        index += 1                          # closing quote
        pieces.append("".join(piece))
    return "".join(pieces) if pieces else None


def _factory_registrations(text):
    """Every DEF_CLASS2 invocation in a translation unit, as argument lists.

    Yields (arguments, offset) pairs, with arguments None when the macro's
    parentheses do not close — a malformed factory block the caller reports.
    """
    index = text.find(FACTORY_MACRO)
    while index != -1:
        paren = text.find("(", index + len(FACTORY_MACRO))
        yield (_macro_arguments(text, paren) if paren != -1 else None), index
        index = text.find(FACTORY_MACRO, index + len(FACTORY_MACRO))


def check_factory_names(plugins_dir):
    """The display name registered with the VST3 factory, which the host draws.

    A plugin carries two names, and until now the lint only ever saw one of
    them. check_title reads the CTextLabel drawn *inside* the window; the
    string in the DEF_CLASS2 block is what the host puts in its title bar and
    its plugin browser (Reaper shows 'VST3: SEAM B2Xrot'). They are two
    different strings in two different files, so they drift apart silently:
    three plugins shipped an uppercased window title above a mixed-case host
    title bar, and no rule could tell.

    Both names follow the same rule, 'SEAM ' + the plugin directory name
    uppercased, so this checks the factory string against exactly what
    check_title requires of the window.

    Only the audio effect registration is checked. A processor file that
    registers no class at all is skipped rather than flagged: nothing says a
    future source file must contain a factory block, and a lint that invents
    a violation for an absent construct teaches the wrong lesson.
    """
    messages = []
    pattern = os.path.join(plugins_dir, "*", "source", "*_processor.cpp")
    for path in sorted(glob.glob(pattern)):
        plugin_name = os.path.basename(os.path.dirname(os.path.dirname(path)))
        expected = "SEAM " + plugin_name.upper()
        try:
            with open(path, "r", encoding="utf-8") as f:
                text = f.read()
        except OSError as exc:
            messages.append(error(path, "cannot read file: %s" % exc))
            continue
        for arguments, offset in _factory_registrations(text):
            line = text.count("\n", 0, offset) + 1
            if arguments is None:
                messages.append(error(path, "line %d: %s argument list does not "
                                            "close" % (line, FACTORY_MACRO)))
                continue
            if len(arguments) <= FACTORY_NAME_ARGUMENT:
                messages.append(error(path, "line %d: %s takes %d arguments, "
                                            "found %d — cannot read the display "
                                            "name" % (line, FACTORY_MACRO,
                                                      FACTORY_NAME_ARGUMENT + 1,
                                                      len(arguments))))
                continue
            if AUDIO_EFFECT_CLASS not in arguments[FACTORY_CATEGORY_ARGUMENT]:
                continue                    # a controller, not the effect
            actual = _string_literal(arguments[FACTORY_NAME_ARGUMENT])
            if actual is None:
                messages.append(error(path, "line %d: %s display name is %s, "
                                            "not a string literal"
                                      % (line, FACTORY_MACRO,
                                         arguments[FACTORY_NAME_ARGUMENT])))
            elif actual != expected:
                messages.append(error(path, "line %d: factory display name is "
                                            "%r, expected %r — the host title "
                                            "bar and the window title are two "
                                            "different strings and both follow "
                                            "the same rule"
                                      % (line, actual, expected)))
    return messages


# A name token is the plugin's directory name, or a miscased echo of it:
# always alphanumeric (b2xrot, lr2xhgr, ...), never containing the space or
# dash that starts the subtitle. Requiring at least one run of whitespace
# before it is what keeps this from matching 'SEAM' on its own — the bare
# company name in stringCompanyName "SEAM" and COMPANY_NAME "SEAM", and the
# "SEAM-LTM" file-header comment in every version.h, none of which are
# followed by a space — so only an actual '<name> <dash> <subtitle>' prefix
# is ever captured.
NAME_PREFIX_RE = re.compile(r"SEAM\s+([A-Za-z0-9]+)")

# The two build-metadata files that carry a 'SEAM <NAME>' prefix, relative to
# a plugin directory, checked by check_metadata_names below.
METADATA_RELATIVE_PATHS = ("CMakeLists.txt", os.path.join("source", "version.h"))


def check_metadata_names(plugins_dir):
    """The plugin name as CMake and the file-version resource spell it.

    A plugin's name is written out by hand in four separate files, not one:
    the window title in the .uidesc (check_title), the VST3 factory display
    name the host draws in its own title bar (check_factory_names, its
    sibling, added this morning), CMakeLists.txt's
    'DESCRIPTION "SEAM <NAME> - ..."' naming the CMake target for build
    tooling and packagers, and version.h's
    '#define stringFileDescription "SEAM <NAME> - ..."', the file-version
    resource a file manager reads for "Get Info" / the Details tab — some
    plugins define it twice, once inside a 64-bit conditional, and both
    copies are checked. Checking only the first of the four is why 'SEAM
    B2Xrot' could sit in Reaper's title bar above a window reading 'SEAM
    B2XROT' for a full development cycle: each file agreed with itself and
    disagreed with the other three, and nothing compared them. This rule is
    the second half of closing that gap — CMakeLists.txt and version.h — so
    that all four files are now covered, two rules each watching two files.

    Only the <NAME> token is checked, not the subtitle after the dash: the
    subtitle is prose that legitimately differs between a CMake description
    and a file-version string, and deciding it should match everywhere is a
    different, unmade decision. A file that does not exist, or exists but
    contains no 'SEAM <token>' prefix at all, is skipped rather than
    flagged — nothing requires either file to declare one on any particular
    line, and inventing a violation for an absent construct teaches the
    wrong lesson (the same reasoning check_factory_names uses for a
    processor file with no factory block).
    """
    messages = []
    for plugin_dir in sorted(glob.glob(os.path.join(plugins_dir, "*"))):
        if not os.path.isdir(plugin_dir):
            continue
        plugin_name = os.path.basename(plugin_dir)
        expected = "SEAM " + plugin_name.upper()
        for relative in METADATA_RELATIVE_PATHS:
            path = os.path.join(plugin_dir, relative)
            if not os.path.isfile(path):
                continue
            try:
                with open(path, "r", encoding="utf-8") as f:
                    text = f.read()
            except OSError as exc:
                messages.append(error(path, "cannot read file: %s" % exc))
                continue
            for match in NAME_PREFIX_RE.finditer(text):
                actual_name = match.group(1)
                if actual_name == plugin_name.upper():
                    continue
                line = text.count("\n", 0, match.start()) + 1
                messages.append(error(path, "line %d: name is %r, expected "
                                            "%r — the plugin name is written "
                                            "in four files and this is one "
                                            "of them"
                                      % (line, "SEAM " + actual_name,
                                         expected)))
    return messages


# Windows waiting for their photo in the room, as PENDING_SHOTS in
# doc/scripts/test-doc.sh: they are not warned while the photo is missing, and
# an entry that survives its photo is a warning, so the list cannot outlive it.
PENDING_SCREENSHOTS = set()


def check_screenshots(plugins_dir, pending=None):
    """Every plugin that ships a GUI shows a window in the README gallery.

    The four name rules above verify what a plugin's window *says*; nothing
    verified that the window was *photographed and shown*. It was left to the
    eye, and the eye let the gallery drift three times: six windows sat
    un-shown for a full development cycle, and two more (hilbert, ltglide) had
    never been photographed at all. This rule is that missing eye — the same
    two checks done by hand when the gallery was finally completed, now run by
    ctest.

    For each plugin directory that carries a .uidesc (an underscore-prefixed
    dir like _common or _template is infrastructure, not a plugin, and is
    skipped; a WIP dir with source but no .uidesc yet has no finished window
    to photograph and is skipped too), two facts are asserted:

      - docs/img/<name>.png exists, and
      - README.md references 'docs/img/<name>.png'.

    Both findings are WARN, not ERROR: a missing screenshot embarrasses the
    documentation, it does not ship a broken plugin, so the run still passes.
    The subject of the rule is the README gallery, so with no README.md there
    is no gallery to be incomplete and the rule is a silent no-op — which is
    also what keeps it out of the way of the synthetic single-plugin trees the
    whole-suite tests build.
    """
    if pending is None:
        pending = PENDING_SCREENSHOTS
    repo_root = os.path.dirname(plugins_dir)
    readme_path = os.path.join(repo_root, "README.md")
    if not os.path.isfile(readme_path):
        return []
    try:
        with open(readme_path, "r", encoding="utf-8") as f:
            readme = f.read()
    except OSError as exc:
        return [error(readme_path, "cannot read file: %s" % exc)]

    messages = []
    for plugin_dir in sorted(glob.glob(os.path.join(plugins_dir, "*"))):
        name = os.path.basename(plugin_dir)
        if not os.path.isdir(plugin_dir) or name.startswith("_"):
            continue
        if not glob.glob(os.path.join(plugin_dir, "resource", "*.uidesc")):
            continue                            # no finished window yet
        relative = "docs/img/%s.png" % name
        if name in pending:
            if os.path.isfile(os.path.join(repo_root, relative)):
                messages.append(warn(readme_path, "%s is pending a screenshot but %s "
                                                  "exists: drop it from PENDING_SCREENSHOTS"
                                                  % (name, relative)))
            continue
        if not os.path.isfile(os.path.join(repo_root, relative)):
            messages.append(warn(readme_path, "%s ships a GUI but there is no "
                                              "screenshot at %s" % (name, relative)))
        if relative not in readme:
            messages.append(warn(readme_path, "%s screenshot %s is not shown in "
                                              "the README gallery" % (name, relative)))
    return messages


def check_file(path):
    """Run every rule over one .uidesc and return all messages."""
    plugin_name = os.path.basename(os.path.dirname(os.path.dirname(path)))
    root, errors = parse_uidesc(path)
    if root is None:
        return errors                      # nothing else is meaningful
    errors += check_title(root, plugin_name, path)
    errors += check_palette(root, path)
    errors += check_no_textdim(root, path)
    errors += check_font_colors(root, path)
    errors += check_value_bar_direction(root, path)
    errors += check_zone_order(root, path)
    return errors


def main(argv):
    """Lint the named .uidesc files, or the whole suite when given none.

    The five whole-suite sweeps — the forbidden colour name, the editor class, the factory
    display name, the CMakeLists.txt/version.h metadata names, and the
    README screenshot gallery — run in whole-suite mode only: asking about
    one .uidesc is asking about that document, and answering with findings
    from a source tree the caller never named would be surprising.

    The count in the summary line is .uidesc documents; the error and warning
    counts are messages, and one defect can raise several of them.
    """
    plugins_dir = os.path.join(REPO_ROOT, "plugins")
    whole_suite = not argv[1:]
    paths = argv[1:] or sorted(
        glob.glob(os.path.join(plugins_dir, "*", "resource", "*.uidesc")))
    if not paths:
        print("no .uidesc files found under plugins/*/resource/", file=sys.stderr)
        return 1
    messages = []
    for path in paths:
        messages += check_file(path)
    if whole_suite:
        messages += check_source_colors(plugins_dir)
        messages += check_fixed_editor(plugins_dir)
        messages += check_factory_names(plugins_dir)
        messages += check_metadata_names(plugins_dir)
        messages += check_screenshots(plugins_dir)
    for message in messages:
        print(message)
    failed = [m for m in messages if m.level == ERROR]
    print("checked %d file(s): %d error(s), %d warning(s)"
          % (len(paths), len(failed), len(messages) - len(failed)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
