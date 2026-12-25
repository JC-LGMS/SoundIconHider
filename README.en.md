# TraySlim

[Français](README.md) | **English**

**In short:**

- **Hide / restore** the **Volume**, **Network** and **Battery** system icons in the notification area.
- **Reduce the width** of taskbar buttons when the taskbar is full.
- **Reorder windows** in the taskbar by dragging and dropping thumbnails (Windows 11 24H2+, adjacent thumbnails only).
- **GUI and CLI** in French / English: light/dark theme, start with Windows, restart Explorer, logs, install / uninstall, opt-in update check.

Hides the **Volume**, **Network** and **Battery** system icons (selectable)
from the Windows 11 notification area (system tray) without uninstalling or
modifying any other application.

Windows 11 24H2+ no longer provides a native setting to hide system icons
(Volume / Network / Battery): Settings → Personalization → Taskbar only lists
Emoji and Touch keyboard, and the legacy `HideSCAVolume` value no longer has
any effect. This tool acts directly on the taskbar XAML UI.

## Download

Published versions are available in the
[GitHub releases](https://github.com/JC-LGMS/TraySlim/releases)
(`TraySlim-vX.Y.Z.zip` archive with the executables, payload DLL, licence and
documentation). Pushing to `main` touching `src/`, `build.cmd`, `tools/` or
`.github/workflows/` triggers the GitHub Actions workflow that builds and tests;
if it touches `src/` or `build.cmd`, it also automatically publishes the next
patch release tagged `vX.Y.Z`.

## Features

- Instant hiding and restoring of the selected system icons (Volume, Network,
  Battery; Volume by default); unselected icons are not touched, even when
  Windows already hides them.
- Everything runs as a standard user, with no administrator rights; per-user
  settings under `HKCU` and full reversibility (`off`).
- CLI (`on`, `off`, `status`, `icons`, `autostart`, `compact`, `reorder`,
  `restart-explorer`, `log`, `theme`, `lang`, `about`, `update-check`,
  `install`/`uninstall`, `version`), resident agent and automatic startup at
  sign-in.
- Graphical interface reorganised into spaced cards: **Masking** (Volume /
  Network / Battery buttons with icons, which enable or disable masking, plus
  “Reduce width in the taskbar” and “Reorder windows in the taskbar” settings
  with explanations), **Startup** (start with Windows, “Restart Explorer”
  button with confirmation if injection fails or the icon is not hidden),
  **Appearance** (theme + language), **Status** and **Logs**; switches, 600 DIP wide window, failure
  notification always active (no option), detailed status, colour-coded Agent
  and Payload logs (errors and warnings are
  highlighted), **clickable log file names** (opens Explorer with the file
  selected) and a **trash button with confirmation** to clear application
  logs, an **About** panel, an **Install / Uninstall** button into
  `%LOCALAPPDATA%\Programs\TraySlim` with a **help “?”** (tooltip
  explaining installation), version number centred at the bottom of the
  window, light/dark `Auto` or manual theme (using the system palette in High
  Contrast mode) following the Windows accent colour, **French or English
  UI** (`Auto` follows Windows, manual `FR`/`EN`), mixed-DPI monitor support,
  and window position/size persistence.
- **Adaptive taskbar** (`compact on|off`, `TaskbarCompact`): as the taskbar
  fills, running application buttons (with labels) progressively shrink to
  share the space between Start and the notification area; below 48 DIP the
  label is hidden and the button keeps shrinking down to 32 DIP (icon only)
  before Windows moves excess applications into the “...” overflow menu.
  Pinned buttons and Start keep their Windows size. Applied live without
  restarting explorer, active while masking is enabled (`on`), restored by
  `off`.
- **Taskbar thumbnail reordering** (`reorder on|off`, `ThumbnailReorder`,
  “Reorder windows in the taskbar” setting): drag and drop a thumbnail onto an
  **adjacent** thumbnail to swap the two applications in the taskbar group
  (XAML path, **Windows 11 24H2+ only**).
  Applied live without restarting explorer and independent from masking; the
  chosen order is not kept across an explorer or Windows restart. If the
  Windows version is not supported (24H2+ required) or the hook signatures are
  not found, `status` and the UI state it explicitly (greyed-out switch) and
  `reorder on` refuses the setting (code 2).
- Automatic `SystemTray.dll` and `Taskbar.View.dll` detection by signature (no
  hard-coded RVA or `TimeDateStamp`) and a system notification when masking
  fails (always active, no option).
- Full French/English localisation: UI, CLI, agent and payload messages; log
  lines already written keep their original language.
- **Opt-in update check**: “Check for updates” button in the About panel or
  `update-check` command (GitHub Releases API through WinHTTP, timeouts and
  size limit; no automatic background call, no download or execution); when a
  newer version is found, the CLI and the About panel show a clickable link to
  the release.
- **Harmonised About panel** with KeyBacklight Sync and WindowShadowTuner (same
  content and buttons, 480 × 470 window, accented **Close** button, update
  button greyed out while checking), usable with the keyboard: Tab/Shift+Tab
  between links and buttons, Enter/Space to activate, Esc to close, visible
  focus ring (initial focus on **Close**).

## Usage

```powershell
cd bin

.\TraySlimGui.exe              # graphical interface
.\TraySlim.exe on              # hides the chosen icons + starts the agent + autostart
.\TraySlim.exe off             # restores the icons + removes autostart
.\TraySlim.exe status          # full status
.\TraySlim.exe on --log        # same as "on" and enables diagnostic logs
.\TraySlim.exe icons           # shows the chosen icons
.\TraySlim.exe icons volume    # Volume only (default)
.\TraySlim.exe icons volume,network,battery   # combination (or all / none)
.\TraySlim.exe autostart on    # starts the agent with Windows
.\TraySlim.exe autostart off   # removes startup with Windows
.\TraySlim.exe log on          # enables diagnostic logs (live)
.\TraySlim.exe log off         # disables diagnostic logs (live)
.\TraySlim.exe log path        # logs folder
.\TraySlim.exe log open        # opens the logs folder in Explorer
.\TraySlim.exe log clear --yes # clears agent.log / payload.log and their .old files
.\TraySlim.exe compact on      # shrinks application buttons down to icons as the taskbar fills
.\TraySlim.exe compact off     # default Windows buttons
.\TraySlim.exe reorder on      # reorders thumbnails by drag and drop (Windows 11 24H2+, adjacent)
.\TraySlim.exe reorder off     # default thumbnail order
.\TraySlim.exe restart-explorer # restarts Windows Explorer (taskbar) if injection fails
.\TraySlim.exe theme auto      # interface theme: follows Windows
.\TraySlim.exe theme light     # light theme (alias: clair)
.\TraySlim.exe theme dark      # dark theme (alias: sombre)
.\TraySlim.exe lang auto       # language: follows Windows
.\TraySlim.exe lang fr         # French (aliases: francais, french)
.\TraySlim.exe lang en         # English (aliases: english, anglais)
.\TraySlim.exe about           # information, licence, repository, credits
.\TraySlim.exe update-check    # checks for a newer published version (opt-in, network)
.\TraySlim.exe install         # copies to %LOCALAPPDATA%\Programs\TraySlim + Run value
.\TraySlim.exe uninstall       # disables, removes the Run value and deletes installed files (deferred if in use)
.\TraySlim.exe version         # version (aliases: --version, -v)
```

Every graphical option is also available from the command line; any new
feature must keep this GUI/CLI parity:

| Option | Command | Effect |
|---|---|---|
| Hide / restore icons | `on` / `off` | Enables/disables masking, the agent and (for `on`/`off` unless `--keep-autostart`) autostart |
| Restart Explorer | `restart-explorer` | Restarts `explorer.exe` (taskbar and Explorer windows closed then reopened) and relaunches the agent if `Enabled=1`; equivalent button with confirmation in the Startup card |
| System icons to hide | `icons [all\|none\|volume,network,battery]` | Writes `HideIcons` (bits 1=Volume, 2=Network, 4=Battery; default 1); applied live |
| Start with Windows | `autostart on\|off` | Adds/removes only the Run value, without stopping the running agent |
| Diagnostic logs | `log on\|off` (or `on --log`) | Changes `Log` live, without restarting explorer |
| Logs folder / clearing | `log path\|open\|clear [--yes]` | Shows the folder, opens it, or deletes `agent.log`, `payload.log` and `.old` files (`--yes` confirmation required) |
| Adaptive taskbar | `compact on\|off` | Writes `TaskbarCompact` (default 0): shares the space between Start and the notification area by shrinking running application buttons from 180 down to 32 DIP, label hidden below 48 DIP; applied live, active while masking is enabled (`on`) |
| Thumbnail reordering | `reorder on\|off` | Writes `ThumbnailReorder` (default 0): drag and drop between **adjacent** thumbnails (Windows 11 24H2+ only); applied live, order not kept across an explorer restart; if the Windows version or signatures are unsuitable, `status`/the UI state it and `reorder on` returns code 2 |
| Interface theme | `theme auto\|light\|dark` | `auto` follows Windows; aliases `clair` and `sombre`; applied live if the UI is open |
| Application language | `lang auto\|fr\|en` | `auto` follows Windows; aliases `francais`/`french` and `anglais`/`english`; applied live (UI + new log lines) |
| About | `about` | Name, version, GPL-3.0-or-later licence, GitHub repository, credits, “Check for updates” button and clickable release link when applicable (same panel in the UI) |
| Update check | `update-check` | Queries the latest GitHub release (WinHTTP, opt-in, no automatic call/download); returns 0 when up to date or newer version found, 1 on network/HTTP error |
| Install / uninstall | `install` / `uninstall` | Copies the 4 binaries to `%LOCALAPPDATA%\Programs\TraySlim`, creates a Start menu shortcut and points the Run value to them; `uninstall` sets `Enabled=0`, removes the Run value and shortcut, and deletes installed files (files still in use are removed when TraySlim closes; logs kept) |
| Version | `version` (or `--version`, `-v`) | Prints `TraySlim X.Y.Z` (version injected at build time from the Git tag); version is also shown centred at the bottom of the window and in `status` |
| Full status | `status` | Setting, agent, explorer, payload, hidden icons, autostart, logs, taskbar, thumbnails, theme, language, version |

- `on` writes `HKCU\Software\TraySlim\Enabled=1`, installs the
  `TraySlim` value under
  `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` (starts
  `TraySlimAgent.exe` at sign-in) and injects the payload into
  `explorer.exe`. It does not change the log setting, except with `--log`,
  which enables logs (`Log=1`), nor the icon selection.
  `on --keep-autostart` leaves the Run value unchanged (used by the GUI); if
  the agent fails to start, the previous Run value is restored exactly.
- `off` sets `Enabled=0`: the payload immediately restores the icons it hid and
  the taskbar buttons (original labels and widths), the agent stops and the
  Run value is removed. The payload stays loaded in explorer until its next
  restart, with no effect. `off --keep-autostart` keeps the Run value.
- `restart-explorer` (“Restart Explorer” button with confirmation in the GUI)
  kills the taskbar process, starts `explorer.exe` again, then restarts the
  agent if `Enabled=1` so it re-injects the payload; useful after an injection
  failure or a visible icon that was not hidden. Explorer windows and the
  taskbar are closed then reopened; other applications are not closed.
- `compact on` enables adaptive distribution of running application buttons
  between Start and the notification area: width computed from free space,
  clamped between 32 DIP (icon only) and 180 DIP; below 48 DIP the label is
  hidden and the button keeps shrinking down to 32 DIP before Windows shows the
  “...” menu for excess applications. Pinned buttons and Start are left
  unchanged. The change applies live (re-evaluated about every 400 ms and on
  every button update); `compact off` restores the original labels and widths.
  The setting only acts while masking is enabled (`on`).
- `reorder on` allows reordering taskbar thumbnails by drag and drop in the
  XAML list (Windows 11 24H2+ only). If the Windows version is older or the
  hook signatures are not found in `Taskbar.dll`/`Taskbar.View.dll`, the
  command refuses the setting (code 2, explicit message) and `status` as well
  as the UI show “not supported” (`ThumbnailReorderSupport=2` written by the
  payload, greyed-out switch and explanatory subtitle). Otherwise only dropping
  onto an adjacent thumbnail is handled: the dragged thumbnail and its
  neighbour swap places in the task group and the taskbar buttons are reordered
  accordingly. The change
  is read live by the payload without restarting explorer; the order is not
  saved and returns to the Windows order after an explorer restart.
  `reorder off` restores the original drag-and-drop behaviour.
- `install` copies `TraySlim.exe`, `TraySlimAgent.exe`,
  `TraySlimGui.exe` and `TraySlimPayload.dll` to
  `%LOCALAPPDATA%\Programs\TraySlim` (no elevation), creates the
  `%APPDATA%\Microsoft\Windows\Start Menu\Programs\TraySlim.lnk`
  shortcut to the installed UI and points the Run value to the installed
  agent, without starting or closing the running application; `uninstall`
  disables masking and removes autostart and the shortcut. If an installed
  file is in use (UI or agent still open), a detached loop schedules its
  deletion as soon as TraySlim closes; the installed UI closes itself after
  confirmation so removal can proceed. Registry settings and logs are kept.
- The graphical interface does not enable logs when opened: it keeps the
  existing `Log` setting (use `log on|off` to change it). The icon buttons drive
  masking: selecting at least one icon calls
  `TraySlim.exe on --log --keep-autostart` (therefore enabling logs),
  deselecting the last one calls `off --keep-autostart`; while masking is
  disabled no button appears selected and clicking an icon enables it. The
  failure notification is always active (no option). The "Start with Windows"
  switch only drives the Run value, without stopping the running agent; its
  choice is preserved across `on`/`off` because the GUI uses
  `--keep-autostart`. When
  disabled, the icon stays hidden for the current session but will no longer
  be hidden automatically at the next sign-in until the agent is started
  again. Changes made from the CLI (`autostart`, `icons`, `compact`,
  `reorder`, `theme`, `lang`) are reflected live in an open UI.

### Diagnostic logs

Diagnostic logs are enabled by `on --log`, `log on`, or by selecting an icon in
the graphical interface (can be changed live without restarting explorer):

- `%LOCALAPPDATA%\TraySlim\agent.log`
- `%LOCALAPPDATA%\TraySlim\payload.log`
- `HKCU\Software\TraySlim`: `Enabled`, `HideIcons`,
  `TaskbarCompact`, `ThumbnailReorder`, `ThumbnailReorderSupport`, `Log`,
  `HookPid`, `HookEarly`, `HookUnsupported`, `AppliedPid`, `Kick`,
  `LastInjectStep`, `LastInjectError`, `GuiX`, `GuiY`, `GuiWidth`, `GuiHeight`,
  `GuiTheme`, `Lang`.

Logs are capped at ~2 MiB (the previous file is rotated to `.old`) and the UI
only reads their tail (last 250 lines). In the UI, the underlined
`Agent (agent.log)` and `Payload (payload.log)` headings are clickable (opens
Explorer with the file selected); the trash button at the top of the Logs card
clears the application logs after confirmation (same files as
`log clear --yes`).

## How it works

1. `TraySlimAgent.exe` (resident windowless agent) finds the
   `explorer.exe` process owning `Shell_TrayWnd` and injects
   `TraySlimPayload.dll` into it (`OpenProcess` + `CreateRemoteThread` +
   `LoadLibraryW`, same user).
2. The payload automatically detects the
   `winrt::SystemTray::implementation::IconView::IconView(void)` constructor in
   `SystemTray.dll` by scanning executable sections for its 30-byte signature
   (no hard-coded address or build timestamp). It installs a `MinHook` hook on
   it. On each `Loaded` event of a taskbar `IconView`, it identifies the icon
   type: `SystemTray.BatteryIconContent` for Battery, otherwise the
   `TextBlock` (`InnerTextBlock`) glyph for Volume, Network or Battery (glyph
   lists from the Windhawk mod). If the icon is selected and the setting is
   enabled, it hides its content (`Collapsed`, `IsEnabled=false`) and
   recomputes the `ControlCenterButton` panel layout (WrapGrid or StackPanel).
   The payload remembers per icon whether it hid it itself (`hiddenByUs`) so
   it only restores icons it changed and does not reveal an icon Windows was
   already hiding.
3. `SystemTray.dll` loads about 2 s after explorer starts. If the payload is
   injected after `SystemTray.dll` has loaded, existing icons miss the hook:
   the payload reports it (`HookEarly=0`) and the agent then restarts explorer
   up to two times so it can inject early (`HookEarly=1`), only when explorer
   has just started (less than 2 minutes ago); otherwise it logs a warning,
   shows a failure notification and asks to restart explorer
   manually so open windows are not closed. This is the typical sign-in case:
   icons are hidden ~4–5 s after sign-in, with a brief explorer restart. If the
   `SystemTray.dll` signature is missing or ambiguous, or if `MH_CreateHook`
   fails, the payload writes `HookUnsupported=pid`: the agent gives up with a
   single notification, without restarting explorer.
4. The agent automatically re-injects into any new explorer instance (manual
   taskbar restart, etc.) and checks via `AppliedPid` that the setting is
   actually handled; after two ineffective restarts or a denied restart
   (explorer running too long), it gives up and raises the failure notification
   (system balloon via `Shell_NotifyIcon`, no elevation). After a quick `off`
   then `on`, it asks the already loaded payload to republish its state
   (`Kick`) instead of treating it as a failure.

Masking only affects the selected notification area system icons. The volume
slider in the Quick Settings flyout and third-party icons (for example
EarTrumpet) are not modified. In adaptive taskbar mode, only running
application buttons (with visible labels) shrink, progressively down to an
icon; pinned buttons and Start keep their Windows size.

For `TaskbarCompact=1` (with `Enabled=1`), the payload also hooks
`ITaskbarButton::get_MinScalableWidth` and `TaskListButton::UpdateVisualStates`
in `Taskbar.View.dll`. On each evaluation (layout change, window open/close,
about every 400 ms) the payload walks the active children of
`TaskbarFrameRepeater`, identifies running application buttons with a label,
computes the free space between Start and the right-hand extension
(notification area) and shares it among them: width clamped to `[32, 180]`
DIP, `LabelControl` hidden below 48 DIP. The original width and label
visibility are remembered per button just before TraySlim first modifies it,
then restored when the option is disabled or on `off`; a button TraySlim did
not modify is left untouched (a pinned button that becomes running keeps its
current Windows size).

For `ThumbnailReorder=1` (Windows 11 24H2+ only), the payload hooks thumbnail
creation (`TaskItemThumbnail`), thumbnail list retrieval
(`TaskGroup::Thumbnails`) and drag and drop in `Taskbar.View.dll`
(`HoverFlyoutModel::TargetItemKey`, `TaskItemThumbnailList::OnPointerMoved`,
`FlyoutFrame::UpdateFlyoutPosition`), as well as button reordering and the
task filter in `Taskbar.dll` (`CTaskListWnd`, `TaskItemFilter`,
`CTaskBtnGroup`) and `comctl32!DPA_GetPtr`. When a thumbnail is dropped onto
one of its two neighbours (XAML states `Pressed`/`RequestingAttentionPressed`
and hover), it swaps the matching tasks in the group then re-inserts the
shifted buttons in the taskbar; thumbnail and button order therefore stay
consistent during the session.

## Building

```bat
build.cmd
```

Requirements:

- Visual Studio Build Tools with the C++ x64 workload (discovered through
  `vswhere.exe`, fallback to Visual Studio 2019 Build Tools); latest C++
  standard supported by the compiler (`/std:c++23` or `/std:c++23preview` with
  a recent Visual Studio, `/std:c++20` fallback; payload kept on `/std:c++17`
  for the C++/WinRT SDK headers);
- Windows SDK 10.0.19041.0 with the C++/WinRT headers
  (`Include\10.0.19041.0\cppwinrt`);
- MinHook 1.3.3 vendored in `third_party\minhook` (BSD 2-Clause,
  `third_party\minhook\LICENSE.txt`).

Outputs in `bin\`: `TraySlim.exe` (CLI), `TraySlimAgent.exe`
(windowless agent), `TraySlimGui.exe` (graphical interface) and
`TraySlimPayload.dll`.

Close the UI and the agent before rebuilding (running `.exe` files are locked
by Windows). If `TraySlimPayload.dll` is already loaded in explorer, the
script cannot overwrite it: it writes the new file to
`bin\TraySlimPayload.dll.new` and prints a warning. Procedure:

```powershell
.\bin\TraySlim.exe off
Stop-Process -Name explorer -Force   # or sign out
# wait for explorer to restart, run build.cmd again, then:
.\bin\TraySlim.exe on
```

Version: Git tags `vX.Y.Z` are the single source of truth. `tools\version.ps1`
generates `build\Version.generated.h` (`APP_VERSION` in CI; otherwise latest
tag with `-dev`/`-dirty` suffix when HEAD is not exactly on a tag). No version
file is committed. CI (`.github/workflows/release.yml`): push to `main`
touching `src/**`, `build.cmd`, `tools/**` or `.github/workflows/**` (and
manual dispatch) → build, unit tests and smoke test; if the push touches
`src/**` or `build.cmd`, next patch tag `vX.Y.Z` and release (binaries,
payload, README and CHANGELOG FR/EN, `LICENSE`, `SHA256SUMS.txt`, portable
zip) once the binary version matches the tag; pull requests run build and
tests without release. Actions are pinned to commit SHAs and Dependabot
updates them weekly.

## Compatibility

Targeted `SystemTray.dll` (verified in `src\payload\TraySlimPayload.cpp`):

| Item | Value |
|---|---|
| Module | `C:\Windows\SystemApps\MicrosoftWindows.Client.Core_cw5n1h2txyewy\SystemTray.dll`, version 2610.23000.0 (Windows 11 26H2, build 26300.10253) |
| Detection | 30-byte signature of the `IconView::IconView(void)` constructor scanned in executable sections; must be **unique** |
| Signature | `48 89 5C 24 10 48 89 74 24 18 55 57 41 54 41 56 41 57 48 8D 6C 24 C9 48 81 EC 90 00 00 00` |
| RVA observed on this build | `0x3AE28` (logged when installing the hook, not hard-coded) |

If `SystemTray.dll` does not contain exactly one occurrence of the signature
(Windows update, another build), the hook **refuses to install** (no crash),
logs the number of matches, the module `TimeDateStamp` and size, writes
`HookUnsupported=pid` and icons are not hidden; the agent then gives up with
one notification, without restarting explorer. To update:

1. Fetch the public symbols of `SystemTray.dll` from the Microsoft symbol
   server (the PDB contains the private symbol
   `winrt::SystemTray::implementation::IconView::IconView(void)`; PDB
   identifier/age are in the PE debug directory, e.g. with
   `dumpbin /headers`).
2. Resolve the symbol address (DbgHelp `SymLoadModuleExW` +
   `SymEnumSymbolsW`), derive the RVA, then extract the first bytes of the
   constructor (prologue + stack frame) with `dumpbin /disasm /range:...`.
3. Update `kCtorSignature` in the payload (checking it remains unique in
   `.text`), then rebuild.

Targeted `Taskbar.View.dll` (adaptive taskbar mode):

| Item | Value |
|---|---|
| Module | `C:\Windows\SystemApps\MicrosoftWindows.Client.Core_cw5n1h2txyewy\Taskbar.View.dll`, version 2610.27000.0 (Windows 11 26H2, build 26300.10253) |
| Hook 1 | `ITaskbarButton::get_MinScalableWidth` (TaskListButton), 32-byte signature `48 89 5C 24 10 57 48 83 EC 20 48 8B FA 48 8B D9 48 8D 81 CC 03 00 00 B9 EC 03 00 00 48 85 DB 48`, observed RVA `0x121900`, must be **unique** |
| Hook 2 | `TaskListButton::UpdateVisualStates`, 32-byte signature `48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 54 41 55 41 56 41 57 48 8D 68 A1 48 81 EC 00`, observed RVA `0x41B10`, must be **unique** |
| Effect | Adaptive distribution of space between Start and the notification area: running application button width clamped between 32 DIP (icon only) and 180 DIP, `LabelControl` hidden below 48 DIP; original state restored per button |

If either `Taskbar.View.dll` signature is missing or ambiguous, the payload
logs it (module timestamp and size), does not install the affected compact
hook and taskbar buttons stay unchanged; system icon masking keeps working. To
update: same steps as above with symbols
`winrt::impl::produce<winrt::Taskbar::implementation::TaskListButton,winrt::Taskbar::ITaskbarButton>::get_MinScalableWidth`
and `winrt::Taskbar::implementation::TaskListButton::UpdateVisualStates`, then
update `kMinScalableWidthSignature` and `kUpdateVisualStatesSignature`.

Thumbnail reordering (Windows 11 24H2+ only):

| Item | Value |
|---|---|
| Modules | `Taskbar.dll` 10.0.10011.16384 (`TaskItemThumbnail` 7-parameter constructor, `TaskGroup::Thumbnails`, `TaskItemFilter::IsTaskAllowed`, `CTaskListWnd::HandleExtendedUIClick`/`TaskInclusionChanged`, `CTaskListWnd::_GetTBGroupFromGroup`, `CTaskBtnGroup::GetGroupType`/`IndexOfTaskItem`, `CTaskGroup::GetNumItems`, thumbnail vector `Size`/`GetAt`) ; `comctl32.dll` (`DPA_GetPtr`, `DPA_DeletePtr`, `DPA_InsertPtr`) ; `Taskbar.View.dll` 2610.27000.0 (`HoverFlyoutModel::TargetItemKey`, `TaskItemThumbnailList::OnPointerMoved`, `FlyoutFrame::UpdateFlyoutPosition`) |
| Detection | unique byte signatures in executable sections (no hard-coded RVA or timestamp); `ITaskListUI` vtable found by locating the `CTaskListWnd::TaskInclusionChanged` pointer at slot 14 |
| WinUI 2 access | raw COM calls on `IItemsRepeater` and `IItemsSourceView` (IIDs and vtable slots, no WinUI 2 C++/WinRT projection) |
| Effect | drag and drop between **adjacent** thumbnails only: swaps the two tasks in the group and re-inserts the buttons in the taskbar; order not kept across an explorer restart |

Known limitations:

- Per-session/per-user tool (`HKCU`); must be enabled separately for each
  Windows account.
- DLL injection into `explorer.exe` may be flagged by antivirus/EDR software
  (generic injector behaviour).
- A missing or ambiguous hook signature never restarts explorer
  (`HookUnsupported=pid`, single notification); only injection failures or a
  late hook may still restart explorer up to two times when it has just
  started (no infinite loop).
- The early hook is installed inside the `SystemTray.dll` load notification
  (under the loader lock): registry/log writes are deferred outside that lock,
  but MinHook installation itself keeps a very rare residual risk of stalling
  explorer startup.
- Automatic detection relies on the exact constructor signature of a given
  `SystemTray.dll` version: a Windows update usually changes the binary and
  requires updating `kCtorSignature`.
- Adaptive taskbar mode targets `Taskbar.View.dll` 2610.27000.0 through two
  signatures (same version limitation); bounds are fixed (32 to 180 DIP, label
  hidden below 48 DIP) and the setting only acts while masking is enabled
  (`on`). Once every running application is at 32 DIP, Windows’ “...” menu is
  still used for applications that no longer fit. Vertical and secondary
  (multi-monitor) taskbars were not tested.
- Thumbnail reordering targets the Windows 11 24H2+ XAML path only (no Win10
  path or `TaskListThumbnailWnd`): only **adjacent** thumbnails can be swapped
  and the order is not kept across an explorer or Windows restart. A Windows
  version older than 24H2 or a missing/ambiguous signature in
  `Taskbar.dll`/`Taskbar.View.dll` does not prevent icon masking; reordering is
  then reported as not supported (`status`, UI with greyed-out switch,
  `ThumbnailReorderSupport=2` and log). Secondary (multi-monitor) taskbars were
  not tested.
- Network/Battery identification relies on the Segoe Fluent glyphs listed by
  the Windhawk mod; an unknown glyph on an icon already hidden by the payload
  stays hidden while `Enabled=1` and is restored on `off`.
- The failure notification uses a system balloon (`Shell_NotifyIcon`): its
  display depends on Windows settings (notifications, Do Not Disturb); the
  failure path and its log were verified, the visual balloon was not checked
  with Do Not Disturb enabled.
- Logs can be cleared from the UI or with `log clear --yes` while the
  agent/payload are running (rotation and new writes recreate the file); a
  temporarily locked file shows an error message.
- The automated check `tools\check_volume_icon.ps1` uses UI Automation (the
  localised accessible name of the system button — FR/EN/DE/ES/IT/PT/PL/RU/
  JA/KO, overridable with `-NamePattern`; exit code 3 “unsupported language”
  otherwise).
- Not validated: Windows whose system language is neither French nor English
  (`Auto` then falls back to English), a full Windows restart and another
  user account.
- CLI smoke test: `powershell -File tools\smoke_test.ps1` (55 checks; backs up
  and restores `Log`, `GuiTheme`, `Lang`, `HideIcons`,
  `TaskbarCompact`, `ThumbnailReorder`, `ThumbnailReorderSupport` and the Run
  value; does not touch `Enabled` or logs); GUI smoke test (PowerShell 7):
  `pwsh -File tools\smoke_test_gui.ps1` (11 UIA checks of buttons, removed
  options, close and geometry restore; `SKIP` in CI, the GitHub runner not
  offering an interactive desktop usable by UIA); local payload integration test:
  `pwsh -File tools\smoke_test_payload.ps1` (7 checks: `on --log`, hooks and
  AppliedPid, masking active, `off`, reset to zero; `SKIP` in CI; restores
  registry and Run value); log
  classifier, log tail reader, update-check and agent decision self-tests:
  `build\test_log_classifier.exe` (35 cases), `build\test_log_io.exe`,
  `build\test_update_check.exe` and `build\test_agent_policy.exe` (19 cases);
  all are also run by GitHub Actions (`.github\workflows\release.yml`).
- `restart-explorer` limitations: Explorer windows and the taskbar are closed
  then reopened (other applications stay open); the GUI asks for confirmation;
  on failure, check the logs.

## Files

```
build.cmd                              build (icon resource included)
tools\version.ps1                      generates build\Version.generated.h from Git tags / APP_VERSION
.github\workflows\release.yml          GitHub Actions CI (PR and push build/tests; patch release on main if src/build.cmd)
.github\dependabot.yml                 weekly GitHub Actions updates
src\common\Lang.h                     shared language setting (Lang, Auto/FR/EN)
src\common\Common.h                   shared constants, paths and helpers
src\common\Version.h                  version macros from Version.generated.h
src\common\UpdateCheck.cpp/.h         opt-in update check (WinHTTP)
src\gui\LogClassifier.h               FR/EN log line classifier
src\gui\LogIo.h                       log tail reader + sliding window update
src\payload\TraySlimPayload.cpp      injected DLL (hook + XAML masking)
src\injector\TraySlim.cpp             CLI + agent (same source, /DAGENT)
src\injector\AgentPolicy.h            agent decisions (offline-testable)
src\gui\TraySlimGui.cpp               GDI+ UI (theme, accent, language, logs)
src\TraySlim.rc                       icon resource for the .exe files
src\TraySlim.ico                      multi-size icon (16 to 256 px)
assets\appicon.png                     1024 px source icon
tools\make_icon.py                     regenerates appicon.png and the .ico (Pillow)
tools\check_volume_icon.ps1            UIA check of the icon visibility
tools\smoke_test.ps1                   CLI smoke test (options and error codes)
tools\smoke_test_gui.ps1               GUI smoke test (UIA, buttons and removed options)
tools\smoke_test_payload.ps1           local payload integration test (hooks, masking, on/off)
tools\test_log_classifier.cpp          log classifier self-test
tools\test_log_io.cpp                  log tail reader / sliding window self-test
tools\test_update_check.cpp            offline update-check test (version compare + tag parsing)
tools\test_agent_policy.cpp            agent decision self-test
third_party\minhook\                   MinHook 1.3.3 (BSD 2-Clause)
LICENSE                                GPL-3.0
AGENTS.md                              project instructions (French only)
CHANGELOG.md                           version history and errors/issues (French)
CHANGELOG.en.md                        version history and errors/issues (English)
README.md                              French README
README.en.md                           English README (this file)
```

## Acknowledgements

This project builds on third-party work and projects:

- **m417z** for the Windhawk mod **“Taskbar tray system icon tweaks”**
  ([ramensoftware/windhawk-mods](https://github.com/ramensoftware/windhawk-mods),
  GPL-3.0): Volume, Network and Battery glyph lists, `ControlCenterButton`
  panel layout logic (WrapGrid/StackPanel) and the `IconView::IconView(void)`
  constructor hook approach.
- **m417z** for the Windhawk mod **“Taskbar Thumbnail Reorder”** (same
  `ramensoftware/windhawk-mods` repository, GPL-3.0): taskbar thumbnail
  drag-and-drop reordering logic (Windows 11 24H2+ XAML path), hooks in
  `Taskbar.dll`, `Taskbar.View.dll` and `comctl32.dll`.
- **Windhawk** ([ramensoftware/windhawk](https://github.com/ramensoftware/windhawk)),
  the Windows modding platform for which that mod was designed and which
  served as a reference.
- **MinHook** by Tsuda Kageyu
  ([TsudaKageyu/minhook](https://github.com/TsudaKageyu/minhook),
  BSD 2-Clause): function hooking library used by the payload.
- **Pillow** (Python Imaging Library) for icon generation
  (`tools\make_icon.py`).

## License

Copyright © 2026 Jean-Cyril Poiraud <jclgms@gmail.com>.

GPL-3.0-or-later (`LICENSE`). Glyph detection, `ControlCenterButton` panel
layout and the `IconView` constructor hook are adapted from the Windhawk mod
“Taskbar tray system icon tweaks” by m417z, and thumbnail drag-and-drop
reordering from the Windhawk mod “Taskbar Thumbnail Reorder” by the same author
(https://github.com/ramensoftware/windhawk-mods, GPL-3.0).
MinHook is distributed under BSD 2-Clause (`third_party\minhook\LICENSE.txt`).
