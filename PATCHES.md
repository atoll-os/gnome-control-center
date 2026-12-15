# Patches

GNOME Settings 51.1 plus the branches below, merged into `atoll-51`.

| Branch | What | Why | Upstreamable? |
|---|---|---|---|
| `change-pin` | The Users panel's password dialog changes the user's own PIN or password through Atoll's `atoll-set-own-password` (via pkexec) and `atoll-keyring-rekey`, accepts a 4 to 12 digit PIN, and shows helper errors. Without `/usr/libexec/atoll-set-own-password` it behaves as upstream. | `passwd` refuses a four-digit PIN, and Atoll's lock screen unlocks with one. | No: it depends on Atoll's helpers. |
| `haptic-strength` | The Sound panel has a "Vibration" group with a slider for the strength of the vibration, in per cent. It writes feedbackd's `max-haptic-strength` (0…1) and shows only where feedbackd's schema is installed, so a desktop without feedbackd is as upstream. | The phone's motor is driven through feedbackd, and without a setting for it the ticks, the calls and the alarms all vibrate with the same, unchangeable strength. | Maybe: feedbackd is freedesktop's, and upstream GNOME Settings has no row for it yet. A row of its own in a "Feedback" panel would be the better shape. |
