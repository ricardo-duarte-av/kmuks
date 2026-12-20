#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Drive a running kmuks through AT-SPI accessibility, for manual and scripted UI checks.

Start kmuks with QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1, then:
    a11y.py dump                      print the accessible tree
    a11y.py set "<name>" "<text>"     put text in the editable element with that name
    a11y.py press "<name>"            activate the first button/element with that name
    a11y.py find "<text>"             list elements whose name contains text
"""
import os
import sys
import time

RETRIES = 10

import gi

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi  # noqa: E402

# A11Y_APP drives another application, such as the portal's file dialog (xdg-desktop-portal-kde).
APP = os.environ.get("A11Y_APP", "kmuks")


# A11Y_PGID picks one instance when several run (a development build beside the user's own).
PGID = os.environ.get("A11Y_PGID")


def in_group(node):
    if not PGID:
        return True
    try:
        return os.getpgid(node.get_process_id()) == int(PGID)
    except (OSError, ValueError):
        return False


def app():
    desktop = Atspi.get_desktop(0)
    for i in range(desktop.get_child_count()):
        child = desktop.get_child_at_index(i)
        if child and child.get_name() == APP and in_group(child):
            # Qt doesn't announce every delegate a ListView creates: never trust a cached tree.
            child.set_cache_mask(Atspi.Cache.NONE)
            return child
    sys.exit(f"{APP} is not running (or accessibility is off)")


def walk(node, depth=0):
    yield node, depth
    try:
        count = node.get_child_count()
    except Exception:
        return
    for i in range(count):
        child = node.get_child_at_index(i)
        if child is not None:
            yield from walk(child, depth + 1)


def describe(node):
    try:
        states = node.get_state_set()
        flags = [s for s, st in (("focused", Atspi.StateType.FOCUSED), ("disabled", None)) if st and states.contains(st)]
        if not states.contains(Atspi.StateType.ENABLED):
            flags.append("disabled")
        if not states.contains(Atspi.StateType.SHOWING):
            flags.append("hidden")
        text = ""
        iface = node.get_text_iface()
        if iface:
            text = Atspi.Text.get_text(iface, 0, min(Atspi.Text.get_character_count(iface), 80))
        return f"[{node.get_role_name()}] {node.get_name()!r}" + (f" text={text!r}" if text else "") + (f" {flags}" if flags else "")
    except Exception as e:  # noqa: BLE001
        return f"<{e}>"


def matches(node, name, showing=True):
    """Matches by accessible name, or by role with "role:<role name>" (e.g. "role:password text").

    Only elements on screen, unless showing is False: Qt is slow to report delegates as showing."""
    try:
        if name.startswith("role:"):
            if node.get_role_name() != name[5:]:
                return False
        elif node.get_name() != name:
            return False
        return not showing or node.get_state_set().contains(Atspi.StateType.SHOWING)
    except Exception:
        return False


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else "dump"
    root = app()
    if cmd == "dump":
        for node, depth in walk(root):
            try:
                if not node.get_state_set().contains(Atspi.StateType.SHOWING) and depth > 2:
                    continue
            except Exception:
                continue
            print("  " * depth + describe(node))
    elif cmd == "find":
        for node, depth in walk(root):
            try:
                if sys.argv[2].lower() in (node.get_name() or "").lower():
                    print(describe(node))
            except Exception:
                pass
    elif cmd == "set":
        # Retried for a while: delegates and pages appear asynchronously.
        for _ in range(RETRIES):
            for node, _ in walk(root):
                if matches(node, sys.argv[2]) and node.get_editable_text_iface():
                    iface = node.get_editable_text_iface()
                    Atspi.EditableText.set_text_contents(iface, sys.argv[3])
                    return
            # Fields without an accessible name of their own (as in Kirigami Addons' password
            # delegate): the unnamed editable next to a label with that name.
            for node, _ in walk(root):
                try:
                    if node.get_role() != Atspi.Role.LABEL or not matches(node, sys.argv[2], showing=False):
                        continue
                    parent = node.get_parent()
                    for i in range(parent.get_child_count()):
                        sibling = parent.get_child_at_index(i)
                        if sibling and not sibling.get_name() and sibling.get_editable_text_iface():
                            Atspi.EditableText.set_text_contents(sibling.get_editable_text_iface(), sys.argv[3])
                            return
                except Exception:
                    continue
            time.sleep(0.5)
            root.clear_cache()
        sys.exit(f"no editable element named {sys.argv[2]!r}")
    elif cmd == "press":
        for attempt in range(RETRIES):
            for node, _ in walk(root):
                if matches(node, sys.argv[2], showing=attempt < RETRIES - 1):
                    action = node.get_action_iface()
                    if action and Atspi.Action.get_n_actions(action) > 0:
                        Atspi.Action.do_action(action, 0)
                        return
            time.sleep(0.5)
            root.clear_cache()
        sys.exit(f"no actionable element named {sys.argv[2]!r}")
    else:
        sys.exit(__doc__)


main()
