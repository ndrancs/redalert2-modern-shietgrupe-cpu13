# Mobile input and UX audit: pinch zoom and menu touch

Workstream: Agent 7 (mobile input & UX) of the RA2/YR Android port wave.
Base: `48acdc1` (detached worktree `agent/mobile-input`).

This is what was actually found, changed and run. It does not claim device
validation: the pinch's feel and the menu double tap on a phone still need the
physical device (section 8).

## 1. Root causes

### A. Pinch zoom

1. **The pinch was measured in game pixels, which the zoom changes.**
   `platform/sdl/touch.cpp` computed the two-finger span and midpoint from the
   fingers' *game* coordinates (`cx, x1`), while the zoom it emitted changed
   exactly those coordinates: zooming in by `z` divides the tactical pixel
   distance between the same two fingers by `z`. Each pinch event therefore
   changed the ruler it was measured with. The applied ratio is effectively the
   square root of the fingers' real ratio when the zoom keeps up (`ratio_old =
   ratio_window * z_old / z_new`, and `z_new ≈ z_old * ratio_old`, so
   `ratio_old ≈ sqrt(ratio_window)`), and the game-pixel midpoint moves with the
   viewport origin while the view is re-anchored - the anchor drift. The window
   points were already recorded (`set_window_point`) but only used for the
   emitted anchor.
2. **The incremental queue was lossy and frame-dependent.**
   `port/include/ra2port/zoom_steps.hpp` (`ZoomSteps` + `take_limited`) queued
   zoom samples, kept only the newest four (`kKeep`), applied at most 8% per
   frame, and dropped the rest. The result depended on the frame rate (a 60 Hz
   frame applies a different fraction of the gesture than a 30 Hz one), a fast
   pinch lost samples (the backlog is bounded by dropping), and a jump from a
   finger re-land was spread over many frames (delayed movement). The zoom was
   a *sequence of relative steps*, not a state.
3. **The queue's reversal rule could only act on queued samples.**
   `ZoomSteps::add` cleared the queue on a direction change, but the frame's
   partially applied sample stayed at the front with its old anchor and slew
   limit; the pending motion of the old direction was not dropped at once.

### B. In-game menu touch

4. **Pending pointer events were not bound to the menu screen.**
   `platform/sdl/host.cpp` keeps a `touch_queue` for the 40 ms pointer-settle
   wait (`kPointerSeenMs`). Entries were plain (button, down, x, y): a press
   made on the old menu could be delivered after the new menu opened, onto
   whatever control now sits under the point. The dialog generation existed
   (`dialog_generation`, bumped in the frame's update) and `touch::reset` was
   called on a change, but the queue itself was not scoped to it.
5. **The 350 ms new-dialog guard can be bypassed by the event clock.**
   `touch::emit_click` drops clicks in the first `kDialogGuardMs` after a
   change only when `last_event_ms >= generation_ms`. A tap whose SDL timestamp
   predates the host's observation of the change (the normal pending case)
   skips the guard.
6. **The same-spot click-through rule was too narrow for a double tap.**
   It covered 300 ms and 8 px. A double tap can be 300-500 ms and wobble more
   than 8 px, so the second tap (meant for the old button) clicked the new
   screen's button at the same place.

## 2. Changes

### A. Zoom (`platform/sdl/touch.cpp`, `touch.hpp`, `zoom_steps.hpp`, `yr/glue/yr_map_zoom.cpp`, `ra2/glue/zoom_native.inc`)

- **Stable coordinates.** The pinch's span, minimum spread, hysteresis and
  midpoint are read from the fingers' window points; the game coordinates are
  used only for the two-finger *pan* and for the two-finger-tap travel. Only
  the anchor goes to the game (`out.zoom(ratio, window_mid_x, window_mid_y)`),
  and `host.cpp map_anchor` maps it through the zoom region, the exact inverse
  of the draw transform. The emitted ratio is now the fingers' real ratio and
  the midpoint does not move when the zoom is applied.
- **Continuous target instead of a queue.** New `ra2port::ZoomTarget`
  (`zoom_steps.hpp`): a target zoom (the product of the pinch factors) and the
  zoom shown, advanced by

  `z' = target + (z - target) * exp(-dt / tau)`, `tau = 50 ms`

  with `dt` the elapsed time from `std::chrono::steady_clock` in the frame hook
  (`Yr_Map_Zoom_Frame` / `RB_Map_Zoom_Frame`, clamped to 0.25 s). The same time
  step gives the same zoom at 30, 60 or 120 Hz. No backlog, no dropped samples,
  no per-frame step.
- **Immediate reversal.** `ZoomTarget::add` sets the target back to the zoom
  shown before applying a factor of the opposite direction, so a reversal drops
  the pending motion at once instead of finishing the old direction.
- **No overshoot.** An exponential approach cannot pass its target; the
  remainder is snapped when under 0.1% (`kDone`).
- **Bounds preserved.** `zoom_min()` / `kZoomMax * render_scale` (0.5x-3x as
  seen, never below the tactical area) are applied to the target, and a target
  pinned at a bound settles instead of being retried every frame.
- **Less viewport work.** `apply_zoom_step` now predicts the view size that
  `Yr_Map_View`/`RB_Map_View` would make and calls `Set_View_Dimensions` only
  when it differs; otherwise it calls the view query once. The old code called
  the view query and then `Set_View_Dimensions` (which queries it again) on
  every size change, and queried it on every step.
- **Kept:** finger-midpoint anchoring, the 1x crossing (`show_ox = show_oy = 0`),
  sidebar positioning (`Yr_Sidebar_X` uses the tactical rectangle's edge), the
  command rail (hit-tested by the host before the battlefield, independent of
  the zoom), and the "Zoom gestures" switch (`ra2_enh_zoom_gestures` gates
  `touch::set_pinch` and `map_anchor`).

### B. Menu touch (`platform/sdl/touch.hpp`, `touch.cpp`, `host.cpp`)

- **Pending events are bound to their screen.** Each queued `TouchOut` carries
  a `touch::MenuBinding` (menu flag, dialog generation, control id under the
  finger, resolved through the same hit test the Win32 dispatch uses:
  `ra2port_window_at` + `GetDlgCtrlID`). At delivery,
  `touch::press_may_deliver` drops a *press* whose generation or control no
  longer matches. Releases are always delivered (the press before may have
  gone out; a release with no press is harmless - the capture is none), so a
  band box or held button can never be left stuck.
- **A menu transition cancels what is pending.** On a top-dialog change the
  host clears the queue, bumps the generation and then resets the gestures, so
  the band box's release is queued in the new generation and delivered.
- **Double tap across a menu.** The same-spot suppression now also covers
  300-500 ms and up to 20 px *when the menu screen changed since the last menu
  click* (a double tap). A second tap on the same screen keeps the old 300 ms /
  8 px rule, so pressing the same button twice deliberately still works.
- **No artificial delay was added.** The existing 40 ms pointer-settle wait is
  unchanged; the fix drops events instead of delaying them.

## 3. Reference comparison (RA2AndroidPort-private / IronHarbor)

The reference's `TouchGestures` already keeps its finger state in stable
logical (window) pixels: its span is `hypot` of logical coordinates, and the
game world is divided by `world_zoom` when hit-testing, never the other way.
It emits one `Zoom` event per span change (`dx` = span ratio in millionths,
`x, y` = the logical midpoint) and `main.cpp` applies it at once:

```
world_zoom_ = clamp(world_zoom_ * clamp(ratio, 0.8, 1.25), 0.75, max_world_zoom_for_output)
cx, cy = world point under the midpoint (captured before)
cam_.x = playfield_w_ / (2 * world_zoom_) - cx
cam_.y = kWinH / (2 * world_zoom_) - cy
```

What it does better than the port's old code:

- **Stable coordinates for the span** (adopted here).
- **Exact midpoint anchoring by solving the camera origin**, instead of an
  incremental step whose anchor is a game-pixel midpoint (the port's anchor
  math now gets stable window coordinates and a single continuous target;
  the per-step anchor solve in `apply_zoom_step` is kept).
- **A per-event ratio clamp** (0.8-1.25) so a replaced finger cannot slam the
  zoom (the port has the minimum-span rebase and the 0.25-4 ratio rebase, and
  now a smooth target instead of a hard clamp).
- **Rescaling the finger state on a window resize** (`rescale`). Not adopted:
  a rotation mid-gesture cancels touches on both platforms; noted as a gap.

What was not adopted: it has **no smoothing at all** - every event solves the
camera immediately, and many events per frame mean many full viewport
recalculations. The port needs the frame-rate-independent smoothing the task
asks for (a game frame can be 16-33 ms), which the reference does not provide.
The reference's hard per-event clamp also loses motion at the extremes (a 1.4
ratio is applied as 1.25), while the target keeps the exact product.

## 4. Measurements

Run by the host tests (section 5):

- **Frame-rate independence** (`ZoomTarget`, 2x sample, 200 ms): the same zoom at
  30, 60 and 120 Hz to within 1e-9, equal to
  `1 + (2 - 1) * (1 - exp(-0.2 / 0.05)) = 1.9817`.
- **No overshoot:** monotone approach, exactly 3.0x for a 3x target, pending
  cleared.
- **Reversal:** half-way to 2x, a 0.5x sample targets `current * 0.5` (not
  1.0) and the next frame's factor is below 1.
- **Window-coordinate pinch:** while the game-pixel span collapses from 140 to
  100 with the window span held at 140, no zoom event is emitted; a window span
  of 180 emits exactly 180/140 about window x 670. Before the change the same
  motion emitted the game-pixel ratios (the feedback above).
- **Old queue baseline (still tested):** bounded at `kKeep = 4`, 8% slew per
  frame, reversal clears the queue. Kept in `zoom_steps_test.cpp` as the
  recorded baseline.

## 5. What actually ran

MSYS2/UCRT64 g++ (C:\msys64\ucrt64\bin\g++.exe), from the worktree:

```
g++ -std=c++17 -Wall -Wextra -I platform/sdl -o touch_gestures_test.exe \
    tests/touch_gestures_test.cpp platform/sdl/touch.cpp
touch_gestures_test.exe
  -> touch gestures: all checks passed

g++ -std=c++17 -Wall -Wextra -o zoom_steps_test.exe tests/zoom_steps_test.cpp
zoom_steps_test.exe
  -> zoom steps: all checks passed
```

`python -m py_compile` on `tests/menu_touch_clickthrough.py`,
`tests/zoom_input.py` and `tests/touch_input.py`: no syntax errors.

**Not run here:** the Python harness tests (`zoom_input.py`,
`touch_input.py`, `menu_touch_clickthrough.py`) need an installed RA2/YR data
folder and game executable, which this worktree does not have (the only
fixtures on the machine are stub `.mix` files); the engine build of
`host.cpp`/`yr_map_zoom.cpp`/`zoom_native.inc` needs the full YR/RA2 tree with a
configured build and SDL3, neither of which is present locally; the Android
NDK compile of the host objects is not available in this worktree.

## 6. Tests added or updated

- `tests/touch_gestures_test.cpp`: window-point pinch (no zoom from game-pixel
  feedback, ratio and midpoint from window points), menu press binding, double
  tap across a menu change. The existing pinch tests now feed window points.
- `tests/zoom_steps_test.cpp`: `ZoomTarget` frame-rate independence, no
  overshoot, reversal, clamping, invalid samples; the `ZoomSteps` baseline kept.
- `tests/zoom_input.py`: the `steps` case now allows each gesture to settle
  (60 frames) before its mapcheck and reads the reached zoom from the mapcheck
  lines (the log has one line per frame now); the `pinch` case holds the fingers
  apart long enough that the zoom settles at any frame rate before checking the
  peak.
- `tests/menu_touch_clickthrough.py` (new): runs the main menu twice through
  the real touch pipeline, one tap vs. a double tap 400 ms apart, and requires
  the same dialog sequence. Needs the installed game (77 without it).

## 7. What is verified vs. what needs a device

Verified by the host tests above: the pinch measure is window-based, the zoom
target is frame-rate independent, bounded, reversal-immediate and
non-overshooting, and the menu press binding / double-tap suppression logic.

Needs the physical device (or an installed game + engine binary): the pinch's
feel and anchor on screen, the zoom bounds at 0.5x/3x, sidebar placement, unit
selection after zoom, the menu double tap end to end, list scrolling,
dropdowns, sliders, campaign selection and the pause menu, and the Android
build itself.

## 8. Integration requirements for the lead

1. Register `tests/menu_touch_clickthrough.py` in CMake/ctest and in the CI
   workflow (CMakeLists.txt and .github/workflows/android.yml are the lead's).
2. `ra2/glue/zoom_native.inc` was updated in this branch to the same
   `ZoomTarget` scheme as `yr/glue/yr_map_zoom.cpp`; if another agent owns that
   file, keep one of the two versions - the shared `zoom_steps.hpp` supports
   both (`ZoomSteps` remains for the baseline test).
3. No new engine seam was needed: the queue binding uses the existing
   `ra2port_window_at` and `GetDlgCtrlID` exports.
