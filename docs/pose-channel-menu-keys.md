# MENU_KEY: the menu's two keys from the computer, on the pose channel

This page defines one addition to the pose channel `Sparky.StereoDroid.Pose.1`, the channel KRdp and the phones already speak for head tracking.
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
  - KRdp's decoder treats it as an invalid pose message, and the session fails.
  - The phones' framers (iPhone 9fe392d8, Android `PoseWire`) fail the channel.

  So type 7 is sent only in a session whose SELECT chose the capability.
- KRdp already allows bits 0 to 3 in both capability fields and reads only bit 0.
  A HELLO with bit 1 set is accepted by KRdp today, and its SELECT stays 1.

## The capability

Bit 1 (value 2), `CapabilityMenuKeys`:

| Message | Field | Meaning of bit 1 |
|---|---|---|
| HELLO (phone to computer) | u64 at payload offset 16 | The phone takes MENU_KEY messages: it has the menu and the menu is ready. |
| SELECT (computer to phone) | u64 at payload offset 32 | The computer will send MENU_KEY messages in this session. Set only when the HELLO offered it. |

Bit 0 keeps its meaning (head pose).
A phone with the menu accepts SELECT capabilities 1 or 3 and refuses anything else.
A phone without it accepts only 1, as today.
The menu keys come only with head pose: SELECT 2 alone is refused, because the menu belongs to the tracked mode.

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
  - KRdp given a MENU_KEY refuses it and closes the session.
- The rig row `rig-session --menu=message` (`check.py tracked-message`) works the whole menu from these messages.
