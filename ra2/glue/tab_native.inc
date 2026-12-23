// SPDX-License-Identifier: GPL-3.0-or-later
// ---------------------------------------------------------------------------------------------
// NATIVE (lane P8, branch ports-on-rebuild): appended to the generated tab unit (fixups.json "append").
// NOT original code; never part of an exact build.
//
// The touch host's question (platform/sdl/host.cpp ra2_native_team_button_at; main's native/link/team_button_hook.cpp,
// lane Y15): which command-bar team button (1-3) is under a game pixel, else 0. A hold there sets the team
// (platform/sdl/touch.cpp): the bar's own buttons, TabClass::Get_Button for the Team01..Team03 commands, while the bar is
// open (IsThumbActive).
// ---------------------------------------------------------------------------------------------
extern "C" int ra2_native_team_button_at(int x, int y)
{
	if (!Map.IsThumbActive) return 0;
	int const commands[3] = { TabClass::Team01Command, TabClass::Team02Command, TabClass::Team03Command };
	for (int i = 0; i < 3; i++) {
		if (commands[i] < 0) continue;
		ShapeButtonClass * button = TabClass::Get_Button(commands[i]);
		if (button && button->Is_Enabled() && x >= button->X && x < button->X + button->Width &&
			y >= button->Y && y < button->Y + button->Height) {
			return TabClass::Team_Number(commands[i]);
		}
	}
	return 0;
}

// Lane P108: the touch host's command-bar snap (platform/sdl/host.cpp touch_snap): the rectangles (X, Y, Width,
// Height in game pixels, four ints each) of the bar's buttons a click can reach now: the commands' buttons
// (TabClass::Get_Button) in the gadget list (Show_Buttons puts them there while the bar is open; a greyed one is
// listed too, so a tap beside it is not sent to its neighbour) and the thumb shown (ThumbOpenButton on the open bar,
// ThumbClosedButton on the closed one). Returns how many were written (at most max).
static bool Tab_In_Gadget_List(GadgetClass const * gadget)
{
	for (GadgetClass * g = GScreenClass::Buttons; g != NULL; g = (GadgetClass *)g->Get_Next()) {
		if (g == gadget) return true;
	}
	return false;
}
extern "C" int ra2_native_command_bar_buttons(int * rects, int max)
{
	ShapeButtonClass * found[TabClass::COMMAND_COUNT + 1];
	int count = 0;
	if (Map.IsThumbActive) {
		for (int command = 0; command < TabClass::COMMAND_COUNT; command++) {
			ShapeButtonClass * button = TabClass::Get_Button(command);
			bool twice = false;
			for (int k = 0; k < count; k++) twice = twice || found[k] == button;
			if (button != NULL && !twice && Tab_In_Gadget_List(button)) found[count++] = button;
		}
	}
	ShapeButtonClass * thumb = Map.IsThumbActive ? &TabClass::ThumbOpenButton : &TabClass::ThumbClosedButton;
	if (Tab_In_Gadget_List(thumb)) found[count++] = thumb;
	int n = 0;
	for (; n < count && n < max; n++) {
		rects[4 * n + 0] = found[n]->X;
		rects[4 * n + 1] = found[n]->Y;
		rects[4 * n + 2] = found[n]->Width;
		rects[4 * n + 3] = found[n]->Height;
	}
	return n;
}

// The mobile rail uses the same group commands as the game's keyboard:
//   a tap:  an empty group takes the selection, else select it, else centre;
//   a hold: adds the selection to the group, or clears the group.
#include "_tactica.h"
#include "tactical.h"
#include "techno.h"
#include "house.h"
#include "session.h"

void __fastcall Group_Assign(int group);
void __fastcall Group_Clear(int group);
void __fastcall Group_Reselect(int group);
void __fastcall Group_Select(int group);
int __fastcall Group_Count(int group);
bool __fastcall Group_Is_All_Selected(int group);

static bool ra2_group_owned(TechnoClass * techno)
{
    return techno && techno->House &&
           (Session.Type == GAME_NORMAL ? techno->House->IsPlayerControl : techno->House->Is_Player_Control());
}

// The selection joins the group; its present members stay (Group_Assign would
// drop them).
static void ra2_group_add(int group)
{
    for (int i = 0; i < Technos.Count(); ++i) {
        TechnoClass * techno = Technos[i];
        if (techno && !techno->IsInLimbo && techno->IsSelected && ra2_group_owned(techno))
            techno->Group = group - 1;
    }
}

extern "C" int ra2_native_control_group(int group, int action)
{
    if (group < 1 || group > 10 || !TacticalMap || IgnoreInput) return 0;
    if (action == 1) {
        if (Group_Is_All_Selected(group))
            ra2_group_add(group);
        else
            Group_Clear(group);
        return 1;
    }
    if (Group_Count(group) == 0) {
        Group_Assign(group);
    } else if (Group_Is_All_Selected(group)) {
        Group_Reselect(group);
    } else {
        Group_Select(group);
    }
    return 1;
}
