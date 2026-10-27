# CommonUI for the front end: feasibility note and migration plan (27 Oct 2026, UI session)

Producer order (via main chat): use Epic's CommonUI for the screen stack, input routing (UI-only vs game), back handling and gamepad focus; keep our UI core (flow state machine, settings, texts en/hi, atlas); C++ only, no Blueprints; Hindi text stays; the Hts.Ui.* tests keep passing.

## What CommonUI gives, what we have now

| need | CommonUI (engine 5.8, plugin enabled) | what we have (UI/SHtsUiRoot, HtsUiSubsystem) | verdict |
|---|---|---|---|
| screen stack | `UCommonActivatableWidgetStack` (push / pop, transitions, one active widget, the one below deactivates) | `SHtsUiRoot` holds ONE screen + modal + loading + toasts; the stack is the pure flow machine (`HtsUi::Flow`, Replace / Push / Back effects, 170 unit tests) | adopt the CONTAINER, keep the machine. The flow stays the only owner of "what is on top"; the stack only shows it. |
| back | `UCommonActivatableWidget::bIsBackHandler` + `NativeOnHandleBackAction`, the default Back action (Esc, gamepad B / Circle) routed by the action router | `SHtsScreenBase` turns Esc / B / right mouse / mouse back into `FlowEvent::Back` | adopt: the widget's back handler posts `FlowEvent::Back`; the Slate key handling stays as a fallback for the offscreen tests |
| UI-only vs game input | `GetDesiredInputConfig()` per activatable widget (Menu / Game / All, mouse capture, cursor), applied by the action router when the widget activates or deactivates | `UHtsUiSubsystem::SetInputMode(bool)` (FInputModeUIOnly / GameAndUI / GameOnly) called by the effects | adopt: one declaration per screen, no manual switching, the pause case = Menu over the running game |
| gamepad focus + cursor | `GetDesiredFocusTarget()`, focus restore on re-activation, analog cursor / virtual pointer for a pad on a mouse-style screen | Slate navigation + `SHtsScreenBase::SetInitialFocus`, own focus retry | adopt focus target + restore; analog cursor only for the world map |
| glyphs (keyboard / pad hints) | `UCommonActionWidget` + `UCommonInputBaseControllerData` assets (a Blueprint class per platform with a texture per key) | text hint bar that follows the last input device (`SHtsScreenBase` remembers it) | do NOT adopt the asset path (needs glyph art we do not have, authored as Blueprint classes). Use `UCommonInputSubsystem::GetCurrentInputType()` (C++) to choose pad or keyboard words. Glyph textures are a later art task. |
| buttons / text | `UCommonButtonBase`, `UCommonTextBlock` (UMG, styles are Blueprint assets) | `SHtsButton`, `SHtsRow`, own fonts, Devanagari verified | keep ours (Slate): the truck-art look and the Hindi rendering are ours, and CommonUI styles are asset-driven |

## What it costs (the risks, each with its guard)

1. **Project viewport client.** The action router only sees keys when `GameViewportClientClassName=/Script/CommonUI.CommonGameViewportClient`. That is global: the pawn's own input (pause key, pad) goes through the same viewport. Guard: enable it behind the change that needs it, prove in real Play that driving keys, P / Esc and the pad still work, keep the one-line revert in DefaultEngine.ini.
2. **Default actions need engine content.** `CommonInputSettings.InputData` must point at a `UCommonUIInputData` class (the engine ships `/CommonUI/GenericInputData` and `/CommonUI/GenericInputActionDataTable`: reference them in DefaultGame.ini, no asset of ours). Without it Back / Click actions are not bound.
3. **UMG host for Slate screens.** Our screens are Slate (`SCompoundWidget`). A `UCommonActivatableWidget` subclass in C++ returns the existing screen from `RebuildWidget()`; no Blueprint, no WidgetTree.
4. **Tests.** `Hts.Ui.Mouse` / `Hts.Ui.Flow` hit-test the Slate screens in an offscreen virtual window without a player. The screens stay pure Slate and unchanged, so those tests keep their meaning. CommonUI needs a `ULocalPlayer` (action router is a local-player subsystem), so the CommonUI layer is proven by a new automation test that runs in a PIE world plus the real-Play pictures. The offscreen path (`InitializeRootForTesting`) keeps `SHtsUiRoot` as its host.
5. **Hindi / Devanagari.** Untouched: text stays in our `STextBlock` with our fonts.

## Decision

Adopt CommonUI for the container, back, input config and focus; keep Slate screens, flow machine, texts, settings core, atlas, controls. Not adopted: CommonUI buttons / text styles, glyph assets, `UCommonActionWidget`.

## Migration plan (each step keeps all `Hts.Ui.*` tests green, nothing is removed until its replacement is proven in real Play)

0. Spike, behind `hts.Ui.Common` (cvar, default 0 until proven): ini (viewport client, InputData), `UHtsUiLayout` (`UCommonUserWidget` with two `UCommonActivatableWidgetStack`: Screens, Modals) added to the viewport by `UHtsUiSubsystem`; `UHtsScreenHost : UCommonActivatableWidget` wrapping any `SHts*` screen. Proof: the main menu on the stack, mouse / keys / pad work, `Input mode:` log lines match.
1. Main menu, then pause menu (Menu input config over the running game), then Settings (with its rebind capture overlay as a modal activatable).
2. Confirm modal, loading, job board / prep / arrive, profile, map screens.
3. Remove the manual `SetInputMode` calls and `SHtsUiRoot` screen switching once every screen has a host; keep `SHtsUiRoot` for the offscreen tests only.
4. Real-Play pictures per screen (needs the editor slot), `Input mode:` log check, gamepad pass.

## ETS2 reference list per screen (method: compare after building, fix the gaps)

| screen | ETS2 has | ours now | gap / to do |
|---|---|---|---|
| main menu | Continue / quick load, New profile, Load / profiles, Options, Quit, mods, 3D scene behind, version | Free drive, career, settings, quit, menu camera flight | Continue-last-save entry; version label |
| profile | create (name, logo, company, truck, HQ city, difficulty), select / delete / export | new career (name, start, truck) | profile slots, delete, difficulty at creation |
| settings | Gameplay (units, language, assists, fatigue, damage...), Graphics (presets + advanced), Audio, Controls (device pick, sensitivity), Keys and buttons (search, reset per device), Camera | Graphics, Audio, Controls (keys, pad), Gameplay (assist, economy, hud, gearbox, FOV...), Access, Language | units (km/mi, kg/lb, C/F), key search, Devices page (in progress), camera page |
| controls remapping | device detection, press to assign, conflicts, calibration, FFB | keys + pad rebinding with conflicts; devices: input session's core ready | Devices page (waits for their code in the main tree) |
| pause menu | Resume, save / load, options, quit to menu / desktop, help | resume, map, settings, controls, restart, abandon, to menu, quit | help / controls reference page, save |
| job board | freight market list with filters and sort, cargo / trailer type, distance, pay, deadline, accept | board with filters, detail, accept | compare after the CommonUI pass |

## Status (28 Oct, spike proven in a private game run, switch still OFF)

Built: `UI/HtsCommonUi.h/.cpp` (`UHtsScreenHost` = the activatable widget of one screen, `UHtsSlateContent` = the UMG widget that carries a Slate screen), the stack in `UHtsUiRootWidget`, `UHtsUiSubsystem::ShowOnStack`, switch `hts.Ui.Common` (default 0). Proof: `Hts.Ui.Common` automation test (config per screen, which screens go back) and the scripted run `-ExecCmds="hts.Ui.Selftest"` in a game (menu up, Down moves the focus, Settings opens, Esc goes back through CommonUI's back action: 1 action counted; with the switch off: 0 actions, same result through the Slate fallback). Picture: `claude_temp/out/ui_shots/common/main_menu_commonui.png` (the real renderer, English and Devanagari). Editor suite `Hts.Ui.*` (Atlas, Common, Data, Flow, Mouse, Screens) passes.

Found on the way (each one cost an hour; they are why the note says "behind a switch"):
1. A UCommonActivatableWidget that replaces `RebuildWidget` never reaches the action router: the screen must stand in a real widget tree (a UWidget that returns the Slate screen, `UHtsSlateContent`), else "does not have a parent activatable widget" and no back binding.
2. The stack shows a widget only when its own Slate exists: take the stack's widget first, then add the screen. Before that the window stayed white.
3. In a CommonUI menu the router blocks the game input at the viewport, and the viewport sits above the screen: a navigation key that nobody handled below it never reached `SWindow`, so the arrows did nothing. Fixed in `SHtsScreenBase::OnKeyDown` / `OnAnalogValueChanged` (the screen returns the navigation itself); this is mode independent (it is also right for the pause menu over the running game) and the flag stays off.
4. Back: the screen must NOT take Esc itself in CommonUI mode, the key goes on to the viewport and the router turns it into the host's back action (`NativeOnHandleBackAction` posts `FlowEvent::Back`).

Still to do before the switch goes on: the two project settings (`GameViewportClientClassName=/Script/CommonUI.CommonGameViewportClient`, `CommonInputSettings.InputData=/CommonUI/GenericInputData.GenericInputData_C`; both are only in my private copy), real-Play proof in the main editor (driving keys, P / Esc, the pad), the pause menu (needs the pawn), the modal question and the rebinding capture (they take Esc themselves), then Settings pictures.
