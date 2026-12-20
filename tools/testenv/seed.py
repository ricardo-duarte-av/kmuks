#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Seeds the test homeserver: rooms, a space, a DM and messages from @bob, joined by @alice via gomuks."""
import json
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

HS, GMX, TOKEN = sys.argv[1], sys.argv[2], sys.argv[3]
txn = 0


def req(method, url, body=None, headers=None):
    data = json.dumps(body).encode() if body is not None else None
    r = urllib.request.Request(url, data=data, method=method, headers={"Content-Type": "application/json", **(headers or {})})
    for _ in range(20):
        try:
            with urllib.request.urlopen(r) as resp:
                text = resp.read()
                return json.loads(text) if text else None
        except urllib.error.HTTPError as e:
            if e.code != 429:
                raise RuntimeError(f"{method} {url}: {e.code} {e.read()[:300]!r}") from None
            time.sleep(json.loads(e.read() or b"{}").get("retry_after_ms", 1000) / 1000)
    raise RuntimeError(f"{method} {url}: still rate limited")


login = req("POST", f"{HS}/_matrix/client/v3/login",
            {"type": "m.login.password", "identifier": {"type": "m.id.user", "user": "bob"}, "password": "bobpass"})
BOB = {"Authorization": "Bearer " + login["access_token"]}


def mx(method, path, body=None):
    return req(method, f"{HS}/_matrix/client/v3{path}", body, BOB)


def gomuks(command, data):
    return req("POST", f"{GMX}/_gomuks/exec/{command}", data, {"Cookie": f"gomuks_auth={TOKEN}"})


def send(room, content, etype="m.room.message"):
    global txn
    txn += 1
    q = urllib.parse.quote
    return mx("PUT", f"/rooms/{q(room)}/send/{etype}/seed{time.time_ns()}{txn}", content)["event_id"]


def text(room, body, html=None, **extra):
    content = {"msgtype": "m.text", "body": body, **extra}
    if html:
        content.update(format="org.matrix.custom.html", formatted_body=html)
    return send(room, content)


def create(name, topic=None, invite=True, **extra):
    body = {"name": name, "preset": "private_chat", **extra}
    if topic:
        body["topic"] = topic
    if invite:
        body["invite"] = ["@alice:localhost"]
    return mx("POST", "/createRoom", body)["room_id"]


general = create("General", "Talk about anything")
text(general, "Hello Alice! Welcome to the test server.")
first = text(general, "This message has **bold** and _italic_ text",
             "This message has <strong>bold</strong> and <em>italic</em> text")
text(general, "A link: https://matrix.org and some `inline code`",
     'A link: <a href="https://matrix.org">https://matrix.org</a> and some <code>inline code</code>')
text(general, "> quoted\n\nreply to the quote", "<blockquote>quoted</blockquote><p>reply to the quote</p>")
reply = text(general, "This is a reply", **{"m.relates_to": {"m.in_reply_to": {"event_id": first}}})
send(general, {"m.relates_to": {"rel_type": "m.annotation", "event_id": first, "key": "👍"}}, "m.reaction")
edited = text(general, "This message will be edited")
text(general, "* This message was edited", **{
    "m.new_content": {"msgtype": "m.text", "body": "This message was edited"},
    "m.relates_to": {"rel_type": "m.replace", "event_id": edited}})
text(general, "🎉")

history = create("Long history", "Many messages, for pagination")
for i in range(1, 301):
    text(history, f"Message number {i}")

dm = mx("POST", "/createRoom", {"preset": "trusted_private_chat", "is_direct": True,
                                "invite": ["@alice:localhost"]})["room_id"]
text(dm, "Hey, this is a direct message")

space = create("Test space", "A space with rooms", creation_content={"type": "m.space"})
for name in ("Space room one", "Space room two"):
    child = create(name)
    mx("PUT", f"/rooms/{urllib.parse.quote(space)}/state/m.space.child/{urllib.parse.quote(child)}",
       {"via": ["localhost"]})
    mx("PUT", f"/rooms/{urllib.parse.quote(child)}/state/m.space.parent/{urllib.parse.quote(space)}",
       {"via": ["localhost"], "canonical": True})
    text(child, f"Welcome to {name}")

for i in range(1, 21):
    room = create(f"Filler room {i:02d}")
    text(room, f"Filler message in room {i}")

invite_only = create("Pending invite", "Alice has not joined this one")
text(invite_only, "You were invited here")

# Alice accepts every invite except the last one, through gomuks.
time.sleep(2)
for room in [general, history, dm, space] + [r for r in mx("GET", "/joined_rooms")["joined_rooms"]
                                            if r not in (general, history, dm, space, invite_only)]:
    gomuks("join_room", {"room_id_or_alias": room, "via": ["localhost"], "from_invite": True})
if True:
    # Mark the DM as such in Alice's account data via gomuks.
    gomuks("set_account_data", {"type": "m.direct", "content": {"@bob:localhost": [dm]}})
print(f"seeded: general={general} history={history} dm={dm} space={space}")
