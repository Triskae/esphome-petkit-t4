# Automatic cleaning decision

## Clean after every visit

Like the stock firmware, a cleaning is planned after every valid visit, whether the pet left waste or not. The waste weight is not looked at.

| Step | Behavior |
|---|---|
| Visit | `Pet Inside` on, then off |
| Valid visit | `Pet Inside` stayed on for at least 15 s (this includes its 5 s `delayed_off`); shorter visits are ignored, like the stock `PETIN TOO SHORT` |
| Pending clean | `Clean Pending` on for `Clean After`; restarted when `Approach` clears, and waits for the pet to leave if it is still in front or inside when the delay ends ([details](motion.md#fixed-pending-clean-dropped-when-a-pet-is-in-front)) |
| Cleaning | `Clean Times` cleanings, unless maintenance, `Tray Full`, `Block Movement` or an OTA prevents it |

Each repeat waits `Clean After` again, with `Clean Pending` on, before it starts.

### Fixed: one cleaning short with `Clean Times` above 1

`cleans_left` was spent when a cleaning was planned instead of when it started, so the repeat check (`cleans_left > 0`) failed one cleaning early: `Clean Times = N` gave N−1 cleanings followed by a pending clean that ended without cleaning, only leveling. Observed on 24 November 2026 with `Clean Times = 3`: two cleanings per visit, then a third `Clean Pending` that expired at 20:01 with no cleaning. `cleans_left` is now spent when `Clean` is turned on, so `Clean Times = N` gives N cleanings and no empty pending at the end.

## Why

The stock firmware decides once, when the pet leaves, from the visit alone (`FUN_4011fc14`): visit duration, auto-clean settings and mode, minimum pet weight, interval since the last cleaning and do-not-disturb hours. None of its branches compares the weight after the visit with the weight before it. Its weight reference keeps tracking slow changes and also absorbs the deposit some tens of seconds after the visit, which does not matter since the cleaning request already exists.

ESPHome used the residual weight instead, and kept it as an option until 0.12. In practice it caused problems: the residual drifts by tens of grams (it sat between -15 and -22 g after cleanings on 27 October 2026, hiding part of an 18 g deposit), and an unexplained +35 g step without a visit armed a cleaning. Decisions based on the visit avoid both.

Not ported from the stock decision: minimum interval between cleanings, do-not-disturb hours and the stock minimum pet weight (1.5 kg; `Pet Threshold` is used instead).

## Weight at rest

One scale weighs everything: litter, drum and waste bin. `Litter Mass` is that total with no pet inside, bin content included, and `Pet Weight` and `Pet Inside` are measured from it. It is taken again when a cleaning starts, when maintenance ends and on `Bin Emptied`, and by itself once the weight is stable, as stock does (`0x40120c35..0x40120d8c`), so emptying the bin needs no button:

| Weight, compared with the weight at rest | Taken again after | Stock |
|---|---|---|
| lower (bin removed or emptied), or less than 300 g higher | 18 s | 201 samples at 11.35/s |
| 300 g higher or more, below `Pet Threshold` (bin put back, litter added) | 308 s | 3501 samples |
| `Pet Inside` on, but the weight doesn't move (heavy bin put back, litter box lifted then put down) | 10 min | 600000 ms without a step of 80 g |

Stable means within 100 g of the start of the window, 80 g with `Pet Inside` on or in maintenance; stock compares successive samples, which a slow drift can pass. Nothing is counted with the cover open, the bin reported out, `Approach` on, the drum moving or not level, in maintenance, or with `MCU Link Lost` on (the last weight is frozen).

A pet inside must not become part of the weight at rest, or `Pet Inside` stays off and the drum may move with it. `Approach` alone can't tell: it only sees a pet at the entrance, and goes off once it sits inside. So:
- `Bin Emptied` leaves the weight at rest alone with `Approach` on, or with `Pet Inside` on unless the weight hasn't moved for 10 min, and says so on the display. If litter added with the drum tilted reads as a pet and keeps it from leveling, press it after these 10 min;
- a maintenance ended by its timeout first waits for 10 min without a move ([details](motion.md#maintenance-before--after));
- a refused `Maintenance` changes nothing.

Turning `Maintenance` off takes the weight at once, since the litter just added can't be told from a pet: check that no pet is inside.

A pet asleep for 10 min looks like a load too, for stock as well. So that case never plans a cleaning and drops the planned ones; the next visit plans one as usual.

Differences under 10 g are ignored. Stock takes any, but keeps its reference in RAM; here it is saved in flash.

Up to 0.12, `Waste Collected` was deduced from it (weight − litter mass) and turned `Tray Full` on above `Tray Capacity`. Litter added outside maintenance, or a drift of the scale, counted as waste, and the amount could be far off: on 20 December 2026 it read about 1.1 kg when emptying the bin removed 2.6 kg. `Waste Collected`, `Litter Discarded`, `Tray Capacity`, `Clean Threshold`, `Clean After Every Visit` and `All Litter Removed` are gone.

**After updating from 0.12 or earlier, press `Bin Emptied` once** with no pet inside: the saved litter mass doesn't include the bin content, which could otherwise read as a pet.

## Full waste bin

The stock firmware has no fill sensor: it infers a full bin when the waste flap fails to close at the end of a cleaning (`MOTO_DOOR_CLOSE timeout` → `clean WASTEBOX_FULL!`). This component does the same, and also blocks the drum.

| Entity | Meaning |
|---|---|
| `Tray Close Failed` (diagnostic) | result of the last flap close: on when the tray motor stopped before the closed position (status position ≠ 9); the first failure reopens and closes the flap again, the second one sets the full state |
| `Tray Full` | on when the flap failed to close (kept across reboots, cleared once the flap is seen closed, as stock) |
| `Bin Emptied` (button) | to press once the bin is back in place: takes the weight at rest again and clears the full state. The bin must be in place, the cover closed and no pet inside |

While `Tray Full` is on, no cleaning starts, automatic or manual. A cleaning already running can still resume after a pet interruption, so the drum is never left at dump. Leveling stays allowed.

Differences with the stock firmware:
- Stock reports the full bin (display, app) and doesn't block the next cleaning; here no cleaning starts while it is on. Both clear it once the flap is closed, so emptying the bin needs no button for this part:
  - at the end of a successful close command (stock: `40125970(15,0)` at `0x4011eff2`);
  - without any command, when the closed sensor (`Tray` off) stays on for 2 s: stock checks it on every pass of its driver loop (getter 11, `0x40126401..0x401264d7`). A flap left ajar by a failed close drops shut once the waste holding it is gone (seen on 28 October, below), which clears it.

  Neither firmware retries the close on a timer: no periodic close was found among the callers of the stock flap builder (`FUN_4011cc9c`). A close that pushes through the waste clears it too.
- A close interrupted by the cover, the bin removal or maintenance is not counted as a full bin.
- `Bin Emptied` is optional: it takes the weight at rest again at once instead of after the delays [above](#weight-at-rest), which are needed because removing the bin is not reported on every unit (`Bin` never changes on a T4-MAIN-V2.3).

Validated on hardware with an object blocking the flap (retry, then `Tray Full`, see [motion.md](motion.md#abnormal-stops)); not yet with a really full bin. Don't block the flap by hand to test it.
