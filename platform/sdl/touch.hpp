// SPDX-License-Identifier: GPL-3.0-or-later
// Touch gestures to the game's mouse (Scout1248, iOS brief step 3). The host
// feeds finger events in game pixels with their time; the gestures come out as
// the mouse and wheel input the game already takes:
//   tap                         left click
//   swipe over the map          map pan (ra2_native_scroll_map)
//   swipe over the sidebar      mouse wheel (the sidebar scroll)
//   hold ~400 ms, then drag     left button held: a selection box
//   hold ~400 ms on the map, release without moving   right click
//   hold ~400 ms on the sidebar (a cameo)              right click at once
//   hold ~400 ms on a command-bar team button          right click, then left click: the team
//                               becomes the selection (the bar's right click disbands the team and
//                               its click on an empty team assigns the selection; lane Y15)
//   two-finger tap              right click (forgiving: a one-finger tap's click waits
//                               100 ms for a second finger; Scout1274)
// No SDL here: platform/sdl/host.cpp converts SDL's finger events.
#pragma once
#include <stdint.h>

namespace touch {

struct Output {
    void (*move)(float x, float y);                        // the pointer moves (no button change)
    void (*button)(int button, bool down, float x, float y);   // 0 left, 1 right
    void (*pan)(float dx, float dy, float x, float y);    // view moves by dx, dy game pixels
    void (*wheel)(int notches, float x, float y);         // + up, - down (120 each)
    void (*zoom)(float scale, float wx, float wy);        // a pinch's step about its middle (window points; lane C16)
    int (*team_button)(float x, float y);                 // the command-bar team button (1-3) there, else 0 (lane Y15)
};

// Pinch zoom (lane C16): two fingers whose span changes become a pinch while this is on (the
// host's Zoom gestures, in play): it zooms only, never pans or clicks. Each finger's window point
// (points) is given beside its game pixel: the pinch's span and middle are read from the window
// points (stable across the zoom the pinch makes), and only the anchor is mapped to the game.
void set_pinch(bool on);
void set_window_point(float wx, float wy);

// Tunables from the Enhancements Controls section (host.cpp): timings, sensitivity and
// what a two-finger tap means.
struct Config {
    int hold_ms = 450;              // a finger held still this long is a hold
    int selection_hold_ms = 250;    // a drag after this long is a band box, not a pan
    int slop = 10;                  // movement (game pixels) that makes a touch a drag
    int two_finger_tap_ms = 300;     // both fingers down, still, this short: a two-finger tap
    bool two_finger_tap_clicks = true;   // ...and it is a right click (else nothing)
    bool edge_scroll = true;         // the pointer may reach the picture's edge (edge scrolling)
    int pan_speed = 100;            // percent: the map's movement per finger movement
};
void set_config(Config const &config);
// Optional haptic feedback (milliseconds) when a held tap fires or two fingers tap.
void set_haptic(void (*haptic)(int milliseconds));

// A menu is shown (the top dialog is a RA2 menu, not the battlefield): a held finger stays
// a tap there (a slow tap on a button is still a left click), while in play a hold is the
// right click / band box gesture.
void set_menu(bool on);

// A new dialog is another screen: a tap that began in the previous one makes no click, and
// neither does a tap in the first kDialogGuardMs after the change (no click-through between
// menus). A tap at the same spot just after a menu click is dropped too, for longer across a
// change than on one screen (a page switch may keep the dialog). now_ms is the host's clock
// when the top dialog changed.
void set_generation(uint64_t generation, uint64_t now_ms = 0);
void reset(Output const &out);      // drop the gesture in progress (a band box is released)

// A queued pointer event's menu binding (B: no click-through): the menu generation and the
// control under the finger when it was made. A press may be delivered only while both still
// hold - a press made on the old screen would click whatever button is now in its place.
// Releases always may (a press made before may have been delivered; one with no press is
// harmless). The host tags its queue with this and checks it at delivery.
struct MenuBinding {
    bool menu = false;
    uint64_t generation = 0;
    int control = 0;
};
inline bool press_may_deliver(MenuBinding const &made, bool button, bool down,
                              uint64_t generation, int control)
{
    if (!made.menu || !button || !down) return true;
    return made.generation == generation && made.control == control;
}

// The game picture's size in game pixels and the sidebar's left edge (no sidebar: <= 0).
void set_screen(int width, int height, int sidebar_x);
void finger_down(uint64_t id, float x, float y, uint64_t ms, Output const &out);
void finger_move(uint64_t id, float x, float y, uint64_t ms, Output const &out);
void finger_up(uint64_t id, float x, float y, uint64_t ms, Output const &out);
// The system took the touch (back-swipe, notification pull): a pending tap or hold
// makes no click; a band box already pressed is released where it is.
void finger_cancel(uint64_t id, float x, float y, uint64_t ms, Output const &out);
// Called often (every event pump): a finger held still long enough becomes a hold.
void tick(uint64_t ms, Output const &out);
// Fingers are down (the host keeps the pointer where the gesture left it).
bool active();
// The fingers the gestures hold as down (ids), and dropping one whose lift never came
// (the host compares them with SDL's own list; Scout1274).
int finger_list(uint64_t *ids, int max);
void forget_finger(uint64_t id, uint64_t ms, Output const &out);

}  // namespace touch
