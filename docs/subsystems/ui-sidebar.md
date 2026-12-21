# UI, Sidebar and Tooltips subsystem

Phobos pin `6878a4949cc54e19cf998b7b7656091779485d0f` (the portable reference is
`E:\RA2DEC\.reference\Phobos`). Ares reference `2bbe99de90dd6c4c72bf6d7f5cc3baa97b51b295`
is read-only BSD-4-Clause and is never merged here.

This audit covers the interface half of Phobos that this port has not touched yet:
`src/Ext/Sidebar` (18 sites), `src/Ext/Side/Hooks.SidebarGDIPositions.cpp` (7),
`src/Ext/Side/Body.cpp` (3), `src/Misc/Hooks.UI.cpp` (40), `src/Misc/PhobosToolTip.cpp` (10),
`src/Misc/MessageColumn.cpp` (6), `src/Misc/Hooks.MessageList.cpp` (4),
`src/Misc/Hooks.CSF.cpp` (4), `src/Misc/Hooks.PCX.cpp` (4),
`src/Misc/Hooks.BriefingText.cpp` (2), `src/Misc/Hooks.AlphaImage.cpp` (3),
`src/Misc/Selection.cpp` (8), `src/Misc/RetryDialog.cpp` (2) and
`src/Misc/TextInput.cpp` (3) - 114 hook/function-jump sites in all.

Cross-referenced but owned elsewhere: the per-superweapon `TabIndex` sidebar hooks
(`src/Ext/SWType/Hooks.cpp`) belong to the SWType subsystem, digital display drawing
inside the pips (`src/Ext/Techno/Hooks.Pips.cpp`, `Body.Visuals.cpp`) belongs to the
Techno visuals subsystem, and the message/tooltip strings live in `[CSF]`.

## What the port already has

- A complete native sidebar, power bar, radar and tooltip layout (`yr/glue/sidebar_native.inc`,
  `power_native.inc`, `radar_native.inc`, `cctooltip` engine source), with the port's own
  interface-size and map-zoom relayout (`yr/glue/yr_interface_size.cpp`,
  `yr/glue/yr_map_zoom.cpp`), and `ToolTip::Text` pointer-width fixes in `yr/fixups.json`.
- The extension foundation (`yr/glue/yr_ext.hpp`: typed INI vocabulary and named-type
  registries), the host side tables (`port/src/yr_ext_host.cpp`) and save block
  (`yr/glue/yr_ext_save.hpp`), but **no UI fields in them**: no `SideExt`, `SidebarExt`,
  `SWTypeExt.SuperWeaponSidebar_*`, `TechnoTypeExt.UIDescription`/`DigitalDisplay*` or
  `ScenarioExt` message/timer state.
- No Phobos interface feature is integrated. `phobos/feature-status.json` lists
  "Shield and AttachEffect UI (pips, tooltips, animation)" and
  "laser draw, animations, weapons beyond versus, superweapons, house/sidebar/tooltips, bug fixes"
  as `remaining`.

## Inherited from the engine or Ares (never duplicate)

| Behaviour | Owner | Note |
| --- | --- | --- |
| Cameo PCX, `CameoPCX=`/`AltCameoPCX=`, `SidebarPCX=`, `CameoPalette=`/`SidebarPalette=` | Ares (`src/ares_cameo.cpp`) | Phobos `Hooks.PCX.cpp` loads PCX surfaces for other purposes; it must not re-implement the cameo choice. |
| Unlimited cameos per tab (past `MAX_BUILDABLES`) | Ares (`src/ares_cameolist.cpp`) | The Phobos SW sidebar and `SortCameoByName` must cooperate with the overflow store. |
| `[Colors]` player colour list, `[<Side>] MessageTextColor=` and `ToolTipColor=` | Ares (`src/ares_ui.cpp`, `ares_sideui.cpp`) | `SkirmishUnlimitedColors` and `ToolTip.Background.Color` are Phobos additions on top; `MessageTextColor` is already inherited. |
| Super cameo readiness text, darken, click handling, money checks | Ares (`ares_swai.cpp`) | Phobos's SW sidebar draws its own buttons but must reuse these decisions. |
| Sidebar layout, `PowerClass`, `RadarClass`, `CCToolTip`, `Tactical::Render`/`DrawTimer`, `StringTable`, `MessageListClass` | Engine (`vendor/ra2-decomp`) | Anchors below; Phobos hooks edit them, so each edit is a fixup row. |
| Tooltip colour, background rectangle and map-zoom placement fixes | This port (`yr/fixups.json`, `yr/glue/yr_map_zoom.cpp`) | Phobos's tooltip background/anchoring extends this, not replaces it. |

## Feature groups

| Group | Upstream | Hooks | Engine anchor family | Shared seam it needs | Status |
| --- | --- | --- | --- | --- | --- |
| SB1 producing progress | `Ext/Sidebar/Hooks.cpp` | 3 | `SidebarClass::Init_For_House`, `DisposeOfArt`, `Draw_It` (`sidebar.cpp`) | `SidebarExt.TabProducingProgress`, sidebar fixups | unsupported: seam |
| SB2 centred pause menu | `Ext/Sidebar/Hooks.cpp` | 1 | `Layout_Sidebar_Art` (`txtlabel2.cpp`) | one rectangle fixup | unsupported: seam |
| SB3 SW sidebar + message column gadgets | `Ext/Sidebar/Hooks.cpp`, `SWSidebar/*` | 8 | `SidebarClass::Init_Clear/Init_IO`, `DisplayClass::ProcessClickCoords`, `GadgetClass::~GadgetClass`, `HouseClass::AI`, `StripClass::Recalc` | `SWSidebarClass`/`MessageColumnClass` host state and five sidebar/gadget fixups | unsupported: seam |
| SB4 SidebarExt state | `Ext/Sidebar/Body.cpp` | 6 | `SidebarClass` ctor/dtor/`Load`/`Save` (`sidebar.cpp`) | SidebarExt side table + save chunk | unsupported: seam |
| SB5 side GDI positions / radar offset | `Ext/Side`, `Hooks.SidebarGDIPositions.cpp` | 10 | `Prep_For_Side`, `RadarClass::Init_For_House`, `SidebarClass::FUN_006A5090/FUN_006A5130`, `PowerClass::Draw_It/Reposition_Sidebar` | `SideExt.Sidebar_GDIPositions`/`RadarOffsetFix` + layout fixups | unsupported: seam |
| SB6 sidebar counters / credits indicator | `Hooks.UI.cpp` | 3 | `CreditClass::Graphic_Logic`, `CreditClass::AI` (`credits.cpp`) | `SideExt` counter fields, `HouseExt` harvester counts, credits fixups | unsupported: seam (model host-tested) |
| SB7 cameo order / missing cameo | `Hooks.UI.cpp` | 7 | `SidebarClass::StripClass::SortsBefore`, `TechnoTypeClass::Read_INI`, `SuperWeaponTypeClass::Read_INI/Load` | `TechnoTypeExt.CameoPriority`, `SWTypeExt`, `RulesExt.MissingCameo`, `SideExt` | unsupported: seam |
| TT1 extended tooltips | `PhobosToolTip.cpp` | 3 | `StripClass::Help_Text`, `DisplayClass::Help_Text`, `CCToolTip::Draw` | `TechnoTypeExt/SWTypeExt.UIDescription`, tooltip fixups | unsupported: seam (text model host-tested) |
| TT2 tooltip background/anchoring | `PhobosToolTip.cpp` | 7 | `CCToolTip::Draw` | `SideExt.ToolTip_Background_*`, `CCToolTip` fixups | unsupported: seam (clamp model host-tested) |
| TT3 mission/super/blackout timer | `Hooks.UI.cpp` | 7 | `Tactical::Render`, `Tactical::DrawTimer` | `ScenarioExt.MissionTimer_*`, `SWTypeExt.ShowTimer_Percentage` | unsupported: seam (format model host-tested) |
| MC1 message column | `MessageColumn.cpp`, `Hooks.MessageList.cpp` | 10 | `GScreenClass::Render/Input`, `Game::MainLoop`, `MessageListClass::Input`, `Main_Loop_End` | `ScenarioExt.RecordMessages` + message-list fixups | unsupported: seam |
| CSF1 raw label values | `Hooks.CSF.cpp` | 4 | `StringTable::ReadFile/Unload/LoadString` (`uicmnds2.cpp`) | a raw-value side store | unsupported: seam |
| PCX1 PCX loading | `Hooks.PCX.cpp` | 4 | `SurfaceCacheClass::CachePCX`, `LoadProgressManager::Draw`, `StripClass::Draw_It` | PCX surface loading in the host | unsupported: seam |
| UI1 misc UI | `Hooks.UI.cpp` | 10 | `Create_Main_Window`, `MapPreviewClass`, `Tactical::Draw_Radial_Indicators`, `Multiplayer_Debug_Print`, `LoadProgressManager::Draw` | individual fixups | unsupported: seam |
| UI2 briefing | `Hooks.UI.cpp`, `Hooks.BriefingText.cpp` | 9 | `Start_Scenario`, `Main_Game`, `Main_Loop_End`, `Pause_Scenario`, `Do_Win`, `Restate_Mission_Dialog_Proc`, `BitText::DrawText`, `BitFont::UnLock` | `ScenarioExt.ShowBriefing`, `ThemeClass`, text-clip fixups | unsupported: seam |
| UI3 unlimited skirmish colours | `Hooks.UI.cpp` | 1 | `SessionClass::Color_Index_To_Scheme` (`session.cpp`) | Ares owns the same function (overlap below) | unsupported: Ares overlap |
| UI4 planning path visibility | `Hooks.UI.cpp` | 5 | `Planning_Redraw`, `Planning_Draw_All` (`planmgr.cpp`) | `ShowPlanningPath` fixups | unsupported: seam |
| AI1 alpha image | `Hooks.AlphaImage.cpp` | 2 | `ObjectClass::AI`, `ObjectClass::Unlimbo` | alpha-image fixups | unsupported: seam |
| SEL1 selection extensions | `Selection.cpp` | 8 | `DisplayClass::Mouse_Left_Release`, `Tactical::Select_Rubber_Band`, `FUN_00732950`, `Is_Named_Selectable` | selection state + `uicmnds` fixups | unsupported: seam |
| RD1 retry dialog | `RetryDialog.cpp` | 2 | `Do_Lose`, `LoadOptionsClass::Dialog` | dialog fixups | unsupported: seam |
| TI1 text input / IME | `TextInput.cpp` | 3 | `MessageListClass::Input`, `OwnerDraw::NewEditHandler`, `OwnerDraw::UpdateIMECompositionString` | input fixups | unsupported: seam |

## INI capability matrix

Status vocabulary is `phobos/feature-status.json`'s. `host_tested (model)` means the pure
decision is in a host-tested header in this batch; the INI read and the engine draw are
still unsupported. Nothing here is `integrated` or `gameplay_validated`.

| INI key | Owner / behaviour | Status |
| --- | --- | --- |
| `[General] SkirmishUnlimitedColors=` | player colour index maps directly to a scheme | unsupported: Ares patches the same function (`session.cpp` row 341) |
| `[General] UnitPowerDrain=` | unit/aircraft power shown in tooltip | unsupported: seam (TT1) |
| `[General] DebugPlanningPaths=` (`[GlobalControls]`) | planning path visible | unsupported: seam (UI4) |
| `[General] ToggleDigitalDisplayKeyEnabled=`, `ToggleMessageListKeyEnabled=`, `ToggleSuperWeaponSidebarKeyEnabled=`, `SuperWeaponSidebarKeysEnabled=` | hotkey registration | unsupported: seam (commands + TT/MC/SB3) |
| `[AudioVisual] SuperWeaponSidebar.AllowByDefault=` | default for `SuperWeaponSidebar.Allow` | unsupported: seam (SB3) |
| `[AudioVisual] ShowPowerPlantEnhancerRange=` | radial range of power enhancers | unsupported: seam (UI1) |
| `[AudioVisual] DigitalDisplay.Health.FakeAtDisguise=` | disguised health display | unsupported: seam (DD1, Techno visuals) |
| `[AudioVisual] Buildings/Infantry/Vehicles/Aircraft.DefaultDigitalDisplayTypes=` | per-category defaults | unsupported: seam (DD1) |
| `[LoadingScreen] DisableEmptySpawnPositions=` | skip empty start positions | unsupported: seam (UI1) |
| `[ToolTips] ExtendedToolTips=` | cameo tooltip text | unsupported: seam (TT1) |
| `[ToolTips] AnchoredToolTips=` | anchor to sidebar/SW button | unsupported: seam (TT2) |
| `[ToolTips] MaxWidth=` | tooltip width limit | host_tested (model): `tooltip_max_width` |
| `[ToolTips] CostLabel=`, `PowerLabel=`, `PowerBlackoutLabel=`, `TimeLabel=`, `SWShotsFormat=` | label strings | host_tested (model): `techno_tooltip`, `super_tooltip`, `format_shots` |
| `[Sidebar] HarvesterCounter.Show=`, `.Label=`, `.ConditionYellow=`, `.ConditionRed=` | harvester counter | host_tested (model): `harvester_counter_text/color` |
| `[Sidebar] WeedsCounter.Show=` | weeds counter | host_tested (model): `weeds_counter_text` |
| `[Sidebar] ProducingProgress.Show=` | tab progress bars | host_tested (model): `producing_progress_frame` |
| `[Sidebar] PowerDelta.Show=`, `.ConditionYellow=`, `.ConditionRed=` | power delta counter | host_tested (model): `power_delta_text/color` |
| `[Sidebar] CenterPauseMenuBackground=` | centre the pause art | host_tested (model): `center_pause_menu_background` |
| `[Sidebar] SuperWeaponSidebar=`, `.Pyramid=`, `.Interval=`, `.LeftOffset=`, `.CameoHeight=`, `.Max=`, `.MaxColumns=` | SW sidebar layout | unsupported: seam (SB3); layout maths host-tested (`sw_column_capacity`, `sw_max_buttons`) |
| `[Sidebar] CreditsIndicator.MaxStep=`, `.Smooth=` | credits counter animation | host_tested (model): `credits_step_clamp` |
| `[UISettings] ShowBriefingResumeButtonLabel=`, `ShowBriefingResumeButtonStatusLabel=` | briefing dialog labels | unsupported: seam (UI2) |
| `[Phobos] ToolTipDescriptions=`, `ToolTipBlur=` | tooltip description/blur | unsupported: seam (TT1/TT2) |
| `[Phobos] MessageApplyHoverState=`, `MessageDisplayInCenter=`, `.BoardOpacity=`, `.LabelsCount=`, `.RecordsCount=` | message column | unsupported: seam (MC1) |
| `[Phobos] RealTimeTimers=`, `RealTimeTimers.Adaptive=` | timer label conversion | host_tested (model): `tick_time_to_seconds` |
| `[Phobos] DigitalDisplay.Enable=` | master switch | unsupported: seam (DD1) |
| `[Phobos] ShowBriefing=`, `ShowPowerDelta=`, `ShowHarvesterCounter=`, `ShowWeedsCounter=` | per-feature switches | unsupported: seam (UI2/SB6) |
| `[Phobos] SuperWeaponSidebar.RequiredSignificance=` | filter SW buttons | unsupported: seam (SB3) |
| `[<Side>] Sidebar.GDIPositions=`, `Sidebar.RadarOffsetFix=`, `Sidebar.HarvesterCounter.Offset/HideMaxValue/OnlyMaxValue/ColorGreen/ColorYellow/ColorRed=`, `Sidebar.WeedsCounter.Offset/Color=`, `Sidebar.ProducingProgress.Offset=`, `Sidebar.PowerDelta.Offset/ColorGreen/ColorYellow/ColorRed/ColorGrey/Align=` | per-side layout | unsupported: seam (SB5/SB6); colour and position maths host-tested |
| `[<Side>] ToolTip.Background.Color/Opacity/BlurSize=` | tooltip background | unsupported: seam (TT2) |
| `[<Side>] MessageTextColor=` | trigger message colour | inherited (Ares: `ares_sideui.cpp`) |
| `[<Side>] SuperWeaponSidebar.OnPCX/OffPCX/TopPCX/CenterPCX/BottomPCX=` | SW sidebar art | unsupported: seam (SB3) |
| `[<Side>] BriefingTheme=`, `IngameScore_WinTheme=`, `IngameScore_LoseTheme=` | themes | unsupported: seam (UI2) |
| `[<SuperWeapon>] SuperWeaponSidebar.Allow=`, `.PriorityHouses=`, `.RequiredHouses=`, `.Significance=` | which supers get a button | unsupported: seam (SB3); priority order host-tested (`sw_priority_compare`) |
| `[<SuperWeapon>] SW_ShowCameo=`, `TabIndex=` | cameo visibility/tab | unsupported: seam (SB3/SB7, SWType subsystem owns TabIndex) |
| `[<SuperWeapon>] UIDescription=`, `Money.Amount=`, `SW_Shots=` | tooltip fields | unsupported: seam (TT1) |
| `[<TechnoType>] UIDescription=`, `CameoPriority=` | tooltip/cameo order | unsupported: seam (TT1/SB7) |
| `[<TechnoType>] DigitalDisplay.Disable=`, `DigitalDisplayTypes=`, `DigitalDisplay.Health.FakeAtDisguise=` | digital display selection | unsupported: seam (DD1) |
| `[DigitalDisplayTypes]` `Text.Color.Green/Yellow/Red`, `Text.Background`, `Offset`, `Offset.ShieldDelta`, `Align`, `Anchor.Horizontal/Vertical`, `Anchor.Building`, `Shape`, `Palette`, `Shape.Spacing`, `Shape.PercentageFrame`, `Percentage`, `HideMaxValue`, `VisibleToHouses`, `VisibleToHouses.Observer`, `VisibleInSpecialState`, `InfoType`, `InfoIndex`, `ValueScaleDivisor`, `ValueAsTimer`, `ShowType` | digital display type | host_tested (model): text, colour, offsets, anchor, shape frame, visibility |
| `[Basic] ShowBriefing=` (scenario) | briefing at scenario start | unsupported: seam (UI2) |
| Mission timer type/variable/reverse (`[Basic]` / scripting) | mission timer display | unsupported: seam (TT3); format model host-tested |

## Ares overlap proposals

Exact hook-address collisions found by comparing the 110 mapped sites with the pinned
Ares `fixups.json` (BSD-4-Clause, read-only). These are proposals for
`yr/ext_overlap.json`; this batch does not edit it.

| Phobos site | Ares row indices (0-based, pinned 2bbe99d) | Proposed seam owner |
| --- | --- | --- |
| `0x6A99F3` StripClass_Draw_DrawMissing | 90, 91, 92 | `YR_Ext_StripClass_Draw_Cameo` |
| `0x6A9316` SidebarClass_StripClass_HelpText | 896, 944, 945, 1354 | `YR_Ext_StripClass_HelpText` |
| `0x6D4684` TacticalClass_Draw_FlyingStrings | 586 | `YR_Ext_Tactical_Draw_FlyingStrings` |
| `0x6D4B25` TacticalClass_Render_Banner | 1327 | `YR_Ext_Tactical_Render_Banner` |
| `0x732C30` ExtSelection | 384 | `YR_Ext_TypeSelect_GroupAs` |
| `0x69A317` SessionClass_PlayerColorIndexToColorSchemeIndex | 341 | `YR_Ext_Player_Color_Scheme` |
| `0x6CEE31` Replace_XXICON_With_New (SWTypeClass::Read_INI) | 632 (`super_read_type`) | `YR_Ext_SuperType_INI_Cameo` |
| `0x715A4D` Replace_XXICON_With_New (TechnoTypeClass::Read_INI) | 46, 53, 962 | `YR_Ext_TechnoType_INI` |

Function-level overlaps without an exact address match: `Tactical::Render` (Ares 647 at
`0x6D49D1` and the Phobos timer hooks), and `SidebarClass::StripClass::Draw_It`/`GetTip`
listed above. No Ares overlap was found for the sidebar counters, the SW-column layout,
the side GDI positions, `SidebarClass::Load/Save`, `PowerClass`, `RadarClass`,
`CCToolTip` or `MessageListClass` input.

## Implemented in this batch (no shared seam)

Three pure headers in `yr/glue/`, each with a host test wired into
`.github/workflows/android.yml` (the normal and ASan/UBSan lists):

- `yr/glue/yr_sidebar_ui.hpp` - `tests/yr_sidebar_ui_test.cpp`: harvester/weeds/power
  counter text and colour, counter positions, producing-progress frame, credits step
  clamp, centred pause background, SW column capacity and maximum, PriorityHouses order.
- `yr/glue/yr_digital_display.hpp` - `tests/yr_digital_display_test.cpp`:
  `[DigitalDisplayTypes]` text (timer/percentage/hidden max), ratio colour, Offset /
  shield / building anchor shifts, alignment, shape frame and show-type visibility.
- `yr/glue/yr_tooltip_text.hpp` - `tests/yr_tooltip_text_test.cpp`: tick-to-second
  conversion, `mm:ss`, techno and super tooltip composition, shots format, tooltip Y
  clamp, max width/padding, anchored X and the planning-path visibility test.

These are models only: nothing reads an INI key or draws yet. They are deliberately
independent of the C bridge so the same logic can be called from the engine seam later.

## Next steps (in dependency order)

1. Add the `SideExt`/`SidebarExt`/`SWTypeExt`/`TechnoTypeExt`/`ScenarioExt` UI fields to
   the host side tables and the save block (SB4 first: it is the state every other group
   uses).
2. Land the Ares overlap seams above before any Phobos UI fixup, starting with the two
   exact collisions that run every frame (`0x6D4684`, `0x6D4B25`) and the colour scheme
   (`0x69A317`).
3. SB6 counters and TT3 timers are the smallest visible wins; MC1 is the largest.
4. Digital display (DD1) needs the Techno pips seam from the Techno visuals subsystem.
5. Nothing can move past `host_tested` here without a P5 device run.

## Appendix: hook inventory

Columns: address, hook kind and name, Phobos source, reconstructed engine anchor
(`vendor/ra2-decomp`), group, status. The table holds the 110
`DEFINE_HOOK`/`DEFINE_FUNCTION_JUMP` sites of the fifteen files it was generated from;
`0x5F3E70` (a `DEFINE_PATCH` disabling Ares's alpha light) and the three
`Ext/Side/Body.cpp` hooks (`SideClass_CTOR`, `SideClass_SDDTOR`, `SideClass_LoadAllFromINI`,
group SB5) bring the subsystem total to 114.

| Address | Hook | Phobos source | Engine anchor | Group | Status |
| --- | --- | --- | --- | --- | --- |
| `0x434990` | hook BitText_UnLock_RestoreBriefingClip | `Misc/Hooks.BriefingText.cpp:244` | bitfont.cpp: void BitFont::UnLock(Surface * surface) | UI2 | unsupported (this batch): briefing dialog/text fixups |
| `0x434cd0` | hook BitText_DrawText_UnclipBriefing | `Misc/Hooks.BriefingText.cpp:87` | bittext.cpp: bool BitText::DrawText(BitFont * font, Surface * surface, wchar_t const * text, int x, int y, int w, int h, int a8, int a9, int a10) | UI2 | unsupported (this batch): briefing dialog/text fixups |
| `0x456776` | hook BuildingClass_DrawRadialIndicator_Visibility | `Misc/Hooks.UI.cpp:295` | building.cpp: void BuildingClass::Draw_Radial_Indicator(DWORD which) | UI1 | unsupported (this batch): misc UI fixups |
| `0x465d40` | hook BuildingClass_Is1x1AndUndeployable_BuildingMassSelectable | `Misc/Selection.cpp:239` | builtype.cpp: bool BuildingTypeClass::IsVehicle(void) const | SEL1 | unsupported (this batch): selection state + uicmnds fixups |
| `0x478e10` | hook CCToolTip_Draw1 | `Misc/PhobosToolTip.cpp:273` | cctooltip.cpp: void CCToolTip::Draw_Current(bool sidebar) | TT1 | unsupported (this batch): TechnoTypeExt/SWTypeExt UIDescription + CCToolTip fixups |
| `0x478e4a` | hook CCToolTip_Draw2_SetSurface | `Misc/PhobosToolTip.cpp:298` | cctooltip.cpp: void CCToolTip::Draw(ToolTipText const * text) | TT2 | unsupported (this batch): SideExt tooltip background + CCToolTip draw fixups |
| `0x478ee1` | hook CCToolTip_Draw2_SetBuffer | `Misc/PhobosToolTip.cpp:266` | cctooltip.cpp: void CCToolTip::Draw(ToolTipText const * text) | TT2 | unsupported (this batch): SideExt tooltip background + CCToolTip draw fixups |
| `0x478ef8` | hook CCToolTip_Draw2_SetMaxWidth | `Misc/PhobosToolTip.cpp:308` | cctooltip.cpp: void CCToolTip::Draw(ToolTipText const * text) | TT2 | unsupported (this batch): SideExt tooltip background + CCToolTip draw fixups |
| `0x478f52` | hook CCToolTip_Draw2_SetX | `Misc/PhobosToolTip.cpp:320` | cctooltip.cpp: void CCToolTip::Draw(ToolTipText const * text) | TT2 | unsupported (this batch): SideExt tooltip background + CCToolTip draw fixups |
| `0x478f77` | hook CCToolTip_Draw2_SetY | `Misc/PhobosToolTip.cpp:328` | cctooltip.cpp: void CCToolTip::Draw(ToolTipText const * text) | TT2 | unsupported (this batch): SideExt tooltip background + CCToolTip draw fixups |
| `0x478fdc` | hook CCToolTip_Draw2_FillRect | `Misc/PhobosToolTip.cpp:363` | cctooltip.cpp: void CCToolTip::Draw(ToolTipText const * text) | TT2 | unsupported (this batch): SideExt tooltip background + CCToolTip draw fixups |
| `0x479029` | hook CCToolTip_Draw2_SetPadding | `Misc/PhobosToolTip.cpp:347` | cctooltip.cpp: void CCToolTip::Draw(ToolTipText const * text) | TT2 | unsupported (this batch): SideExt tooltip background + CCToolTip draw fixups |
| `0x48ce85` | hook MainGame_ShowBriefing | `Misc/Hooks.UI.cpp:375` | conquer.cpp: void Main_Game(int argc, char * argv[]) | UI2 | unsupported (this batch): briefing dialog/text fixups |
| `0x4a25e0` | hook CreditsClass_GraphicLogic_HarvesterCounter | `Misc/Hooks.UI.cpp:101` | credits.cpp: void CreditClass::Graphic_Logic(bool forced) | SB6 | unsupported (this batch): counter state (HouseExt/SideExt) + credits graphic fixup |
| `0x4a26e8` | hook CreditClass_AI_SmoothDisable | `Misc/Hooks.UI.cpp:78` | credits.cpp: void CreditClass::AI(bool forced) | SB6 | unsupported (this batch): counter state (HouseExt/SideExt) + credits graphic fixup |
| `0x4a2729` | hook CreditClass_AI_CreditsStepClamp | `Misc/Hooks.UI.cpp:86` | credits.cpp: void CreditClass::AI(bool forced) | SB6 | unsupported (this batch): counter state (HouseExt/SideExt) + credits graphic fixup |
| `0x4aac92` | hook TacticalGadgetClass_Action_ResetMessageColumnStatus | `Misc/MessageColumn.cpp:1017` | display.cpp: int DisplayClass::TacticalClass::Action(unsigned flags, KeyNumType & key, int modifier) | MC1 | unsupported (this batch): ScenarioExt.RecordMessages + message list fixups |
| `0x4abceb` | jump ExtSelection | `Misc/Selection.cpp:181` | display.cpp: void DisplayClass::Mouse_Left_Release(Coord const & coord, Cell const & cell, ObjectClass * object, ActionType action, bool wsmall) | SEL1 | unsupported (this batch): selection state + uicmnds fixups |
| `0x4ae51e` | hook DisplayClass_GetToolTip_HelpText | `Misc/PhobosToolTip.cpp:229` | display.cpp: char const * DisplayClass::Help_Text(int id) | TT1 | unsupported (this batch): TechnoTypeExt/SWTypeExt UIDescription + CCToolTip fixups |
| `0x4e13b2` | hook GadgetClass_DTOR_ClearCurrentOverGadget | `Ext/Sidebar/Hooks.cpp:126` | gadget.cpp: GadgetClass::~GadgetClass(void) | SB3 | unsupported (this batch): SWSidebar/MessageColumn host state + gadget/sidebar fixups |
| `0x4e1a84` | hook GadgetClass_DTOR_ClearCurrentOverGadget | `Ext/Sidebar/Hooks.cpp:127` | unnamed region 0x4e1a60..0x4e1ac7 | SB3 | unsupported (this batch): SWSidebar/MessageColumn host state + gadget/sidebar fixups |
| `0x4f43be` | hook GScreenClass_GetInputAndUpdate_CheckHoverState | `Misc/MessageColumn.cpp:1056` | gscreen.cpp: void GScreenClass::Input(KeyNumType & key, int & x, int & y) | MC1 | unsupported (this batch): ScenarioExt.RecordMessages + message list fixups |
| `0x4f4589` | hook GScreenClass_NewMessageListDraw | `Misc/MessageColumn.cpp:1064` | gscreen.cpp: void GScreenClass::Render(void) | MC1 | unsupported (this batch): ScenarioExt.RecordMessages + message list fixups |
| `0x4f92fb` | hook HouseClass_UpdateTechTree_SWSidebar | `Ext/Sidebar/SWSidebar/SWSidebarClass.cpp:302` | house.cpp: void HouseClass::AI() | SB3 | unsupported (this batch): SWSidebar/MessageColumn host state + gadget/sidebar fixups |
| `0x534fa7` | hook Prep_For_Side | `Ext/Side/Hooks.SidebarGDIPositions.cpp:9` | init.cpp: bool __fastcall Prep_For_Side(int side) | SB5 | unsupported (this batch): SideExt fields + vanilla sidebar layout fixups |
| `0x552f79` | hook LoadProgressManager_Draw_MissingLoadingScreenDefaults | `Misc/Hooks.UI.cpp:494` | ldprgmgr.cpp: void LoadProgressMgr::Draw(void) | UI1 | unsupported (this batch): misc UI fixups |
| `0x552fcb` | hook LoadProgressMgr_Draw_PCXLoadingScreen_Campaign | `Misc/Hooks.PCX.cpp:55` | ldprgmgr.cpp: void LoadProgressMgr::Draw(void) | PCX1 | unsupported (this batch): PCX surface loading + loading screen fixups |
| `0x5535d0` | hook LoadProgressMgr_Draw_PCXLoadingScreen | `Misc/Hooks.PCX.cpp:10` | ldprgmgr.cpp: void LoadProgressMgr::Draw(void) | PCX1 | unsupported (this batch): PCX surface loading + loading screen fixups |
| `0x558f4e` | hook LoadOptionClass_Dialog_CenterListBox | `Misc/RetryDialog.cpp:72` | loaddlg.cpp: bool LoadOptionsClass::Dialog(void) | RD1 | unsupported (this batch): dialog fixups |
| `0x55d14f` | hook AuxLoop_ShowBriefing | `Misc/Hooks.UI.cpp:388` | mainloop.cpp: bool __fastcall Main_Loop_End(void) | UI2 | unsupported (this batch): briefing dialog/text fixups |
| `0x55dda0` | hook MainLoop_FrameStep_NewMessageListManage | `Misc/MessageColumn.cpp:1071` | mainloop.cpp: bool Main_Loop(void) | MC1 | unsupported (this batch): ScenarioExt.RecordMessages + message list fixups |
| `0x55e477` | hook Game_ComScenarioDialog_ChatBox | `Misc/Hooks.MessageList.cpp:3` | mainloop.cpp: void Message_Input(KeyNumType &input) | MC1 | unsupported (this batch): ScenarioExt.RecordMessages + message list fixups |
| `0x55e62f` | hook Game_ComScenarioDialog_ChatBox2 | `Misc/Hooks.MessageList.cpp:11` | mainloop.cpp: void Message_Input(KeyNumType &input) | MC1 | unsupported (this batch): ScenarioExt.RecordMessages + message list fixups |
| `0x55e693` | hook Game_ComScenarioDialog_ChatBox3 | `Misc/Hooks.MessageList.cpp:19` | mainloop.cpp: void Message_Input(KeyNumType &input) | MC1 | unsupported (this batch): ScenarioExt.RecordMessages + message list fixups |
| `0x55e746` | hook Game_ComScenarioDialog_ChatBox4 | `Misc/Hooks.MessageList.cpp:27` | mainloop.cpp: void Message_Input(KeyNumType &input) | MC1 | unsupported (this batch): ScenarioExt.RecordMessages + message list fixups |
| `0x55f1f8` | hook MPDebugPrint_CheckDrawFlag | `Misc/Hooks.UI.cpp:529` | mainloop.cpp: void Multiplayer_Debug_Print(bool) | UI1 | unsupported (this batch): misc UI fixups |
| `0x5d46c7` | hook MessageListClass_Input | `Misc/TextInput.cpp:26` | msglist.cpp: int MessageListClass::Input(KeyNumType &input, wchar_t definput) | TI1 | unsupported (this batch): MessageList/IME input fixups |
| `0x5f3e78` | hook ObjectClass_AI_UpdateAlphaShape | `Misc/Hooks.AlphaImage.cpp:117` | object.cpp: void ObjectClass::AI(void) | AI1 | unsupported (this batch): ObjectClass alpha image fixups |
| `0x5f5045` | hook ObjectClass_Place_NoAlphaImageOnBuildup | `Misc/Hooks.AlphaImage.cpp:127` | object.cpp: bool ObjectClass::Unlimbo(Coord const & coord, Dir256 ) | AI1 | unsupported (this batch): ObjectClass alpha image fixups |
| `0x604985` | hook GetDialogUIStatusLabels_ShowBriefing | `Misc/Hooks.UI.cpp:437` | ownrdraw.cpp: char const * __fastcall OwnerDraw::GetTooltipStringLabel(HWND window, HWND control) | UI2 | unsupported (this batch): briefing dialog/text fixups |
| `0x61510e` | hook WWUI_NewEditCtrl | `Misc/TextInput.cpp:34` | ownrdraw.cpp: LRESULT CALLBACK OwnerDraw::NewEditHandler(HWND window, UINT message, WPARAM wparam, LPARAM lparam) | TI1 | unsupported (this batch): MessageList/IME input fixups |
| `0x623a9f` | hook DSurface_sub_623880_DrawBitFontStrings | `Misc/MessageColumn.cpp:1096` | ownrdraw.cpp: void __fastcall FUN_00623880( | MC1 | unsupported (this batch): ScenarioExt.RecordMessages + message list fixups |
| `0x63b100` | jump Fake_HouseIsAlliedWith | `Misc/Hooks.UI.cpp:461` | planmgr.cpp: void __fastcall Planning_Redraw(void) | UI4 | unsupported (this batch): planning path display fixups |
| `0x63b136` | jump Fake_HouseIsAlliedWith | `Misc/Hooks.UI.cpp:460` | planmgr.cpp: void __fastcall Planning_Redraw(void) | UI4 | unsupported (this batch): planning path display fixups |
| `0x63b17f` | jump Fake_HouseIsAlliedWith | `Misc/Hooks.UI.cpp:462` | planmgr.cpp: void __fastcall Planning_Draw_All(void) | UI4 | unsupported (this batch): planning path display fixups |
| `0x63b1ba` | jump Fake_HouseIsAlliedWith | `Misc/Hooks.UI.cpp:463` | planmgr.cpp: void __fastcall Planning_Draw_All(void) | UI4 | unsupported (this batch): planning path display fixups |
| `0x63b2ce` | jump Fake_HouseIsAlliedWith | `Misc/Hooks.UI.cpp:464` | planmgr.cpp: void __fastcall Planning_Draw_All(void) | UI4 | unsupported (this batch): planning path display fixups |
| `0x63fb5d` | hook PowerClass_DrawIt | `Ext/Side/Hooks.SidebarGDIPositions.cpp:65` | power.cpp: void PowerClass::Draw_It(bool complete) | SB5 | unsupported (this batch): SideExt fields + vanilla sidebar layout fixups |
| `0x6403df` | hook PowerClass_InitGUI | `Ext/Side/Hooks.SidebarGDIPositions.cpp:72` | power.cpp: void PowerClass::Reposition_Sidebar(void) | SB5 | unsupported (this batch): SideExt fields + vanilla sidebar layout fixups |
| `0x640b8d` | hook LoadingScreen_DisableEmptySpawnPositions | `Misc/Hooks.UI.cpp:29` | preview.cpp: void MapPreviewClass::DrawMap(XSurface & surface) | UI1 | unsupported (this batch): misc UI fixups |
| `0x641b41` | hook LoadingScreen_SkipPreview | `Misc/Hooks.UI.cpp:45` | preview.cpp: bool MapPreviewClass::Read_INI(CCINIClass const & ini) | UI1 | unsupported (this batch): misc UI fixups |
| `0x641ee0` | hook PreviewClass_ReadPreview | `Misc/Hooks.UI.cpp:55` | preview.cpp: bool MapPreviewClass::Read_INI_Preview(char const * filename) | UI1 | unsupported (this batch): misc UI fixups |
| `0x652eab` | hook RadarClass_InitForHouse | `Ext/Side/Hooks.SidebarGDIPositions.cpp:19` | radar.cpp: void RadarClass::Init_For_House(void) | SB5 | unsupported (this batch): SideExt fields + vanilla sidebar layout fixups |
| `0x652f4f` | hook RadarClass_InitForHouse_RadarOffset | `Ext/Side/Hooks.SidebarGDIPositions.cpp:25` | radar.cpp: void RadarClass::Init_For_House(void) | SB5 | unsupported (this batch): SideExt fields + vanilla sidebar layout fixups |
| `0x65f764` | hook BriefingDialog_ShowBriefing | `Misc/Hooks.UI.cpp:423` | restate.cpp: int CALLBACK Restate_Mission_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) | UI2 | unsupported (this batch): briefing dialog/text fixups |
| `0x683e41` | hook ScenarioClass_Start_ShowBriefing | `Misc/Hooks.UI.cpp:345` | scenario.cpp: bool Start_Scenario(char const * name, bool briefing, CampaignType campaign) | UI2 | unsupported (this batch): briefing dialog/text fixups |
| `0x683f66` | hook PauseGame_ShowBriefing | `Misc/Hooks.UI.cpp:401` | scenario.cpp: void Pause_Scenario(void) | UI2 | unsupported (this batch): briefing dialog/text fixups |
| `0x685d95` | hook DoWin_ShowBriefing | `Misc/Hooks.UI.cpp:412` | scenario.cpp: void Do_Win(void) | UI2 | unsupported (this batch): briefing dialog/text fixups |
| `0x686092` | hook DoLose_RetryDialogForCampaigns | `Misc/RetryDialog.cpp:21` | scenario.cpp: void Do_Lose(void) | RD1 | unsupported (this batch): dialog fixups |
| `0x692419` | hook DisplayClass_ProcessClickCoords_SkipOnNewButtons | `Ext/Sidebar/Hooks.cpp:102` | scroll.cpp: bool ScrollClass::Resolve_Point(Point2D const & point, Cell & cell, Coord & coord, ObjectClass * & object, bool & fog, bool & shadow) | SB3 | unsupported (this batch): SWSidebar/MessageColumn host state + gadget/sidebar fixups |
| `0x69a317` | hook SessionClass_PlayerColorIndexToColorSchemeIndex | `Misc/Hooks.UI.cpp:466` | session.cpp: int SessionClass::Color_Index_To_Scheme(int id) | UI3 | unsupported (this batch): Ares-owned color scheme function (seam) |
| `0x6a4f0b` | hook SidebarClass_CTOR | `Ext/Sidebar/Body.cpp:140` | sidebar.cpp: SidebarClass::SidebarClass(void) : | SB4 | unsupported (this batch): SidebarExt side table + save chunk |
| `0x6a5082` | hook SidebarClass_InitClear_InitializeNewButtons | `Ext/Sidebar/Hooks.cpp:112` | sidebar.cpp: void SidebarClass::Init_Clear(void) | SB3 | unsupported (this batch): SWSidebar/MessageColumn host state + gadget/sidebar fixups |
| `0x6a5090` | hook SidebarClass_InitPositions | `Ext/Side/Hooks.SidebarGDIPositions.cpp:48` | sidebar.cpp: void SidebarClass::FUN_006A5090(void) | SB5 | unsupported (this batch): SideExt fields + vanilla sidebar layout fixups |
| `0x6a51e9` | hook SidebarClass_InitGUI | `Ext/Side/Hooks.SidebarGDIPositions.cpp:54` | sidebar.cpp: void SidebarClass::FUN_006A5130(bool full) | SB5 | unsupported (this batch): SideExt fields + vanilla sidebar layout fixups |
| `0x6a5839` | hook SidebarClass_InitIO_InitializeNewButtons | `Ext/Sidebar/Hooks.cpp:119` | sidebar.cpp: void SidebarClass::Init_IO(void) | SB3 | unsupported (this batch): SWSidebar/MessageColumn host state + gadget/sidebar fixups |
| `0x6a593e` | hook SidebarClass_InitForHouse_AdditionalFiles | `Ext/Sidebar/Hooks.cpp:7` | sidebar.cpp: void SidebarClass::Init_For_House(void) | SB1 | unsupported (this batch): SidebarExt.TabProducingProgress + SidebarClass::Draw fixup |
| `0x6a5ea1` | hook SidebarClass_UnloadShapes_AdditionalFiles | `Ext/Sidebar/Hooks.cpp:20` | sidebar.cpp: void SidebarClass::DisposeOfArt(void) | SB1 | unsupported (this batch): SidebarExt.TabProducingProgress + SidebarClass::Draw fixup |
| `0x6a6316` | hook SidebarClass_AddCameo_SuperWeapon_SWSidebar | `Ext/Sidebar/SWSidebar/SWSidebarClass.cpp:316` | sidebar.cpp: bool SidebarClass::Add(RTTIType type, int id) | SB3 | unsupported (this batch): SWSidebar/MessageColumn host state + gadget/sidebar fixups |
| `0x6a6eb1` | hook SidebarClass_DrawIt_ProducingProgress | `Ext/Sidebar/Hooks.cpp:34` | sidebar.cpp: void SidebarClass::Draw_It(bool complete) | SB1 | unsupported (this batch): SidebarExt.TabProducingProgress + SidebarClass::Draw fixup |
| `0x6a8463` | hook StripClass_OperatorLessThan_CameoPriority | `Misc/Hooks.UI.cpp:217` | sidebar.cpp: bool SidebarClass::StripClass::SortsBefore(RTTIType type, int id, RTTIType otherType, int otherId) | SB7 | unsupported (this batch): TechnoTypeExt/SWTypeExt/SideExt fields + BuildType::SortsBefore fixup |
| `0x6a84db` | hook StripClass_OperatorLessThan_SortCameoByNameSW | `Misc/Hooks.UI.cpp:249` | sidebar.cpp: bool SidebarClass::StripClass::SortsBefore(RTTIType type, int id, RTTIType otherType, int otherId) | SB7 | unsupported (this batch): TechnoTypeExt/SWTypeExt/SideExt fields + BuildType::SortsBefore fixup |
| `0x6a86ed` | hook StripClass_OperatorLessThan_SortCameoByNameTechno | `Misc/Hooks.UI.cpp:269` | sidebar.cpp: bool SidebarClass::StripClass::SortsBefore(RTTIType type, int id, RTTIType otherType, int otherId) | SB7 | unsupported (this batch): TechnoTypeExt/SWTypeExt/SideExt fields + BuildType::SortsBefore fixup |
| `0x6a9316` | hook SidebarClass_StripClass_HelpText | `Misc/PhobosToolTip.cpp:216` | sidebar.cpp: unsigned short const * SidebarClass::StripClass::Help_Text(int id) | TT1 | unsupported (this batch): TechnoTypeExt/SWTypeExt UIDescription + CCToolTip fixups |
| `0x6a99f3` | hook StripClass_Draw_DrawMissing | `Misc/Hooks.PCX.cpp:82` | sidebar.cpp: void SidebarClass::StripClass::Draw_It(bool complete) | PCX1 | unsupported (this batch): PCX surface loading + loading screen fixups |
| `0x6aa790` | hook StripClass_RecheckCameo_RemoveCameo | `Ext/Sidebar/SWSidebar/SWSidebarClass.cpp:336` | sidebar.cpp: bool SidebarClass::StripClass::Recalc(void) | SB3 | unsupported (this batch): SWSidebar/MessageColumn host state + gadget/sidebar fixups |
| `0x6ac5d0` | hook SidebarClass_SaveLoad_Prefix | `Ext/Sidebar/Body.cpp:159` | sidebar.cpp: HRESULT SidebarClass::Load(IStream * stream) | SB4 | unsupported (this batch): SidebarExt side table + save chunk |
| `0x6ac5da` | hook SidebarClass_Load_Suffix | `Ext/Sidebar/Body.cpp:169` | sidebar.cpp: HRESULT SidebarClass::Load(IStream * stream) | SB4 | unsupported (this batch): SidebarExt side table + save chunk |
| `0x6ac5e0` | hook SidebarClass_SaveLoad_Prefix | `Ext/Sidebar/Body.cpp:160` | sidebar.cpp: HRESULT SidebarClass::Save(IStream * stream) | SB4 | unsupported (this batch): SidebarExt side table + save chunk |
| `0x6ac5ea` | hook SidebarClass_Save_Suffix | `Ext/Sidebar/Body.cpp:185` | sidebar.cpp: HRESULT SidebarClass::Save(IStream * stream) | SB4 | unsupported (this batch): SidebarExt side table + save chunk |
| `0x6ac82f` | hook SidebarClass_DTOR | `Ext/Sidebar/Body.cpp:149` | unnamed region 0x6ac7f0..0x6ac837 | SB4 | unsupported (this batch): SidebarExt side table + save chunk |
| `0x6b9d9c` | hook RGB_PCX_Loader | `Misc/Hooks.PCX.cpp:3` | srfcache.cpp: bool SurfaceCacheClass::CachePCX(char const *name, int bpp, int red_channel) | PCX1 | unsupported (this batch): PCX surface loading + loading screen fixups |
| `0x6ce8aa` | hook Replace_XXICON_With_New | `Misc/Hooks.UI.cpp:195` | suprtype.cpp: HRESULT STDMETHODCALLTYPE SuperWeaponTypeClass::Load(IStream *stream) | SB7 | unsupported (this batch): TechnoTypeExt/SWTypeExt/SideExt fields + BuildType::SortsBefore fixup |
| `0x6cee31` | hook Replace_XXICON_With_New | `Misc/Hooks.UI.cpp:196` | suprtype.cpp: bool SuperWeaponTypeClass::Read_INI(CCINIClass & ini) | SB7 | unsupported (this batch): TechnoTypeExt/SWTypeExt/SideExt fields + BuildType::SortsBefore fixup |
| `0x6d3d10` | hook TacticalClass_Render_BeforeAll | `Misc/Hooks.UI.cpp:545` | tactical.cpp: void Tactical::Render(Surface * surface, bool fullredraw, int drawpass) | TT3 | unsupported (this batch): ScenarioExt/SWTypeExt timer fields + Tactical::DrawTimer fixups |
| `0x6d4684` | hook TacticalClass_Draw_FlyingStrings | `Misc/Hooks.UI.cpp:289` | tactical.cpp: void Tactical::Render(Surface * surface, bool fullredraw, int drawpass) | UI1 | unsupported (this batch): misc UI fixups |
| `0x6d4992` | hook TacticalClass_Render_DrawMissionTimer_TimeLeft | `Misc/Hooks.UI.cpp:554` | tactical.cpp: void Tactical::Render(Surface * surface, bool fullredraw, int drawpass) | TT3 | unsupported (this batch): ScenarioExt/SWTypeExt timer fields + Tactical::DrawTimer fixups |
| `0x6d4a10` | hook TacticalClass_Render_DrawSuperTimer_PercentageTimer | `Misc/Hooks.UI.cpp:612` | tactical.cpp: void Tactical::Render(Surface * surface, bool fullredraw, int drawpass) | TT3 | unsupported (this batch): ScenarioExt/SWTypeExt timer fields + Tactical::DrawTimer fixups |
| `0x6d4b03` | hook TacticalClass_Render_DrawBlackoutTimer_TimeLeft | `Misc/Hooks.UI.cpp:639` | tactical.cpp: void Tactical::Render(Surface * surface, bool fullredraw, int drawpass) | TT3 | unsupported (this batch): ScenarioExt/SWTypeExt timer fields + Tactical::DrawTimer fixups |
| `0x6d4b25` | hook TacticalClass_Render_Banner | `Misc/Hooks.UI.cpp:310` | tactical.cpp: void Tactical::Render(Surface * surface, bool fullredraw, int drawpass) | UI1 | unsupported (this batch): misc UI fixups |
| `0x6d4c4c` | jump TacticalClass_DrawTimer_swprintf | `Misc/Hooks.UI.cpp:656` | tactical.cpp: void Tactical::DrawTimer(int index, ColorScheme * scheme, int time, wchar_t const * text, unsigned __int64 * flashtime, bool * flashstate) | TT3 | unsupported (this batch): ScenarioExt/SWTypeExt timer fields + Tactical::DrawTimer fixups |
| `0x6d4d42` | jump TacticalClass_DrawTimer_Print_Wide | `Misc/Hooks.UI.cpp:689` | tactical.cpp: void Tactical::DrawTimer(int index, ColorScheme * scheme, int time, wchar_t const * text, unsigned __int64 * flashtime, bool * flashstate) | TT3 | unsupported (this batch): ScenarioExt/SWTypeExt timer fields + Tactical::DrawTimer fixups |
| `0x6d4d9a` | jump TacticalClass_DrawTimer_Print_Wide | `Misc/Hooks.UI.cpp:690` | tactical.cpp: void Tactical::DrawTimer(int index, ColorScheme * scheme, int time, wchar_t const * text, unsigned __int64 * flashtime, bool * flashstate) | TT3 | unsupported (this batch): ScenarioExt/SWTypeExt timer fields + Tactical::DrawTimer fixups |
| `0x6d9ff0` | jump ExtSelection | `Misc/Selection.cpp:184` | tactical.cpp: void Tactical::Select_Rubber_Band(void (*select_callback)(ObjectClass * object)) | SEL1 | unsupported (this batch): selection state + uicmnds fixups |
| `0x6dbea3` | hook TacticalClass_DrawRadialIndicator_Building_Extras | `Misc/Hooks.UI.cpp:694` | tactical.cpp: void Tactical::Draw_Radial_Indicators(void) | UI1 | unsupported (this batch): misc UI fixups |
| `0x6de122` | jump AddTActionMessage | `Misc/MessageColumn.cpp:1094` | taction.cpp: bool TActionClass::operator() (HouseClass * house, ObjectClass * object, TriggerClass * trig, Cell const & cell) | MC1 | unsupported (this batch): ScenarioExt.RecordMessages + message list fixups |
| `0x715a4d` | hook Replace_XXICON_With_New | `Misc/Hooks.UI.cpp:198` | techtype.cpp: bool TechnoTypeClass::Read_INI(CCINIClass & ini) | SB7 | unsupported (this batch): TechnoTypeExt/SWTypeExt/SideExt fields + BuildType::SortsBefore fixup |
| `0x716d13` | hook Replace_XXICON_With_New | `Misc/Hooks.UI.cpp:197` | techtype.cpp: HRESULT STDMETHODCALLTYPE TechnoTypeClass::Load(IStream * stream) | SB7 | unsupported (this batch): TechnoTypeExt/SWTypeExt/SideExt fields + BuildType::SortsBefore fixup |
| `0x72fcb5` | hook InitSideRectangles_CenterBackground | `Ext/Sidebar/Hooks.cpp:83` | txtlabel2.cpp: void __fastcall Layout_Sidebar_Art(int width, int height) | SB2 | unsupported (this batch): rectangle layout fixup |
| `0x73298d` | hook TypeSelectExecute_UseIFVMode | `Misc/Selection.cpp:199` | uicmnds.cpp: void __fastcall FUN_00732950(void) | SEL1 | unsupported (this batch): selection state + uicmnds fixups |
| `0x732a85` | hook TypeSelectExecute_SetContext | `Misc/Selection.cpp:232` | uicmnds.cpp: void __fastcall FUN_00732950(void) | SEL1 | unsupported (this batch): selection state + uicmnds fixups |
| `0x732b28` | hook TypeSelectExecute_SetContext | `Misc/Selection.cpp:231` | uicmnds.cpp: void __fastcall FUN_00732950(void) | SEL1 | unsupported (this batch): selection state + uicmnds fixups |
| `0x732c06` | hook TypeSelectExecute_Clear | `Misc/Selection.cpp:223` | uicmnds.cpp: void __fastcall FUN_00732950(void) | SEL1 | unsupported (this batch): selection state + uicmnds fixups |
| `0x732c30` | jump ExtSelection | `Misc/Selection.cpp:178` | uicmnds.cpp: bool __fastcall Is_Named_Selectable(TechnoClass * techno, DynamicVectorClass<char const *> * names) | SEL1 | unsupported (this batch): selection state + uicmnds fixups |
| `0x734a88` | hook StringTable_ReadFile_TrackCurrentLabel | `Misc/Hooks.CSF.cpp:108` | uicmnds2.cpp: int __fastcall StringTable::ReadFile(char const *name) | CSF1 | unsupported (this batch): StringTable raw-value store |
| `0x734b4b` | hook StringTable_ReadFile_CaptureRawValue | `Misc/Hooks.CSF.cpp:114` | uicmnds2.cpp: int __fastcall StringTable::ReadFile(char const *name) | CSF1 | unsupported (this batch): StringTable raw-value store |
| `0x734d30` | hook StringTable_Unload_ClearRawValues | `Misc/Hooks.CSF.cpp:120` | uicmnds2.cpp: void StringTable::Unload(void) | CSF1 | unsupported (this batch): StringTable raw-value store |
| `0x734e70` | hook StringTable_LoadString_UseRawValue | `Misc/Hooks.CSF.cpp:126` | uicmnds2.cpp: wchar_t const * StringTable::LoadString(char const * label, char ** extra, char const * file, int line) | CSF1 | unsupported (this batch): StringTable raw-value store |
| `0x777c41` | hook UI_ApplyAppIcon | `Misc/Hooks.UI.cpp:16` | winstub.cpp: void Create_Main_Window(HINSTANCE instance, int command_show, int width, int height) | UI1 | unsupported (this batch): misc UI fixups |
| `0x777f15` | hook IMEUpdateCompositionString | `Misc/TextInput.cpp:45` | winstub.cpp: void OwnerDraw::UpdateIMECompositionString(void) | TI1 | unsupported (this batch): MessageList/IME input fixups |
