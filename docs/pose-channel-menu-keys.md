# MENU_KEY: the menu's two keys from the computer, on the pose channel

This page defines one addition to the pose channel `Sparky.StereoDroid.Pose.1`, the channel KRdp and the phones already speak for head tracking.
The channel itself (its envelope, HELLO, SELECT, POSE, the clock exchange and STATUS) is described in the public skill vr-to-3d, [Existing pose message](https://github.com/Sparky-OS/sparky-stereo-os/blob/dd86ec156437118957fe5615945ea69c262168e2/skills/vr-to-3d/references/tracked-phone-headset.md#existing-pose-message) (branch order762 of Sparky-OS/sparky-stereo-os; it moves to main when row 762 is accepted).
The phone side (iPhone, `ios/Session/PoseMenuKeys.hpp` and `ios/Session/Pose.cpp`) and a stand-in sender for tests (`ios/Tests/MenuKeyStandIn.hpp`) are built.
The Android arm and the computer's sender are built from this page.

## Why

Daniel's design (2026-12-19): the phone's on-screen menu is worked with two keys, volume up and volume down, "and we also must allow the user to do that with some combination from controllers keys".
A person playing a VR game on the computer holds a controller connected to the computer, not to the phone.
The computer renders the world; the phone presents the eyes and reports the head.
So the computer reads the combination on its controller and tells the phone which of the two keys went down and up.
The phone works its menu from those keys with the same rules as from its own buttons.

## Older peers

Nothing changes for a phone or a computer that does not have this addition.

- The addition is behind a capability bit.
  A phone offers it in HELLO; the computer chooses it in SELECT only when it was offered.
- Today's peers refuse a message of type 7:
  - KRdp's decoder treats it as an invalid pose message, and the session fails: `payloadValid` in KRdp's `Protocol.cpp` rejects type 7, and its `encode()` returns nothing for it. Both change with the computer's sender.
  - The phones' framers (iPhone 9fe392d8, Android `PoseWire`) fail the channel.

  So type 7 is sent only in a session whose SELECT chose the capability.
- KRdp already allows bits 0 to 3 in both capability fields and reads only bit 0.
  A HELLO with bit 1 set is accepted by KRdp today, and its SELECT stays 1.

## The capability

Bit 1 (value 2), `CapabilityMenuKeys`:

| Message | Field | Meaning of bit 1 |
|---|---|---|
| HELLO (phone to computer) | u64 at payload offset 16 | The phone takes MENU_KEY messages: it has the menu. It may offer the bit before its screen exists; nothing depends on more. |
| SELECT (computer to phone) | u64 at payload offset 32 | The computer will send MENU_KEY messages in this session. Set only when the HELLO offered it. |

Bit 0 keeps its meaning (head pose).
A phone with the menu accepts SELECT capabilities 1 or 3 and refuses anything else.
A phone without it accepts only 1, as today.
The menu keys come only with head pose: SELECT 2 alone is refused, because the menu belongs to the tracked mode.

A phone with the menu and no head sensor offers bit 1 alone: HELLO capabilities 2.
The phone says "no sensor" itself as it sends that HELLO.
The computer answers it exactly as it answers any HELLO without bit 0: KRdp +30 sends STATUS Error, reason NoSensor, at epoch 0, and closes the session.
SELECT 2 is never sent.
`pose-loopback-test` runs this against KRdp's own session code.

## The message

`MENU_KEY`, type 7, from the computer to the phone only.
It uses the channel's own 32-byte envelope, unchanged: "SDP1", u16 version 1, u16 type 7, u32 total length 40, u32 epoch, u64 sequence and u64 time.
All fields are little-endian.

| Payload offset | Size | Field | Values |
|---|---|---|---|
| 0 | u16 | key | 1 up (volume up), 2 down (volume down) |
| 2 | u16 | state | 0 released, 1 pressed, 2 cancelled |
| 4 | u32 | reserved | 0 |

Total length: 40 bytes (envelope 32, payload 8).
Example: down cancelled is the payload `02 00 02 00 00 00 00 00`.

- **Epoch:** the session's, the one SELECT gave.
- **Sequence:** the computer's one counter for this channel.
  It is shared with SELECT, CLOCK_REQUEST and STATUS and increases with every message.
  The phone refuses a sequence that does not increase, as it does for every message today.
- **Time:** the computer's clock when the key changed.
  It is information only: the phone times every press and hold from when the message arrives, on its own clock.
  The phone stamps each key when its pose client takes the message from the channel; that client's loop runs every 2 ms.

## The states

Each key starts released.
After that, a key alternates between pressed and one of released or cancelled.

- **Pressed:** the key went down.
- **Released:** the key went up.
  The phone decides whether it was a press or a hold from how long it was down.
- **Cancelled:** the key went up without a press or a hold.
  The computer sends it when the controller that held the key leaves the computer (unplugged, switched off, out of range).
  This is the same rule as for a controller paired with the phone: a controller that leaves mid-press makes no press.

Holds are not sent.
The phone counts a key held for 0.5 s as a hold while it is still down, as it does for its own buttons.
So the computer sends a key's state when it changes, and nothing else.

- **At once, one message per change.** A key change is sent when it happens, never held back or batched with another.
  The phone times presses and holds from each message's arrival, so two changes that arrive together are a press, however long the key was down.
- **Never two keys down at once.** While one key is pressed, the other's press is not sent.
  It is sent only if that key is still down after the first went up.
- **Every press is ended by the sender**: released, or cancelled when the controller leaves or is switched off.
  When the tracked session ends with a key down, nothing more is sent; the phone cancels that key itself.
- **No chatter.** The phone's queue takes 16 messages; one more before it has taken them fails the channel.
  A person's key changes never come near that, and an axis must not either: an axis counts as down past half its range and as up below a quarter of it, and a change shorter than 20 ms is not sent.

## What the menu does with the keys, on both phones

The Android arm and the iPhone arm follow the same rules here:

- **A cancelled key makes no action and leaves the menu where it is.** The menu's 5 s count as they were before that key went down.
- **A second key of the same input while one is held is not taken.** Neither its press nor its release does anything; the first key goes on. A key of another input meanwhile is not taken either.
- **The brightness stops at 1 %.** The next press up from there gives 10 %.

A key that stays down does not keep the menu up: once its hold acted, the menu closes 5 s after the hold, the key still down, and a release after a hold starts the 5 s again.

## What the phone refuses

The phone fails the channel with STATUS Error, reason InvalidMessage, as for any message the protocol does not allow, when it receives any of these:

- type 7 when it did not offer the capability, or when SELECT did not choose it;
- type 7 before SELECT, or under another epoch;
- a length other than 40;
- a key other than 1 or 2, a state other than 0, 1 or 2, or a reserved field that is not zero;
- a press of a key already pressed, or a release or cancel of a key not pressed.

When the channel ends with a key still pressed, the phone cancels that key itself.
No press and no hold come from a release that never arrived.

## The computer's side

- **The controller, the combination and the keys:** Daniel's words are "some combination from controllers keys".
  The phone's own controller uses the Menu button held with the pad's up or down (`osd::Controller`).
  The computer's choice of buttons is its own lane's.
  It must reach the person in plain words, and must not take a button a game needs without the person knowing.
- **The two keys:** they are the design's volume up and volume down, nothing else.
  The menu's rules are in `ios/Sources/OsdMenu.hpp`.
- **One controller at a time:** the computer follows the controller whose combination went down first, until both of its keys are up.
- **Before SELECT:** the computer sends nothing of this, and it sends nothing in a session where it did not choose the capability.
  No key is sent before SELECT, whatever the phone's screen shows.
- **On the phone, one way at a time:** the volume buttons, a controller paired with the phone and the computer's keys each have their own key state.
  The way whose key went down first works the menu until all its keys are up; a key of another way meanwhile is not taken, and the phone's log says so.
  A key of the computer's that the menu does not take is still valid on the channel (its release or cancel follows as usual); it only does nothing in the menu.

## Tests

- `pose-menu-key-test` checks the phone against these bytes:
  - offer and choice;
  - a computer without the keys (SELECT 1);
  - a phone without the menu (today's bytes);
  - every refusal;
  - the cancelled state;
  - the cancel at the channel's end.
- `pose-loopback-test` runs the phone against KRdp's own channel code, as it is and with the stand-in sender. It checks:
  - with KRdp alone, the phone offers and is not chosen, and the session is identical to today's;
  - with the stand-in, the keys reach the menu;
  - KRdp given a MENU_KEY refuses it and closes the session;
  - a phone with the menu and no head sensor sends HELLO 2, and KRdp answers STATUS and closes, with no SELECT.
- `osd-menu-test` checks the timing from arrival (a 0.6 s hold applied in one late pass is a hold; two changes arriving together are a press) and one way at a time.
- The rig row `rig-session --menu=message` (`check.py tracked-message`) works the whole menu from these messages.
