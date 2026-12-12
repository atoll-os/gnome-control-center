# Patches

GNOME Settings 51.1 plus the branches below, merged into `atoll-51`.

| Branch | What | Why | Upstreamable? |
|---|---|---|---|
| `change-pin` | The Users panel's password dialog changes the user's own PIN or password through Atoll's `atoll-set-own-password` (via pkexec) and `atoll-keyring-rekey`, accepts a 4 to 12 digit PIN, and shows helper errors. Without `/usr/libexec/atoll-set-own-password` it behaves as upstream. | `passwd` refuses a four-digit PIN, and Atoll's lock screen unlocks with one. | No: it depends on Atoll's helpers. |
