# Hold-tap resolver host tests

`src/behavior_hold_tap_qmk.c` is the hold-tap resolver linked into the central
firmware (ZMK v0.3.0 plus a release-based `quick-tap-ms`). These tests compile
that file itself and run it on a mocked platform. `scripts/test-host.sh` runs
them.

```sh
ZMK_APP=/path/to/zmk/app scripts/test-hold-tap.sh
```

Three parts:

1. **Cases** (`--list`): ordinary taps/holds with the shipped configuration,
   and the quick-tap repeat. Each case runs in a fresh process.
2. **Fuzz, quick tap enabled**: random press/release sequences over all fixture
   keys; afterwards nothing may be held and the resolver must not have logged
   an error. `HOLD_TAP_FUZZ_SEEDS` sets the number of sequences (default 500).
3. **Differential, quick tap disabled** (needs `ZMK_APP`): the same harness is
   compiled a second time around the upstream `behavior_hold_tap.c`. For every
   random sequence both must deliver the same events at the same times. This
   is the check that ordinary tap/hold resolution is untouched; it is skipped,
   with a message, when `ZMK_APP` is not set.

There is **no copy of the resolver algorithm** in the tests. The production
driver API, listener, capture/replay array and timer handler execute.

## Platform model

- Every physical position event goes through `behavior_hold_tap_listener`
  **before** the fake keymap can invoke the binding.
- Fake `kp` emits a keycode event back through that same listener. Only events
  that bubble reach the held-key sink; modifier releases can therefore be
  captured and replayed. Fake `mo` records momentary layer state.
- `ZMK_EVENT_RAISE_AT` re-enters the listener synchronously, matching the ZMK
  event manager. Captured events retain their original timestamps.
- A deterministic delayable-work scheduler executes the real timer handler at
  scheduled deadlines. Zero/overdue delays queue work; scheduling never invokes
  handlers inline. Explicit scheduler advances run eligible work; `k_msleep`
  advances time only, never recursively dispatching the same system workqueue.
  Backlog tests pause work and deliver original event timestamps at a later
  processing uptime. Cancellation removes delayed/queued work and returns the
  remaining Zephyr busy-bit mask, not `-EINPROGRESS`. The queued-cancel case
  checks cleanup and slot reuse; it does not claim to reproduce a runtime race.
- Tests assert ordered child output events, actual held key/modifier/layer state,
  absence of early releases or extra key presses, and complete cleanup after a
  final timer drain. Errors logged by the real resolver fail the case.
- Devicetree generation and Studio metadata are not modeled. Fixtures use the
  values of the shipped nodes: `mt` hold-preferred, tapping term 200 ms,
  quick-tap 200 ms; `lt` tap-preferred, 200 ms, quick tap disabled. `lt-quick`
  (tap-preferred with quick-tap 200 ms) is not in the firmware; it covers a
  Layer-Tap with the repeat enabled and the interrupted-tap rule, which
  hold-preferred cannot reach.

The generated empty include files live in `build/hold-tap-tests/stubs`, separate
from the existing `tests/host/stubs`. `host_platform.h` supplies only the required
ABI. The C compiler uses `-Wall -Wextra -Werror`; two upstream warning categories
are suppressed only around the production include.

## Timing expectations

- A short isolated press emits a tap press/release; a held isolated press selects
  the modifier at 200 ms, not before. Another key pressed inside the term selects
  the modifier immediately (hold-preferred). A release at 199 or exactly 200 ms
  without the timer having run is a tap, at 201 ms the hold: upstream's boundary.
- After an uninterrupted tap, a re-press **0 or 199 ms after the release** holds
  the tap key at once. **200 or 201 ms** does not qualify and resolves to the
  hold at the next tapping-term deadline. The first tap in these cases lasts
  180 ms, which separates release-to-press from press-to-press time.
- A quick-repeat tap key stays held for more than one second, across its timer
  deadline, until the physical release. This is a held HID state; the host
  produces the repeats.
- Short taps chain. A repeat held for the tapping term or longer does not arm
  the next press, and neither does a tap released exactly at the term.
- A key-down of any other key between the two presses cancels the repeat,
  modifiers and other hold-taps included. A press that became the modifier, or
  a tap during which another key was pressed, does not arm it. A key that was
  already held, another Mod-Tap being released in between, and a key pressed
  while the repeat is already down change nothing.
- Mod-Tap and Layer-Tap share the resolver and capture queue; overlaps in both
  orders are checked, including a Mod-Tap buffered behind an undecided Layer-Tap.
- Delayed input is judged by event time, not by the time the handler ran, for
  the release gap and for the tapping term.
- Layer-Tap without `quick-tap-ms` never repeats and keeps its exact timer.

## Diagnostics and sanitizer runs

```sh
# List or rerun one compiled case:
build/hold-tap-tests/test_hold_tap --list
HOLD_TAP_TRACE=1 build/hold-tap-tests/test_hold_tap buffered_mt_repeat_199

# Rebuild/run under AddressSanitizer + UndefinedBehaviorSanitizer:
HOLD_TAP_CFLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer' \
  scripts/test-hold-tap.sh

# Also compile the production split-source fields:
HOLD_TAP_CFLAGS='-DCONFIG_ZMK_SPLIT=1' scripts/test-hold-tap.sh
```

**Limits:** These are mocked-platform tests executing real C, not Zephyr
integration tests or real-device tests. They do not establish scanner/split
transport behavior, true workqueue races, Bluetooth/USB report delivery, desktop
OS auto-repeat, Studio persistence, or that a particular firmware was flashed.
The fake keymap does not implement layer-dependent lookup or HID report packing.
