# Changelog — TraySlim

[Français](CHANGELOG.md) | **English**

All dates are in YYYY-MM-DD format.

> **⚠️ Convention**: in each version, the **"Errors and issues"** section appears first and clearly flags what broke, regressed or remains limited (✅ fixed, ⚠️ open limitation, ❌ untested).


## ⚠️ Known issues (current state)

- ❌ **Untested**: full Windows restart (only the Run key and a fresh explorer were simulated) and another user account.
- ❌ **Untested**: physically unplugging a monitor (fallback behavior simulated with an off-screen position and an oversized window).
- ❌ **Untested**: changing scaling live through Windows Settings (the same `WM_DPICHANGED` is already validated by moving between the two monitors).
- ⚠️ **Early hook under loader lock**: the MinHook installation in the `SystemTray.dll` load notification remains under loader lock (necessary to precede icon creation); registry/log writes are deferred outside that lock.
- ⚠️ **"Start with Windows" disabled**: the icon remains hidden for the current session, but no longer automatically at the next logon until the agent is restarted.
- ⚠️ **Version dependency**: the hook targets `SystemTray.dll` 2610.23000.0 and `Taskbar.View.dll` 2610.27000.0 (Windows 11 26H2, build 26300.10253) and detects functions by signature; with another version, the affected hook refuses to install (hiding or compact mode unavailable); for masking, the agent then gives up without restarting explorer (`HookUnsupported`).
- ⚠️ **Antivirus/EDR**: DLL injection into `explorer.exe` may be flagged (generic injector-like behavior).
- ⚠️ **Rebuilding**: running `TraySlimGui.exe` and `TraySlimAgent.exe` lock their file (LNK1104), and `TraySlimPayload.dll` loaded in explorer cannot be overwritten (new file written as `.new`). Close the UI, stop the agent and run `off` + restart explorer before rebuilding.
- ⚠️ **Width (600 DIP)**: window widened to show the full labels and fit the icon pictograms; long log lines wrap.
- ⚠️ **Help tooltip**: the "?" next to Install uses the standard Windows tooltip control (light background even with the application's dark theme) and appears on hover; the button's accessible text is defined for screen readers.
- ⚠️ **Adaptive taskbar**: fixed bounds 32–180 DIP (label hidden below 48 DIP), active only when hiding is enabled (`on`), not tested on a vertical or secondary taskbar (multi-monitor); the Windows "..." menu is still used when all buttons are at 32 DIP.
- ⚠️ **Thumbnail reordering**: Windows 11 24H2+ only, XAML path (`Taskbar.dll` 10.0.10011.16384, `Taskbar.View.dll` 2610.27000.0, `comctl32!DPA_GetPtr`); adjacent thumbnails only, order not kept across an explorer or Windows restart, vertical/secondary taskbars untested; a Windows version older than 24H2 or a missing/ambiguous signature does not prevent masking but is reported as not supported in `status`, the UI (greyed-out switch) and the log (`ThumbnailReorderSupport=2`).
- ⚠️ **Restarting Explorer**: `restart-explorer` and the “Restart Explorer” button close the taskbar and Explorer windows (other applications stay open); the UI asks for confirmation.

## 2026-12-25 — Version 1.4.7: Explorer restart, audit fixes and GUI tests

### ⚠️ Errors and issues

- ⚠️ **Restarting Explorer**: the "Restart Explorer" button (confirmation required) and `TraySlim.exe restart-explorer` close the taskbar and Explorer windows, then restart `explorer.exe` and the agent if `Enabled=1`; other applications are not closed. On failure, check the logs.
- ⚠️ **Untested**: full Windows restart, another user account, vertical/secondary taskbars; GUI smoke test run locally with PowerShell 7 (`pwsh`) in an interactive session; on the GitHub runner the window opens but UIA exposes no descendant control (run `51697277572`), so the script exits with `SKIP` in CI.
- ⚠️ **Payload smoke test**: `tools\smoke_test_payload.ps1` is a local interactive integration test (not run in CI, where it exits with `SKIP`); it briefly restarts the agent and masking, then restores the registry and Run value.

### New features

- **Restart Explorer**: `TraySlim.exe restart-explorer` command and “Restart Explorer” button in the Startup card (with confirmation) to re-inject the payload after an injection failure or an icon that was not hidden. The command restarts the agent if `Enabled=1`; `help` entry and GUI/CLI parity documented.
- **`--keep-autostart`**: `on [--log] [--keep-autostart]` and `off [--keep-autostart]` leave the Run value unchanged; the GUI uses them so icon buttons never affect the “Start with Windows” choice. `on` accepts options in any order and rejects duplicates.

### Fixes

- **GUI (`WndProc`)**: missing returns after the `WM_LBUTTONDOWN` and `WM_SETCURSOR` branches (undefined behavior, C4715 warning on every build) fixed with `DefWindowProcW`.
- **Install**: preflight of the 4 replaceable targets, copy to `.new` files, then `.bak` backup of targets and replacement with full rollback (including when writing the Run value fails); `uninstall` validates the folder before disabling and reports when the folder is kept for other files.
- **`restart-explorer`**: checks the `LaunchAgent()` result and returns 1 with a message if the agent could not be restarted; the UI error text matches.
- **`on`**: previous Run value and type are saved and restored if writing or starting the agent fails.
- **GUI CLI wait**: `RunCliWaitCode` terminates the child after the 15 s timeout instead of letting it continue in the background after an error message.
- **Deferred uninstall**: replaced the `cmd.exe` loop (30 s, `%` expansion, `cmd.exe` resolved through PATH) by a detached PowerShell script encoded in Base64 (decoded path, deletion as soon as files are released, no short deadline).
- **Payload log**: concurrent writes serialized by a mutex and file opened with `FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE` (no lost line when UI/watcher write simultaneously).
- **UI**: when masking is disabled no icon button appears selected and clicking an icon enables it; no asynchronous Run restore after `off` (race removed by `--keep-autostart`); accessible names of width/reorder buttons aligned with the new labels.
- **Logs**: `LogClassifier` recognises `incomplet`/`incomplete` (hook installation failures) and 2 test cases were added.
- **Attribution**: m417z’s “Taskbar Thumbnail Reorder” mod (GPL-3.0) is now credited in `TraySlim.exe about` and the About panel, as in the README.
- **CI**: `release` job restricted to `refs/heads/main`; CLI smoke test adapts to the Windows build and tests the `ThumbnailReorderSupport=2` refusal; GUI smoke test (`tools\smoke_test_gui.ps1`, 11 UIA checks) added to PR and release jobs; it exits with `SKIP` in CI because the GitHub runner provides no interactive desktop usable by UIA (verified on run `51697277572`); new local integration `tools\smoke_test_payload.ps1` (7 checks, `SKIP` in CI).
- **Payload**: removed duplicate `PostTaskbarReapply()` for a single `TaskbarCompact` change; adaptive recomputation is also triggered by the repeater's `SizeChanged`, with the periodic fallback slowed to 1 s (instead of 400 ms).
- **About**: `update-check` result is no longer heap-allocated and passed through `PostMessage` (possible leak when closing during a check); global mutex-protected result, request generation and atomic target window.
- **Versions**: `tools\version.ps1` selects the latest global tag (`git tag --sort=-version:refname`) instead of only a reachable tag, consistent with CI; changelog section aligned with the next `1.4.7` version (tag `v1.4.6` already exists).
- **Lean**: single `kInstalledFiles` list shared by `install`, `uninstall` and deferred removal.
- **Documentation**: FR/EN README, CHANGELOG and `AGENTS.md` updated (all commands, tests and limitations).

### Tests

- `build.cmd` OK without C4715 warning (only the SDK C++/WinRT header C4002 remains); `test_log_classifier` (35 cases), `test_log_io`, `test_update_check`, `test_agent_policy` (19 cases), `smoke_test.ps1` (55 checks), `pwsh -File tools\smoke_test_gui.ps1` (11 checks), `pwsh -File tools\smoke_test_payload.ps1` (7 checks) OK.
- Real Windows 11 test: new UI checked by screenshot (“Restart Windows Explorer” row, full buttons and About credits); UIA click on Volume (deselect: `Enabled=0`, `HideIcons=0`, Run value unchanged; reselect: `Enabled=1`, `HideIcons=1`, Run value unchanged, masking active); “Restart Explorer” button with confirmation (IDYES): new explorer, agent restarted, payload hooked early. Install/uninstall test in a temporary `LOCALAPPDATA`/`APPDATA` environment: install OK (no leftover `.bak`), `install` with a locked file refused without changing any of the 4 files, `uninstall` with a locked file scheduled removal and the detached PowerShell deleted the folder after release; registry restored. Local payload test: hooks, `AppliedPid`, masking active then `off` and reset to 0.
- Initial state restored (registry, agent and UI started from `bin`, explorer restarted; single agent, reordering disabled).

## 2026-12-23 — Version 1.4.5: taskbar thumbnail reordering

### ⚠️ Errors and issues

- ⚠️ **Windows 11 24H2+ only**: targets the taskbar XAML path (hooks in `Taskbar.dll`, `Taskbar.View.dll` and `comctl32!DPA_GetPtr`); neither Windows 10 nor the legacy taskbar is supported. On an unsupported version, the hooks are not installed, `status` and the UI state it explicitly (greyed-out switch and "not supported" subtitle), `reorder on` refuses the setting (code 2) and the log reports it.
- ⚠️ **Adjacent thumbnails only**: only dropping a thumbnail onto one of its two neighbours swaps the applications; a drop further away is ignored; the chosen order is not kept across an explorer or Windows restart.
- ⚠️ **Version dependency**: unique byte signatures in `Taskbar.dll` 10.0.10011.16384 and `Taskbar.View.dll` 2610.27000.0; a Windows update may require updating them. A missing or ambiguous signature does not prevent icon masking; reordering is then reported as not supported (`status`, UI, `ThumbnailReorderSupport=2` and log).
- ⚠️ **Untested**: vertical or secondary (multi-monitor) taskbars, full Windows restart, another user account.

### New features

- **Taskbar thumbnail reordering** (`reorder on|off`, `ThumbnailReorder`, “Reorder windows in the taskbar” setting in the Masking card): drag and drop a thumbnail onto an adjacent thumbnail in the XAML list (Windows 11 24H2+) to swap the two applications in the group and reorder the taskbar buttons. Applied live without restarting explorer, independent from masking; order not kept across a restart. Adapted from the Windhawk mod “Taskbar Thumbnail Reorder” by m417z (GPL-3.0, attribution kept).
- **Hooks**: `TaskItemThumbnail` constructor, `TaskGroup::Thumbnails`, `TaskItemFilter::IsTaskAllowed`, `CTaskListWnd::HandleExtendedUIClick`/`TaskInclusionChanged`, `CTaskListWnd::_GetTBGroupFromGroup`, `CTaskBtnGroup::GetGroupType`/`IndexOfTaskItem`, `CTaskGroup::GetNumItems`, vector `Size`/`GetAt` in `Taskbar.dll`; `DPA_GetPtr`/`DPA_DeletePtr`/`DPA_InsertPtr` in `comctl32.dll`; `HoverFlyoutModel::TargetItemKey`, `TaskItemThumbnailList::OnPointerMoved`, `FlyoutFrame::UpdateFlyoutPosition` in `Taskbar.View.dll`. WinUI 2 accessed through raw COM calls (`IItemsRepeater`, `IItemsSourceView`), without the C++/WinRT projection.
- **UI and CLI**: switch and “Reduce width in the taskbar” row, then switch and “Reorder windows in the taskbar” row in the Masking card (enlarged window: minimum height 866 DIP, default height 916 DIP), `reorder on|off` command (refused with code 2 when unsupported), "Thumbnails" line in `status` showing "not supported" when the Windows version or signatures are unsuitable, `help` entry; live synchronisation with the payload through `ThumbnailReorder`. The payload checks the Windows version (`RtlGetVersion`, build 26100 minimum), does not install hooks outside 24H2+, writes `ThumbnailReorderSupport` (0 pending, 1 hooks installed, 2 unsupported) and the UI greys out the switch with an explanatory subtitle.
- **Simplified UI**: removed the global “Hide system icons” switch — the Volume / Network / Battery icon buttons now enable or stop masking (at least one selected icon runs `on --log`, deselecting the last runs `off`); removed the failure notification option, always active (`notify on|off`, `Notify` and the matching `status` line removed from UI and CLI); renamed “Icons to hide in the notification area” (subtitle “System icons at the bottom right.”), “Reduce width in the taskbar” and “Reorder windows in the taskbar”; wider card spacing (12 DIP gap) and window widened to 600 DIP so the full labels fit.
- **Documentation**: FR/EN README (synthetic “In short” summary, feature, GUI/CLI parity, compatibility, limitations, credits/licence) and FR/EN CHANGELOG; `tools\smoke_test.ps1` extended (`ThumbnailReorder` backup/restore) and updated (`notify` option removed, 49 checks).

### Tests

- `build.cmd` OK; `test_log_classifier` (33 cases), `test_log_io`, `test_update_check`, `test_agent_policy` (19 cases), `smoke_test.ps1` (49 checks) OK.
- Real test on Windows 11: rebuilt payload loaded in a new explorer, hooks logged as installed in `Taskbar.dll`, `Taskbar.View.dll` and `comctl32!DPA_GetPtr`; `reorder on` then drag and drop of Outlook's first thumbnail onto the second: taskbar buttons swapped order, then reverse drag restored the order; `reorder off` and reorder switch toggle checked (`ThumbnailReorder -> 0/1` in the log); "not supported" indication checked by forcing `ThumbnailReorderSupport=2` (`status`, `reorder on` code 2, greyed-out switch) then restoring the payload's value; UI checked by screenshot (full labels, spaced cards, no activation switch or notification option) and UIA click on Volume (deselect: `Enabled=0`, `HideIcons=0`; reselect: `Enabled=1`, `HideIcons=1`, masking active); initial state restored (registry, installed agent and UI, explorer restarted, original Outlook order).

## 2026-12-23 — Version 1.4.4: keyboard-usable About panel

### ⚠️ Errors and issues

- ✅ **About panel**: keyboard navigation now available (Tab/Shift+Tab between the repository link, the release link, "Check for updates" and "Close", Enter/Space to activate, Esc to close, visible focus ring, initial focus on **Close**); the gap reported in 1.4.3 is fixed.

### Fixes

- **About panel**: keyboard focus skips the absent release link and the update button while checking, and returns to **Close** if the release link disappears.

### Tests

- `build.cmd` OK; `tests\smoke_test.ps1` OK; visual check of the focus ring and of Tab (repository link, update button), Esc, Enter/Space on **Close**, Enter on "Check for updates" (status and release link shown, focus moved to **Close** while checking); payload active in explorer.

## 2026-12-22 — Version 1.4.3: audit fixes (migration removed, agent, taskbar, uninstall)

### ⚠️ Errors and issues

- ⚠️ **Migration removed**: automatic copy from `HKCU\Software\SoundIconHider` (registry, Run value, logs folder, shortcut) is no longer performed; it had already been done on the only affected machine.
- ⚠️ **About panel**: keyboard navigation still missing (not addressed in this version).
- ⚠️ **Untested**: full Windows restart, another user account, vertical/secondary taskbars (unchanged).
- ⚠️ **Taskbar**: the fix for pinned buttons becoming running is verified by build and payload log, not by a real pinned → running visual switch.

### Fixes

- **Agent**: a quick `off` then `on` no longer counts as a failure; the new agent waits for the mutex to be released and the old one asks the already hooked payload to republish its state (`Kick`). A stale `AppliedPid` is no longer trusted without checking that the DLL is loaded (`IsPayloadLoaded`).
- **Unsupported hook**: the payload writes `HookUnsupported=pid` (missing/ambiguous signature or MinHook failure); the agent gives up with a single notification, without restarting explorer.
- **Taskbar**: original width and visibility are saved just before the first modification; only buttons modified by TraySlim are restored and others are left untouched.
- **Uninstall**: remaining files still in use are removed by a detached windowless loop as soon as TraySlim closes; the installed UI closes itself after confirmation so removal can proceed.
- **UI**: “No icons selected.” subtitle when `HideIcons=0` instead of “Waiting for the agent…”.
- **CI**: push to `main` touching `tools/**` or `.github/workflows/**` → build and tests without release; patch release only when `src/**` or `build.cmd` changes; `build\test_agent_policy.exe` added to tests.
- **Misc**: `update-check` reports “network error” instead of “HTTP 0” when the status header query fails; `build.cmd` handles a missing `VCToolsVersion`; shared constants, paths and helpers in `src\common\Common.h`, agent decisions in `src\injector\AgentPolicy.h`, unified log clearing (same retries in GUI/CLI), `LogClassifier` recognises “non pris en charge”.

### Tests

- `build.cmd` OK; `test_log_classifier` (33 cases), `test_log_io`, `test_update_check`, `test_agent_policy` (19 cases), CLI smoke test (49 checks) OK.
- Deferred removal tested in an isolated folder (locked file then released: folder deleted), registry values restored.
- “No icons selected.” subtitle checked by screenshot; quick `off` then `on`: same explorer pid, single agent, masking active, no failure notification; new payload loaded in explorer (hooks `MinScalableWidth`, `UpdateVisualStates`, `IconView` installed), Volume hidden (`check_volume_icon.ps1`: VOLUME ABSENT).

## 2026-12-22 — Version 1.4.2: opt-in update check, tag-based versioning and shared CI

### ⚠️ Errors and issues

- ⚠️ **Network required**: `update-check` and the "Check for updates" button query the GitHub Releases API (`api.github.com`) via WinHTTP; offline or on a non-200 HTTP response, the check fails cleanly (code 1, explicit message). No download or automatic execution; the check is never started at startup.
- ⚠️ **Locked payload**: if `bin\TraySlimPayload.dll` is loaded in explorer, the new file stays as `.new` until an `off` then an explorer restart (unchanged procedure).
- ⚠️ **Untested**: full Windows restart, another user account, and display of the enlarged About panel on other themes/DPI.
- ⚠️ **Local version**: without an exact tag on HEAD, the local binary displays `X.Y.Z-dev-dirty`; CI injects the clean version from the tag.

### New features

- **Opt-in update check** (`src\common\UpdateCheck.cpp/.h`): `TraySlim.exe update-check` and "Check for updates" button in the About panel (asynchronous check, result displayed in the panel), FR/EN messages, WinHTTP timeouts, response size limit, reading of `tag_name` from the latest release, semantic comparison (a final version is newer than a `-dev` one).
- **Version from Git tags**: `tools\version.ps1` generates `build\Version.generated.h` (`APP_VERSION` in CI, latest tag + `-dev`/`-dirty` locally); `src\common\Version.h`, the `.rc` resources and the CLI/GUI consume this header. No version number is edited by hand anymore.
- **Shared CI** (`.github\workflows\release.yml` and `dependabot.yml`) taken from the KeyBacklightSync template: build + tests on PRs without release; on push to `main` touching `src/**` or `build.cmd` (and manual run), computation of the next patch, build with `APP_VERSION`, check that `version` matches the tag, tests, `SHA256SUMS.txt`, portable archive `TraySlim-vX.Y.Z.zip` (binaries + payload + README/CHANGELOG FR/EN + LICENSE) and release `gh release create --target <sha>`; actions pinned by SHA.
- **C++**: `build.cmd` selects `/std:c++23` (or `/std:c++23preview`) on recent MSVC and falls back to `/std:c++20` on Visual Studio 2019 Build Tools; the C++/WinRT payload stays on `/std:c++17`.
- **Tests**: new `tools\test_update_check.cpp` (`build\test_update_check.exe`, offline) compiled by `build.cmd` and run by CI.
- **Documentation**: `CHANGELOG.en.md`, `AGENTS.md`, FR/EN README updated (version/CI/update-check/C++).
- **Harmonised About panel** with KeyBacklight Sync and WindowShadowTuner: 480 × 470 window, rounded corners, accented **Close** button, "Check for updates" button greyed out while checking, clickable release link (`https://github.com/JC-LGMS/TraySlim/releases/tag/v<version>`) when a newer version is found (also printed by the CLI `update-check`). `bin\TraySlimPayload.dll` rebuilt and replaced in explorer (`TraySlim.exe off` + explorer restart, then `on`).

### Tests

- `build.cmd` OK; `build\test_log_classifier.exe` (32 cases), `build\test_log_io.exe`, `build\test_update_check.exe` (10 cases) OK; `tools\smoke_test.ps1` OK; `TraySlim.exe update-check` verified online (release `v1.4.1` detected, code 0) and offline errors handled by unit tests; visual check of the About panel and release link (125% DPI, dark theme); payload active in the new explorer.

## 2026-12-22 — Version 1.4.1: new TraySlim icon

### ⚠️ Errors and issues

- ⚠️ **Windows icon cache**: Explorer may keep the old icon cached after the update; restart explorer or clear the icon cache if needed.
- ⚠️ **16 px icon**: the three buttons and the orange dot are enlarged (factor 1.12) to stay legible; above 24 px, same geometry as the large format.
- ⚠️ **Untested**: full Windows restart, another user account.

### New features

- **New TraySlim icon** in `tools\make_icon.py`: rounded square with a blue → purple gradient, white taskbar, three app buttons shrinking from left to right and an orange dot in the compact button; declined in 16, 20, 24, 32, 40, 48, 64, 128 and 256 px.
- `assets\appicon.png` and `src\TraySlim.ico` regenerated; icon embedded in the three `.exe` (`TraySlim.exe`, `TraySlimAgent.exe`, `TraySlimGui.exe`).
- Versions synchronized to **1.4.1** and GitHub release `v1.4.1`.

### Tests

- `python tools\make_icon.py` OK; ICO verified (9 sizes from 16 to 256 px); preview of small sizes checked.
- Build OK; smoke test 49 checks (version 1.4.1), classifier 32 cases, `test_log_io` OK; version properties of the 3 `.exe` at 1.4.1; CI and `v1.4.1` release verified.

## 2026-12-22 — Version 1.4.0: TraySlim rename and GitHub releases

### ⚠️ Errors and issues

- ⚠️ **Name migration**: all binaries, folders, registry keys and paths change from SoundIconHider to TraySlim. Existing settings under `HKCU\Software\SoundIconHider` are migrated automatically on first launch to `HKCU\Software\TraySlim` (old key, old Run value, old shortcut and old log folder handled); a previous installation in `%LOCALAPPDATA%\Programs\SoundIconHider` is not removed automatically (uninstall with the old version or delete the folder).
- ⚠️ **Unsigned binaries**: the release archive contains unsigned executables; Windows SmartScreen may show a warning.
- ⚠️ **Release workflow**: publishing is triggered on `v*` tags with `permissions: contents: write`; the first release (`v1.4.0`) serves as a real-world test. Releases are created by GitHub Actions, without signing or SBOM.
- ⚠️ **Untested**: full Windows restart, another user account.

### New features

- **Full rename to TraySlim**: `TraySlim.exe`, `TraySlimAgent.exe`, `TraySlimGui.exe`, `TraySlimPayload.dll`, sources `TraySlim*.cpp/.rc/.ico`, C++ namespace `trayslim`, macros `TRAYSLIM_VERSION_*`, registry `Software\TraySlim`, log folder `%LOCALAPPDATA%\TraySlim`, shortcut `TraySlim.lnk`, window class `TraySlim*`, mutex `Local\TraySlimAgent`, documentation and GitHub links.
- **Automatic migration**: on first launch, copies values from `HKCU\Software\SoundIconHider` to `HKCU\Software\TraySlim`, removes the old key and the old Run value, moves the log folder and removes the old Start menu shortcut.
- **GitHub releases**: the `.github\workflows\build.yml` workflow automatically publishes `TraySlim-vX.Y.Z.zip` (executables, payload DLL, license, FR/EN README and CHANGELOG) on each `v*` tag; `v1.4.0` release created.
- **Synchronized versions**: `1.4.0` in `Version.h`, the Windows resources of the three `.exe`, the CLI (`version`/`status`), the GUI, the READMEs and the smoke test.

### Tests

- Build OK; smoke test 49 checks OK (version 1.4.0), classifier 32 cases, `test_log_io` OK; registry and log migration verified on first launch of `TraySlim.exe`; renamed executables launched from the new `TraySlim` folder.
- GitHub Actions CI (build + tests) and release job triggered by the `v1.4.0` tag; release archive verified.

## 2026-12-22 — Version 1.3.1: taskbar setting moved under the icons with explanation

### ⚠️ Errors and issues

- ⚠️ **Fixed — misplaced setting**: "Taskbar" was in the *Appearance* card, far from the system icons it complements. → moved as the third row of the *Hiding* card, just below "Icons to hide", with an additional internal separator.
- ⚠️ **Fixed — missing explanation**: the subtitle only showed the state ("Auto-shrink down to icons" / "Default Windows buttons"). → permanent explanation: "Réduit les applications jusqu'aux icônes si la barre est pleine." / "Shrinks applications to icons when the taskbar is full.".
- ⚠️ **Limitation — explanation width**: the French subtitle measures ~362 px for ~384 px available; with a wider system font, it may be truncated with "…" (no tooltip on this setting).
- ⚠️ **Untested**: full Windows restart, another user account.

### New features

- **UI**: *Hiding* card = enable + icons to hide + taskbar; *Appearance* card = theme + language. The total height of the window is unchanged (one 56 DIP row moves from *Appearance* to *Hiding*).
- Version 1.3.1.

### Tests

- Build OK; GUI screenshots in French and English: "Taskbar" row under "Icons to hide", legible explanation, separators and window footer correct.
- Non-regression: smoke test 49 checks (version 1.3.1), classifier 32 cases, `test_log_io`; GitHub Actions CI run on the pushed commit.

## 2026-12-22 — Version 1.3.0: adaptive taskbar shrinking down to icons

### ⚠️ Errors and issues

- ⚠️ **Fixed — width forced to 32 DIP permanently**: version 1.2.0 shrank all app buttons to an icon as soon as it was enabled, even when the taskbar had room, instead of shrinking only when it fills up. → adaptive distribution: each running app button receives `available space / number of buttons`, bounded between 32 and 180 DIP; below 48 DIP the label is hidden and the width keeps decreasing down to 32 DIP before Windows displays "..." for excess applications.
- ⚠️ **Fixed — recycled/obsolete buttons counted in the calculation**: after closing windows, recycled `TaskListButton`s from the `TaskbarFrameRepeater` remained among the children and were counted, which blocked the width at its reduced value (labels hidden while the taskbar was almost empty). → only active children (`0 <= x < start of Taskbar.TaskbarExtensionElement`) are counted/applied; verified after closing 16 console tabs: return from `running=36/label=0/largeur=38,2` to `running=20/label=1/largeur=67,2`.
- ⚠️ **Fixed — WinRT object equality**: `weak_ref::get() == button` could create duplicate entries during button updates; → comparison via `winrt::get_abi` (`SameTaskbarElement`).
- ⚠️ **Limitation — bounds and latency**: widths bounded to 32–180 DIP, label hidden below 48 DIP, reevaluation every ~400 ms (maximum noticeable latency ~0.4 s) and on each `UpdateVisualStates`; beyond the capacity at 32 DIP per button, the Windows "..." menu is still used. Vertical/secondary taskbars untested; `Taskbar.View.dll` signatures 2610.27000.0 only.
- ⚠️ **Untested**: full Windows restart, another user account.

### New features

- **Adaptive shrinking**: reuse of the `TaskbarCompact` setting (`compact on|off`, "Taskbar" switch in Appearance) with a new automatic behavior: labels and Windows widths kept when there is room, gradual shrinking down to icons when the taskbar fills up, without showing "..." as long as buttons can still shrink.
- **Payload**: distribution computed from the active children of the `TaskbarFrameRepeater` and the right extension (`Taskbar.TaskbarExtensionElement`), watch thread (`TaskbarWatchThread`, 400 ms) + reapplication via `CoreDispatcher`; original width and label visibility saved and restored by `compact off` or `off`.
- **Labels**: UI, CLI and `status` updated ("Réduction auto jusqu'aux icônes" / "Auto-shrink down to icons"), version 1.3.0.

### Tests

- Taskbar with 20 app buttons: width ~67 DIP, labels visible, no "...". (UIA buttons visible before/after).
- Opening 8 then 8 console windows: 26 buttons → width 52.9 DIP (labels visible, 30/30 visible, overflow 0); 36 buttons → width 38.2 DIP, labels hidden (`label=0`), 40/40 visible, overflow 0.
- Closing console windows: return to 20 active buttons, width 67.2 DIP, labels shown again (`label=1`) despite 35 tracked entries (15 recycled ignored).
- `compact off/on`, `off`/`on --log`: restore then live reapply; `VOLUME ABSENT`; smoke test 49 checks, classifier 32 cases, `test_log_io` OK; GitHub Actions CI on the pushed commit.

## 2026-12-22 — Version 1.2.0: compact taskbar (icons only)

### ⚠️ Errors and issues

- ⚠️ **Fixed — taskbar crash with XAML resource override**: the first implementation replaced the `MediumTaskbarButtonExtent`, `SmallTaskbarButtonExtent`, `MediumTaskbarLabeledButtonMinWidth/MaxWidth` and `SmallTaskbarLabeledButtonMinWidth` resources through a hook on `ResourceDictionary::Lookup`. While width alone worked, overriding `MediumTaskbarLabeledButtonMaxWidth` caused an explorer crash loop (`Windows.UI.Xaml.dll`, code `0xc000027b`, every ~5 s). → approach abandoned: the payload hooks `TaskListButton::UpdateVisualStates` and acts directly on the XAML element (`Width=32` DIP and hidden `LabelControl`), remembering the original state per button. Verified stable and reversible live (`compact off/on`, `off`/`on`).
- ⚠️ **Fixed — incomplete restore during a live change**: simply returning to the default width did not restore the labels or the original widths. → each button remembers its width (original `Width`) and the original visibility of its `LabelControl`, restored by `ReapplyTaskbarButtonsOnUIThread` (XAML thread via `CoreDispatcher`); `off` also restores the taskbar.
- ⚠️ **Fixed — truncated window footer**: adding a row in the Appearance card exceeded the minimum height (780 DIP outer, ~749 DIP client). → minimum height raised to 810 DIP and default height to 860 DIP; option rows compacted to 56 DIP; screenshot verified (complete footer: About, v1.2.0, ?, Install).
- ⚠️ **Limitation — `Taskbar.View.dll` compatibility**: the signatures of `ITaskbarButton::get_MinScalableWidth` (RVA `0x121900`) and `TaskListButton::UpdateVisualStates` (RVA `0x41B10`) are specific to version 2610.27000.0 (build 26300.10253). If absent or ambiguous, the compact hook is not installed, logged, and buttons remain unchanged; system icon hiding keeps working.
- ⚠️ **Limitation — compact mode**: fixed 32 DIP width (identical to pinned buttons), only buttons of running applications with a label are shrunk (pinned ones and Start keep their Windows size); active only when hiding is enabled (`on`); `compact off` or `off` restores original labels and widths. Untested: vertical taskbar, secondary taskbar on another monitor, accessibility labels after shrinking.
- ⚠️ **Untested**: full Windows restart, another user account.

### New features

- **Compact taskbar**: new `TaskbarCompact` setting (default 0), CLI command `compact on|off`, line `Barre des tâches : boutons compacts (icônes seules)` in `status`, switch in the **Appearance** card of the UI ("Taskbar" / "Compact buttons (icons only)").
- **Payload**: MinHook hooks in `Taskbar.View.dll` (`ITaskbarButton::get_MinScalableWidth` and `TaskListButton::UpdateVisualStates`) with automatic signature detection (32 bytes, unique), per-button tracking (`g_taskbarButtons`), live reapplication via the XAML `CoreDispatcher` and restore on `compact off` or `off`.
- **UI**: new row in the Appearance card, option rows compacted (56 DIP) and minimum height adjusted (810 DIP); version 1.2.0.

### Tests

- CLI: `compact on/off/peut-etre` (codes 0/0/2), `status`; taskbar screenshots before/after: labels restored (`compact off`), icons only (`compact on`), restore by `off` then reapply by `on --log`.
- GUI: "Taskbar" row with switch (click → `TaskbarCompact` 1 → 0 → 1, live effect in explorer), complete screenshot of the window footer (v1.2.0, "?", Install).
- Payload: logs `TaskbarCompact -> 0/1`, MinScalableWidth hook RVA `121900` and UpdateVisualStates hook RVA `41B10` installed, no XAML error or explorer restart during live toggles.
- Non-regression: smoke test 49 checks OK, classifier 32 cases OK, `test_log_io` OK; GitHub Actions CI (build + tests) run on the pushed commit.

## 2026-12-21 — Version 1.1.1: reorganized UI, icons on buttons, install help

### ⚠️ Errors and issues

- ⚠️ **Limitation — system tooltip**: the install help is a standard Windows tooltip (light appearance in dark theme), triggered when hovering the "?"; the French/English text and live update on language change are checked through screenshots.
- ⚠️ **Limitation — window width**: increased from 440 to 480 DIP to fit the labels + pictograms without truncation; a smaller remembered width is clamped to 480 DIP on open, the height is not changed.
- ⚠️ **Untested**: screen reader on the "?" button (accessible label `Aide sur l'installation`/`Install help` defined), full Windows restart, another user account.
- ✅ **No CLI/payload regression**: agent and payload code unchanged, only the shared version moves to 1.1.1; CLI smoke test re-run.

### New features

- **UI reorganized into cards**: *Hiding* (enable + icon selection), *Startup and alerts* (start with Windows + failure notification), *Appearance* (theme + language), *State*, *Logs*; internal separators between rows, window footer with *About*, centered version, help and *Install*.
- **Pictograms on the system icon buttons**: speaker (Volume), globe (Network), battery (Battery), drawn in GDI+ vector to the left of the label; buttons widened accordingly.
- **Install help**: "?" button next to Install with a tooltip explaining what installation does (copy to `%LOCALAPPDATA%\Programs\TraySlim`, Start menu shortcut, start with Windows, no administrator rights) and uninstallation; bilingual text updated live.

### Tests

- Build OK; GUI screenshots in French and English (dark theme): legible reorganization, crisp pictograms, no overflow.
- Install tooltip verified when hovering the "?": full text in French then in English after language change.
- GUI interactions: click on Network (`HideIcons` 1 → 3 → 1), main toggle (agent started, `VOLUME ABSENT`), start with Windows enabled.
- CLI non-regression: smoke test 45 checks (version 1.1.1 OK), classifier 32 cases OK, `test_log_io` OK; GitHub Actions CI (build + tests) run on the pushed commit.

## 2026-12-21 — Version 1.1.0: icon selection, About, install, auto-detection, notification

### ⚠️ Errors and issues

- ⚠️ **Fixed — unselected icons shown again**: the first version of multi-icon hiding forced `Visibility::Visible` on any unselected icon, which showed again an icon (Network) already hidden by Windows. → each entry now remembers whether the payload hid it itself (`hiddenByUs`/`disabledByUs`); it only restores those icons and does not touch the others. Verified: `icons volume` hides Volume and leaves Network/Battery in their Windows state; `icons network` restores Volume; `icons all` hides all three then `off` restores them all.
- ⚠️ **Fixed — UIA false positive when Volume and Network are hidden together**: `check_volume_icon.ps1` saw a disabled 5 px remnant `SystemTray.OmniButtonCenter` element (`IsEnabled=false`) and reported `VOLUME VISIBLE`. → the check now requires an enabled element (`Enabled`); verified `VOLUME ABSENT` with Volume hidden and `VOLUME VISIBLE` with Volume visible (Network hidden).
- ⚠️ **Limitation — failure notification**: `Shell_NotifyIcon` system balloon (can be disabled via `Notify=0`); its display depends on Windows settings (notifications / Do not disturb mode). The real failure path (payload temporarily removed, injection failed, two explorer restarts then abandon) was executed: log `notification d'echec envoyee`; the visual appearance of the balloon was not checked with Do not disturb active.
- ⚠️ **Limitation — automatic detection of `SystemTray.dll`**: the 30-byte signature of the `IconView::IconView(void)` constructor remains specific to version 2610.23000.0; a Windows update changes it and the hook then refuses to install cleanly (log + `HookUnsupported`, no crash).
- ⚠️ **Limitation — uninstall**: if the UI or the agent is launched from `%LOCALAPPDATA%\Programs\TraySlim`, its files are locked; `uninstall` still removes `Enabled`, the Run key and unused files, then reports that the application must be closed and the folder deleted. Settings and logs are kept on purpose.
- ⚠️ **Untested**: full Windows restart, another user account, and visual display of the notification with Do not disturb active.

### New features

- **Version number** moved to the bottom center of the UI (`v1.1.0`), removed from the title bar and the Logs header; `Status` and `about` display `1.1.0`.
- **Logs**: titles `Agent (agent.log)` and `Payload (payload.log)` underlined and clickable (opens Explorer with `/select` on the file, or the folder if it does not exist); trash button with confirmation to delete `agent.log`, `payload.log` and their `.old` (same files as `log clear --yes`). CLI: `log path|open|clear [--yes]`.
- **"About" panel**: themed modal window (title, version, GPL-3.0-or-later license, copyright, clickable repository link, acknowledgements, Close button; Escape/Enter close). CLI: `about`.
- **System icon selection**: `HideIcons` (bits 1=Volume, 2=Network, 4=Battery; default Volume), Volume/Network/Battery segments in the UI, command `icons [all|none|volume,network,battery]` (French aliases `reseau`/`réseau`/`batterie`). Payload: Network and Battery glyph lists from the Windhawk mod + `SystemTray.BatteryIconContent`, per-icon memory, live reapplication on `HideIcons` change.
- **Install / Uninstall**: button in the window footer and commands `install`/`uninstall`; copy of the 4 binaries to `%LOCALAPPDATA%\Programs\TraySlim`, shortcut `%APPDATA%\Microsoft\Windows\Start Menu\Programs\TraySlim.lnk` to the UI, Run key pointing to the installed agent, no elevation; reversible uninstall (Enabled=0, Run key and shortcut removed, files deleted, logs kept).
- **Automatic detection of `SystemTray.dll`**: search for the constructor signature in the executable sections (unique), no more hardcoded `TimeDateStamp`/`SizeOfImage`/RVA; RVA logged.
- **Failure notification**: switch in the UI, `notify on|off`, `Notification` line in `status`; system balloon emitted by the agent when it gives up after two restarts or refuses to restart an explorer that is too old.
- **State**: label "Icons" (Hidden/Visible) instead of "Volume icon", `Masquage actif` takes `HideIcons=0` into account.

### Tests

- `smoke_test.ps1` extended to 45 checks (version 1.1.0, `icons`, `notify`, `about`, `log path`, `log clear` without `--yes`, invalid arguments); backup/restore of `Log`, `GuiTheme`, `Lang`, `HideIcons`, `Notify` and the Run key.
- CLI: `install`/`uninstall` tested (4 files copied, Run key pointing to the installed folder, complete uninstall); `status` with Volume / Network / Battery hidden then restored; `about`.
- GUI: light/dark screenshots; Volume/Network/Battery segments (switching Volume+Network+Battery → Volume only verified in `HideIcons`); notification switch; About panel (screenshot, closing with Escape); Install/Uninstall with confirmation; trash (Cancel keeps the 2 logs, Yes deletes them); Agent and Payload links (Explorer opens in a new tab/window on the logs folder); main switch (effective hiding, `VOLUME ABSENT`); auto-start.
- Payload: auto-detection (RVA `3AE28` logged), hiding/restoring Volume, Network, Battery (payload log: 1, 1 then 3 hidings and restorations).
- Real notification failure: payload temporarily removed, agent launched by hand → 3 injection failures, 2 explorer restarts, abandon and `notification d'echec envoyee` in `agent.log`; payload restored and final state re-established (`on --log`, Volume icon hidden, agent + UI open).
- Build OK, classifier 32 cases and log reading OK; GitHub Actions CI (Compilation, classifier, log reading, CLI smoke test) green on commit `f132a98`.
## 2026-12-21 — Version number 1.0.0

### ⚠️ Errors and issues

- ⚠️ **Fixed — no identifiable version**: the executables and the UI displayed no version. → `src\common\Version.h` (`TRAYSLIM_VERSION_*`, `1.0.0`) shared by C++, the Windows resources, the CLI and the GUI; `VS_VERSION_INFO` resource (FileVersion/ProductVersion 1.0.0) embedded in the three `.exe`.
- ⚠️ **Fixed — GUI/CLI parity**: CLI command `version` (aliases `--version`, `-v`) and `Version` line in `status`; version displayed in the window title (`TraySlim 1.0.0 — icône Volume` / `— Volume icon`) and in the Logs card header (`v1.0.0`) when logs are active.

### Tests

- `TraySlim.exe version` / `--version` → `TraySlim 1.0.0`; `status` displays `Version : 1.0.0`; smoke test extended (27 checks).
- Build OK, `test_log_classifier.exe` 32 cases OK, `test_log_io.exe` OK; GitHub Actions CI green; version resource verified through the executable properties.

## 2026-12-21 — Fourth audit fixes

### ⚠️ Errors and issues

- ⚠️ **Fixed — log optimizations not tested by CI**: `ReadLog`/`ComputeLogWindowUpdate` moved to `src\gui\LogIo.h` and tested by `tools\test_log_io.cpp` (sliding window, 300-line UTF-8 file, large UTF-8 and UTF-16LE logs > 1 MiB, missing file), compiled as `build\test_log_io.exe` and run by CI.
- ⚠️ **Fixed — unbounded log size**: `AgentLog` and `Log` rotate the file beyond 2 MiB (`agent.log.old`/`payload.log.old`), which bounds disk usage; verified with a 2.52 MB `payload.log` → rotation to `.old` then new 0.4 KB file.
- ⚠️ **Fixed — full re-read of the 1 MiB tail**: `ReadLog` now reads backwards in 64 KiB blocks from the end and stops as soon as there are enough lines (> 251), reading only what is needed (1 MiB cap kept).
- ⚠️ **Fixed — duplicated code**: registry key `Software\TraySlim` defined only once in `Lang.h` (`using trayslim::kRegSubKey`); GUI CLI launching factored into `LaunchCli` (`RunCli`/`RunCliWait`).
- ⚠️ **Fixed — `check_volume_icon.ps1` limited to FR/EN**: default labels extended (DE/ES/IT/PT/PL/RU/JA/KO, Unicode escapes for PowerShell 5.1) + `-NamePattern` parameter; code 3 if no label matches.
- ⚠️ **Fixed — CI warning `actions/checkout@v4`**: switched to `actions/checkout@v5`.

### Tests

- `test_log_io.exe` OK; `test_log_classifier.exe` 32 cases OK; `smoke_test.ps1` 24/24 OK; `check_volume_icon.ps1` → `VOLUME ABSENT` (icon hidden).
- `payload.log` rotation verified (2.52 MB → `.old`, new file) then original logs restored; GitHub Actions CI runs build, classifier, log reading and smoke test.

## 2026-12-21 — Real log optimization (reading and display)

### ⚠️ Errors and issues

- ⚠️ **Fixed — full log read on every change**: the old `ReadFileBytes` loaded and decoded the whole file (16 MB cap, beyond that "no log"). → `ReadLog` reads only the end of the file (1 MiB max) with header encoding detection (UTF-8/UTF-16LE BOM or raw UTF-16LE pattern), UTF-16 alignment and skipping of the first partial line; logs larger than 16 MB are now displayed normally. Removal of the now-dead code (`ReadFileBytes`, `DecodeText`, `DecodeUtf16`, `kMaxLogBytes` constant, `shortcut:` comment).
- ⚠️ **Fixed — full rebuild of RichEdit zones whenever the log exceeded 250 lines**: the new text was no longer a prefix of the old one (one leading line dropped out), so each new line reinserted 250 formatted lines. → `ComputeLogWindowUpdate` detects the sliding-window shift and `UpdateLogControl` removes the leading lines from the control (`EM_LINEINDEX` + `EM_SETSEL`/`EM_REPLACESEL`) then inserts only the suffix; full rebuild reserved for replacements/truncations/themes.

### Tests

- Synthetic 300-line `agent.log`: 250 lines displayed (051 to 300); adding one line → 052 to 301 without full rebuild (RichEdit control text verified).
- 23.2 MB UTF-8 `agent.log`: last 250 lines displayed, final error line present.
- 17.9 MB raw UTF-16LE `payload.log`: last 250 lines displayed, last line "Échec d'écriture registre AppliedPid (err=5)" present.
- Original logs restored after tests; build OK, `test_log_classifier` 32 cases OK, `smoke_test.ps1` 24/24 OK, GitHub Actions CI green.

## 2026-12-21 — Paint and refresh optimization

### ⚠️ Errors and issues

- ⚠️ **Fixed — system status reread on every paint**: `PaintWindow` called `ReadStatus()` (`FindWindowW`, `OpenMutex`, 4 registry reads) on every `WM_PAINT`, including during continuous resizing. → Status cached in `g.status` by `Refresh()` (500 ms timer) and reused by painting.
- ⚠️ **Fixed — double `Refresh()`** on a theme or language change: `RefreshTheme()`/`RefreshLanguage()` called `Refresh()` then the caller did it again immediately. → `Refresh()` removed from both functions, called once by the relevant handlers.
- ⚠️ **Fixed — unnecessary allocations on every tick**: `SetButtonText` built eight `std::wstring` per 500 ms cycle and `setLog` copied the whole old log before updating. → `SetButtonText` compares directly in `wchar_t*` (`wcscmp`); `UpdateLogControl` reads the old text before replacement without an intermediate copy.

### Tests

- Build OK, `test_log_classifier.exe` 32 cases OK, `smoke_test.ps1` 24/24 OK.
- GUI: clicks `Clair`, `EN`, `Auto`, `Auto` (language) → theme/language applied and status returned to `auto`; UI relaunched without error.

## 2026-12-21 — Third audit fixes

### ⚠️ Errors and issues

- ⚠️ **Fixed — red CI on every push**: the C++/WinRT headers of SDK 10.0.26100 (GitHub runner `windows-latest`, MSVC 14.52) failed with `STL1011` (deprecated `<experimental/coroutine>`). → `/D_SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS` definition added to the payload compilation in `build.cmd`.
- ⚠️ **Fixed — French error "Échec d'écriture registre …" not highlighted**: classification only folded `A-Z` (uppercase `É` stayed unchanged). → `ClassifyLogLine` moved to `src\gui\LogClassifier.h`, folding via `CharLowerW` (including accents), pattern `échec` added.
- ⚠️ **Fixed — test coverage limited to the CLI**: added `tools\test_log_classifier.cpp` (32 FR/EN cases: errors, warnings, normal lines), compiled by `build.cmd` as `build\test_log_classifier.exe` and run by CI before the smoke test.
- ⚠️ **Fixed — minimum height too small** after adding the Theme and Language cards: `kMinHeight` raised from 620 to 700 DIP.
- ⚠️ **Fixed — misleading message when explorer age is unreadable**: `ProcessAgeOf` distinguishes `Recent` / `Old` / `Unknown`; the agent logs "âge de l'explorer inconnu" instead of asserting "plus de 120 s".
- ⚠️ **Fixed — payload registry failure never logged if `Log=0` on first failure**: `logged` is armed only when logs are active; a later failure with `Log=1` is written properly.
- ⚠️ **Fixed — smoke test dependent on Windows language**: on the English CI runner, `status affiche le theme clair/sombre` failed because the output was in English; patterns now accept `clair|light` and `sombre|dark`.
- ⚠️ **Fixed — documentation**: `Lang` added to the list of values saved by `smoke_test.ps1` in `README.md`; limitation "system language not FR/EN → English" added in both READMEs; new files `LogClassifier.h` and `test_log_classifier.cpp` listed.

### Tests

- `build.cmd` OK; `build\test_log_classifier.exe`: 32 cases OK (including French and English "Échec d'écriture registre").
- `tools\smoke_test.ps1`: 24/24 OK.
- GitHub Actions workflow re-run after push: build, classifier test and CLI smoke test.

## 2026-12-21 — Bilingual documentation

### ⚠️ Errors and issues

- ⚠️ **Fixed — README available only in French**: added `README.en.md` (complete English translation: features, commands, GUI/CLI parity table, build, compatibility, limits, files, acknowledgements, license) and `Français | English` language selector at the top of both files.
- ⚠️ **Limitation**: `CHANGELOG.md` remains French only.

### Tests

- Cross-review of the French README and the English README (same commands, options, registry keys and compatibility constants).

## 2026-12-21 — French / English multilingual

### ⚠️ Errors and issues

- ⚠️ **Fixed — application only in French**: UI, CLI, agent and payload were hardcoded in French. → FR/EN multilingual with `Lang` setting (0 auto = Windows language, 1 French, 2 English), available in the UI ("Language" card `Auto`/`FR`/`EN`) and in the CLI (`lang auto|fr|en`, aliases `francais`/`french`/`english`/`anglais`).
- ⚠️ **Limitation**: lines already written in `agent.log`/`payload.log` keep their original language; only new lines follow the setting. Disabled-logs/error messages are recognized in both languages by the UI.
- ⚠️ **Untested**: Windows whose system language is neither French nor English (`Auto` then falls back to English by default).

### Additions

- `src\common\Lang.h`: reading of `Lang`, Windows language detection (`GetUserDefaultUILanguage`), translation helper `Tr`.
- UI: "Language" card with `Auto`/`FR`/`EN` segments, window title, texts, tooltips/states and accessible names of controls translated; live switching (500 ms timer) including via the CLI.
- CLI: `lang` command, `status` output and messages/errors translated; agent and payload translate their log messages (the UI colors errors/warnings in French and English).
- README (commands, GUI/CLI parity table, `Lang` key) and `tools\smoke_test.ps1` (`lang` tests, 24 checks) updated.

### Tests

- CLI: `lang en` → `status` in English (`Setting : enabled (on)`), English usage; `lang fr` → French status; `lang auto` → back to Windows language; `lang rose` → code 2; `smoke_test.ps1` 24/24 OK.
- GUI: live switching via CLI then via the `FR`/`EN`/`Auto` buttons; screenshots checked in French and English (texts, title, Theme/Language/State/Logs cards, no overflow at width 440 DIP).
- Logs: after `lang en`, `off`/`on --log` produce `Enabled=0, stopping`, `(last=...)`, `Restoring the volume icon`, `Hiding the volume icon` in the logs; return to `auto` (French).

## 2026-12-21 — Second audit fixes

### ⚠️ Errors and issues

- ⚠️ **Fixed — forced explorer restart**: the agent no longer restarts explorer unless it has been running for less than 2 minutes (logon case); otherwise it logs a warning (`restart explorer ignore...`, highlighted in orange in the UI) and lets the user restart explorer, without closing their open windows.
- ⚠️ **Fixed — permanent 4 Hz payload monitoring**: the `SettingsWatcherThread` timeout stays at 250 ms only until the hook is decided, then goes back to 2 s; `g_hookUnsupported` is atomic and a failing `MH_Initialize` sets it.
- ⚠️ **Fixed — ignored registry write failures**: `WriteRegDword` returns a boolean and logs once `Échec d'écriture registre ...` (red line in the UI).
- ⚠️ **Fixed — high contrast ignored**: `SPI_GETHIGHCONTRAST` detection, system palette (`GetSysColor`) applied automatically (window, cards, accents, errors/warnings, switches).
- ⚠️ **Fixed — lax CLI arguments**: `on` accepts only `on` or `on --log`; `off`, `status`, `autostart`, `log`, `theme` reject extra arguments (usage + code 2).
- ⚠️ **Fixed — GUI polling even when minimized**: refresh every 2 s when the window is minimized, immediate on return to normal state.
- ⚠️ **Fixed — non-resilient smoke test**: backs up `Log`, `GuiTheme` and the Run key to a temporary file restored at the next start in case of abrupt interruption; 3 invalid-argument tests added (19 total); GitHub Actions workflow `.github\workflows\build.yml` (build + smoke test).
- ⚠️ **Fixed — duplicated autostart helpers**: the GUI now calls `TraySlim.exe autostart on|off` via `RunCliWait` instead of rewriting the Run key itself.
- ⚠️ **Fixed — dead function**: `FindChildPanel` removed from the payload.
- ⚠️ **Fixed — `tools\make_icon.py` ran on import**: generation moved into `main()` under `if __name__ == "__main__"`.
- ⚠️ **Fixed — `check_volume_icon.ps1` false negative in unsupported language**: dedicated output `LANGUE NON PRISE EN CHARGE` (code 3) instead of `VOLUME ABSENT`.
- ⚠️ **Fixed — documentation**: residual risk of the hook under loader lock and code 3 of the UIA script added to the README limitations.

### Tests

- Build OK (`build.cmd`), `tools\smoke_test.ps1`: 19 checks OK.
- High contrast theme and explorer restart guard verified by code review (not tested dynamically with a High contrast theme / an old explorer in this session).

## 2026-12-21 — Audit fixes

### ⚠️ Errors and issues

- ⚠️ **Fixed — remote block freed too early** (`TraySlim.cpp`): on timeout (5 s) of the remote injection thread, `VirtualFreeEx` freed the path while `LoadLibraryW` could still be reading it (explorer crash). → Free only if the thread has terminated; otherwise the allocation is left in place (bounded leak).
- ⚠️ **Fixed — hook declared before validation** (`TraySlimPayload.cpp`): `HookPid`/`HookEarly` were written and `g_hookDone` set before the version/prologue checks and `MH_CreateHook`/`MH_EnableHook`; on failure, `status` showed "hooké oui (précoce)" and the agent waited 15 s. → Status published after successful `MH_EnableHook`, `MH_RemoveHook` on activation failure, separate "unsupported" flag.
- ⚠️ **Fixed — registry/log writes under loader lock**: the DLL load notification wrote to the registry and the log. → Hook status and messages queued then published by `SettingsWatcherThread` outside loader lock (wake-up every 250 ms).
- ⚠️ **Fixed — icon stuck hidden after `off`**: if the current glyph was no longer recognized, restoration exited before showing the icon again. → Entries already remembered are restored even if the glyph is no longer recognized.
- ⚠️ **Fixed — the UI re-enabled `Log=1` on every open**: `log off` was undone by opening the GUI. → Write removed; the UI keeps the `Log` setting (enabling through the UI still passes `on --log`).
- ⚠️ **Fixed — `on` left a partial state on failure**: `Enabled=1`, `Log` and the Run key were kept if `WriteRunEntry`/`LaunchAgent` failed. → Previous values restored and Run key removed if it did not exist.
- ⚠️ **Fixed — GUI "Start with Windows" switch without agent check**: the Run key could point to a missing executable. → Same existence check as the CLI added in `SetAutostart`.
- ⚠️ **Fixed — `build.cmd` depended on a hardcoded VS 2019 path**: detection via `vswhere.exe` (latest installation with x64 C++ tools), fallback to the Visual Studio 2019 Build Tools path.
- ⚠️ **Fixed — no automated tests**: added `tools\smoke_test.ps1` (CLI options, error codes, backup/restore of `Log`, `GuiTheme` and the Run key; does not touch `Enabled`).
- ⚠️ **Fixed — silent agent abandon**: added log line "abandon apres 2 redemarrages" and slowed down the loop after abandon.
- ⚠️ **Fixed — 10 Hz agent polling**: sleep raised to 500 ms in steady state (1000 ms after abandon).
- ⚠️ **Fixed — title bar icon not reloaded on DPI change**: reload of 32/16 px icons and class/window update in `WM_DPICHANGED`.
- ⚠️ **Fixed — `check_volume_icon.ps1` too broad**: filter limited to the Windows system button (`Class=SystemTray.OmniButtonCenter`, `AutomationId=SystemTrayIcon`); the "Volume" accessible name remains language-sensitive (FR/EN).
- ⚠️ **Fixed — dead includes**: `<vector>` and `<algorithm>` removed from `TraySlim.cpp`.
- ⚠️ **Residual limitation**: the MinHook installation itself is still performed under loader lock (necessary for an early hook).

### Tests

- Build OK via `build.cmd` (`vswhere` detection).
- `tools\smoke_test.ps1`: 16 checks OK (`theme`/`log`/`autostart` options, `status`, error codes 2).
- New payload loaded in a fresh explorer: `on --log` hides the icon, `HookPid`/`HookEarly` published and log "Hook IconView::IconView installé" present; `status` confirms early hook and hidden icon.
- GUI opened with `Log=0`: `Log` stays at 0 and banner "Journaux désactivés (Log=0)" displayed; `log on` restores display.
- Moving the GUI to the secondary monitor (96 DPI) then back (120 DPI): resizing and icons reloaded without error.

## 2026-12-21 — Log refresh optimization

### ⚠️ Errors and issues

- ⚠️ **Fixed — unnecessary log reads every 500 ms**: the UI reread and fully decoded `agent.log` and `payload.log` (up to 16 MB each) on every tick, even without new content. → Prior check of size and modification time (`GetFileAttributesExW`); content is reread and cached only if the file changed.
- ⚠️ **Fixed — full rebuild of RichEdit zones** on every new line (up to 250 lines reinserted with formatting). → When the new text extends the old one (usual case of an append at the end of the log), only the suffix is inserted and formatted; full rebuild only on truncation, replacement or theme change (recoloring from cached text, without rereading files).

### Tests

- Error/warning lines added to `agent.log`: immediate formatted (red) appearance by inserting only the suffix; file restoration → correct rebuild.
- Switching to light theme via the CLI with cached text → logs fully recolored without rereading files; return to `Auto`.

## 2026-12-21 — All options on the command line

### ⚠️ Errors and issues

- ⚠️ **Fixed — UI options unavailable in the CLI**: separate auto-start, logs and theme could not be set without going through the UI or the registry. → Commands `autostart on|off`, `log on|off` and `theme auto|light|dark` (aliases `clair`/`sombre`), and `status` completed (auto-start, logs, theme).
- ⚠️ **Fixed — `on` reset `Log=0`** even if logs had just been enabled by `log on`. → `on` no longer modifies `Log`, except `--log` which enables it.
- ⚠️ **Limitation**: the graphical UI re-enables `Log=1` on open; a `log off` done before must be redone after opening the UI if logs are to stay disabled.
- ⚠️ **Limitation**: `autostart on` requires `TraySlimAgent.exe` to be present next to the CLI.

### Additions

- `TraySlim.exe autostart on|off`: drives only `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\TraySlim`.
- `TraySlim.exe log on|off`: writes `Log` (taken into account live by the agent and the payload).
- `TraySlim.exe theme auto|light|dark`: writes `GuiTheme` (0/1/2), taken into account live by the open UI.
- `status` now displays: auto-start, logs, theme.
- The UI reflects live an `autostart` changed in the CLI (switch resynchronization when no `on`/`off` operation is in progress) and "Journaux désactivés (Log=0)" when `Log` changes.

### Tests

- `autostart off` → Run key removed, `status` and GUI switch disabled; `autostart on` → Run key recreated, both re-enabled.
- `log off` → `status` `Log=0`, "Journaux désactivés" banner in the UI; `log on` → `Log=1`, banner removed.
- `theme light` / `theme dark` / `theme auto` → theme applied live in the open UI and reflected by `status`.
- `on` without `--log` keeps already enabled `Log=1`; `on --log` enables it.
- Invalid arguments (`theme rose`, `log peut-être`, unknown command): usage message and exit code 2.

## 2026-12-21 — Flicker removal while resizing

### ⚠️ Errors and issues

- ⚠️ **Fixed — flicker of switches/buttons/logs** during continuous resizing (AHK script, edge dragging): each `WM_SIZE` moved the 7 controls one by one with `MoveWindow(..., TRUE)` (immediate repaint of each) then repainted the window, and the owner-draw buttons let the system background show before `WM_DRAWITEM`. → Grouped move `BeginDeferWindowPos`/`DeferWindowPos` with `SWP_NOREDRAW`, then a single `RedrawWindow(RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE)` invalidation; the five owner-draw buttons are subclassed to return 1 to `WM_ERASEBKGND` (no more light system background before drawing).

### Tests

- Burst of 9 rapid resizes (650×800 to 820×1000 px): correct final layout (screenshot checked), switches and theme segments still clickable (click `Clair` then `Auto` → `GuiTheme=1` then `0`), logs and scroll bars intact.

## 2026-12-21 — Light/dark theme and system accent color

### ⚠️ Errors and issues

- ⚠️ **Fixed — single fixed theme**: the UI had only a light palette and a fixed blue accent `#0067C0`, without following the Windows setting. → Complete light and dark palettes, `Auto` mode (Windows setting `AppsUseLightTheme`) or manual `Clair`/`Sombre` choice remembered (`GuiTheme`), live update (`WM_SETTINGCHANGE` "ImmersiveColorSet" + check every 500 ms).
- ⚠️ **Fixed — fixed title bar (did not follow the theme)**: `GetModuleHandleW(L"dwmapi.dll")` returned `NULL` (DLL not loaded in the process), so `DwmSetWindowAttribute` was never called — neither for the title bar nor for rounded corners. → Explicit loading via `LoadLibraryW` in `SetDwmAttribute`, dark/light title bar updated live in both directions (`DWMWA_USE_IMMERSIVE_DARK_MODE`).
- ⚠️ **Fixed — switches not repainted on the fly**: during a system/auto theme or accent change without clicking a control, owner-draw buttons (switches, theme segments) could keep their old colors; `RefreshTheme` now explicitly invalidates them (`g.toggle`, `g.autostart`, segments).
- ⚠️ **Fixed — white RichEdit scroll bars in dark theme** (spotted on the first screenshot): `SetWindowTheme(..., "DarkMode_Explorer")` applied to the log zones in dark theme, `Explorer` in light theme.
- ⚠️ **Fixed — accent not taken from the system**: reading of `HKCU\...\Explorer\Accent\AccentColorMenu` (fallback `ColorizationColor` from DWM, otherwise `#0067C0`), lightened by 22% in dark theme for legibility and applied to switches, selected segment, focus and operation indicator.
- ⚠️ **Limitation**: the title bar icon is still not reloaded during a theme/DPI change (cosmetic).
- ❌ **Untested through the Windows UI**: system toggles were simulated by temporarily modifying `AppsUseLightTheme` and `AccentColorMenu` in the registry (original values restored and checked), not through Windows Settings.

### Additions

- "Theme" card with `Auto` | `Clair` | `Sombre` segmented control and subtitle indicating the effective mode; text color on accent chosen according to luminance (white or dark).
- Error/warning logs recolored for both themes (light text on dark background in dark mode), Agent/Payload zones adapted (night blue / night purple).

### Tests

- `Auto` mode on a dark system (`AppsUseLightTheme=0`): compliant dark screenshot (purple accent, dark scroll bars); temporary switch of `AppsUseLightTheme` to `1` → live switch to light; back to `0` → dark.
- Click `Clair` (`GuiTheme=1`) → light theme, light title bar; click `Sombre`/`Auto` (`GuiTheme=0`) → live dark theme, dark title bar; close/reopen → stays on the chosen theme.
- Pixel-by-pixel comparison between live switch and direct launch (light and dark): only focus caret pixels on the theme segment differ (≈ 230 px), no element stuck in the old theme.
- Temporary blue accent (`AccentColorMenu=0xFFD47800`) → blue switches and selected segment; restoration of the original value → purple accent restored.
- Error and warning injected into `agent.log` in dark theme: contrast checked on screenshot, original logs restored.

## 2026-12-21 — Highlighting errors in logs

### ⚠️ Errors and issues

- ⚠️ **Fixed — errors drowned in logs**: logs displayed in the UI were in uniform text; an injection failure (`-> echec`), an impossible hook (`MH_CreateHook a échoué`, `SystemTray.dll non prise en charge`, `Prologue inattendu`) or a missing XAML element did not stand out. → The log zones switch to **RichEdit** (`msftedit.dll`):
  - **Errors**: bold red on pinkish background (`injection ... -> echec`, `échou`, `non prise en charge`, `prologue inattendu`, `introuvable`, restart with `noHook=1` or `timeout=1`).
  - **Warnings**: bold dark orange on amber background (`restart explorer` for late hook, `WrapGrid non géré`, `enfant non géré`, `pas d'ItemsControl`).
  - Automatic fallback to plain-text `EDIT` if `msftedit.dll` is missing.
- ⚠️ **Limitation**: a silent failure without a log line (agent stopped, explorer without payload) remains visible only in the state grid (`Agent : Arrêté`, `Icône Volume : Visible`), not in the logs.

### Additions

- Line classification (`ClassifyLogLine`) and colored per-line rendering in both Agent and Payload zones, control background kept, selection and copy still possible (read-only).

### Tests

- Test error/warning lines added to the real logs (injection failure, `lateHook`/`noHook` restarts, unsupported DLL, missing element, `MH_CreateHook a échoué`, `WrapGrid non géré`): screenshot checked, colors and legibility compliant; original logs restored → return to normal style.
- Moving to the secondary monitor (96 DPI) then back to the main one (120 DPI): RichEdit logs correctly rescaled.

## 2026-12-21 — UI: finishing touches, memory and per-monitor DPI

### ⚠️ Errors and issues

- ⚠️ **Fixed — mixed DPI not handled**: the UI was only "system DPI aware" and did not handle `WM_DPICHANGED` (blurry text or fixed size when changing monitors, size/position saved with the wrong factor). → Switched to **per-monitor v2** awareness, font recreation and resizing to the suggested rectangle.
- ⚠️ **Fixed — position saved in logical coordinates**: incorrect with two monitors of different DPI. → Position in **physical pixels** (`GuiX`/`GuiY`), size in 96 DPI units of the monitor (`GuiWidth`/`GuiHeight`).
- ⚠️ **Fixed — missing monitor on reopen**: a position on an unplugged monitor could place the window off-screen. → `MonitorFromPoint(..., MONITOR_DEFAULTTONEAREST)`, DPI and work area of the nearest monitor, clamping of position and size.
- ⚠️ **Fixed — window too wide / empty areas**: default width brought back to 440 DIP (550 px at 125%), margins halved, switches 48×32, tightened cards, state in a 3 × 2 grid.
- ⚠️ **Fixed — duplicate header**: internal icon and title redundant with the title bar, removed.
- ⚠️ **Fixed — unreadable logs**: a single block mixed `agent.log` and `payload.log`. → Two distinct colored zones (Agent in blue, Payload in purple), each with its own auto-scroll.
- ⚠️ **Fixed — forgotten position**: only the size was saved. → Position and size restored identically, on the original monitor.

### Additions

- Saving of window position and size (`HKCU\Software\TraySlim\GuiX`, `GuiY`, `GuiWidth`, `GuiHeight`).
- Support for both monitors (primary 2560×1600 at 125%, secondary 1920×1080 at 100%): automatic resizing 550×975 ↔ 440×780, logical size preserved (600×800 at 100% → 750×1000 at 125%).
- Clamping into the work area if the position or size exceeds the remaining screen.

### Tests

- Moving main ↔ secondary monitor, resizing, closing, reopening on the original monitor, off-screen position, giant size, cleared values: OK, screenshots checked at both scales.
- Volume icon still hidden (`VOLUME ABSENT`) and UI left open on the primary monitor.

## 2026-12-21 — Graphical user interface (Win32 then GDI+)

### ⚠️ Errors and issues

- ⚠️ **Fixed — `build.cmd`: `/DAGENT` lost** on the `TraySlimAgent.exe` compile line: the agent was compiled like the CLI (console subsystem instead of window). → Option restored.
- ⚠️ **Fixed — `Log` not taken into account live** by the payload: explorer had to be restarted. → `g_logEnabled` changed to `std::atomic<bool>` and reread in `SettingsWatcherThread`.
- ⚠️ **Fixed — unreadable logs in the UI**: `agent.log` is UTF-8 with BOM, `payload.log` is UTF-16LE without BOM. → Adapted decoding (BOM/UTF-16 pattern detection, UTF-8 fallback), line-ending conversion.
- ⚠️ **Fixed — `TraySlim.exe on`/`off` overwrote the Run key**: the UI restores the user's choice after each operation.
- ⚠️ **Fixed — stray `.manifest` file**: Common Controls manifest embedded via `/MANIFEST:EMBED`.

### Additions

- `TraySlimGui.exe`: enable/disable, detailed state, "Start with Windows", logs; reuses `TraySlim.exe on --log` / `off`.
- GDI+ redesign: rounded cards, drawn switches, state grid, separate logs, Windows 11 rounded corners, application icon.
- Multi-size icon (`src\TraySlim.ico`) embedded in the three executables.

### Tests

- Programmatic clicks on the switches, Run key check, UIA (`VOLUME ABSENT` / `VOLUME VISIBLE`), `PrintWindow` screenshots.

## 2026-12-21 — Initial version (CLI + agent + payload)

### ⚠️ Errors and issues

- ⚠️ **Version limitation**: depends on `SystemTray.dll` 2610.23000.0 (`TimeDateStamp` `0x6ADBF8AA`, `SizeOfImage` `0x204000`, constructor RVA `IconView::IconView(void)` `0x3AE28`, prologue checked). On a Windows update, the hook refuses to install without crashing.
- ⚠️ **Late injection**: if the payload arrives after `SystemTray.dll` is loaded, the agent restarts explorer (max 2 times, 8 s apart) to inject early (`HookEarly=1`).
- ⚠️ **Antivirus/EDR risk** flagged from the design stage.

### Additions

- `TraySlim.exe`: `on [--log]`, `off`, `status` (HKCU only, no elevation).
- `TraySlimAgent.exe`: resident agent, reinjection into any new explorer, automatic startup via `HKCU\...\Run`.
- `TraySlimPayload.dll`: MinHook 1.3.3 hook on `winrt::SystemTray::implementation::IconView::IconView(void)`, hiding of the Volume `TextIconContent` and recalculation of the `ControlCenterButton` panel (adapted from the Windhawk mod "taskbar-tray-system-icon-tweaks", GPL-3.0).
- Build `build.cmd`, GPL-3.0-or-later license, MinHook BSD 2-Clause, SPDX headers, `tools\check_volume_icon.ps1`, `tools\make_icon.py`, README.

### Tests

- `on` on a fresh explorer: 4.9 s; `off`: ~0.14 s; repeated cycles: ~0.14 s; reinjection after manual explorer restart: ~3 s; Run key simulation: 4.5 s; stability > 2 min; UIA and screenshots confirmed.
