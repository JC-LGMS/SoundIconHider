# SoundIconHider

[Français](README.md) | **English**

Hides the **Volume** icon from the Windows 11 notification area (system tray)
without uninstalling or modifying any other application.

Windows 11 24H2+ no longer provides a native setting to hide system icons
(Volume / Network / Battery): Settings → Personalization → Taskbar only lists
Emoji and Touch keyboard, and the legacy `HideSCAVolume` value no longer has
any effect. This tool acts directly on the taskbar XAML UI.

## Features

- Instant hiding and restoring of the notification area Volume icon.
- Everything runs as a standard user, with no administrator rights; per-user
  settings under `HKCU` and full reversibility (`off`).
- CLI (`on`, `off`, `status`), resident agent and automatic startup at sign-in.
- Graphical interface: Enable / Start with Windows switches, detailed status,
  colour-coded Agent and Payload logs (errors and warnings are highlighted),
  light/dark `Auto` or manual theme (using the system palette in High Contrast
  mode) following the Windows accent colour, **French or English UI**
  (`Auto` follows Windows, manual `FR`/`EN`), mixed-DPI monitor support, and
  window position/size persistence.
- Full French/English localisation: UI, CLI, agent and payload messages; log
  lines already written keep their original language.

## Usage

```powershell
cd bin

.\SoundIconHiderGui.exe              # graphical interface
.\SoundIconHider.exe on              # hides the icon + starts the agent + autostart
.\SoundIconHider.exe off             # restores the icon + removes autostart
.\SoundIconHider.exe status          # full status
.\SoundIconHider.exe on --log        # same as "on" and enables diagnostic logs
.\SoundIconHider.exe autostart on    # starts the agent with Windows
.\SoundIconHider.exe autostart off   # removes startup with Windows
.\SoundIconHider.exe log on          # enables diagnostic logs (live)
.\SoundIconHider.exe log off         # disables diagnostic logs (live)
.\SoundIconHider.exe theme auto      # interface theme: follows Windows
.\SoundIconHider.exe theme light     # light theme (alias: clair)
.\SoundIconHider.exe theme dark      # dark theme (alias: sombre)
.\SoundIconHider.exe lang auto       # language: follows Windows
.\SoundIconHider.exe lang fr         # French (aliases: francais, french)
.\SoundIconHider.exe lang en         # English (aliases: english, anglais)
.\SoundIconHider.exe version         # version (aliases: --version, -v)
```

Every graphical option is also available from the command line; any new
feature must keep this GUI/CLI parity:

| Option | Command | Effect |
|---|---|---|
| Hide / restore the Volume icon | `on` / `off` | Enables/disables masking, the agent and (for `on`/`off`) autostart |
| Start with Windows | `autostart on\|off` | Adds/removes only the Run value, without stopping the running agent |
| Diagnostic logs | `log on\|off` (or `on --log`) | Changes `Log` live, without restarting explorer |
| Interface theme | `theme auto\|light\|dark` | `auto` follows Windows; aliases `clair` and `sombre`; applied live if the UI is open |
| Application language | `lang auto\|fr\|en` | `auto` follows Windows; aliases `francais`/`french` and `anglais`/`english`; applied live (UI + new log lines) |
| Version | `version` (or `--version`, `-v`) | Prints `SoundIconHider 1.0.0`; version is also shown in the title bar, Logs header and `status` |
| Full status | `status` | Setting, agent, explorer, payload, icon, autostart, logs, theme, language, version |

- `on` writes `HKCU\Software\SoundIconHider\Enabled=1`, installs the
  `SoundIconHider` value under
  `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` (starts
  `SoundIconHiderAgent.exe` at sign-in) and injects the payload into
  `explorer.exe`. It does not change the log setting, except with `--log`,
  which enables logs (`Log=1`).
- `off` sets `Enabled=0`: the payload immediately restores the icon, the agent
  stops and the Run value is removed. The payload stays loaded in explorer
  until its next restart, with no effect.
- The graphical interface does not enable logs when opened: it keeps the
  existing `Log` setting (use `log on|off` to change it) and calls
  `SoundIconHider.exe on --log` / `off` (enabling from the UI therefore turns
  logs on). The “Start with Windows” switch only drives the Run value without
  stopping the running agent; its choice is preserved across `on`/`off`. When
  disabled, the icon stays hidden for the current session but will no longer
  be hidden automatically at the next sign-in until the agent is started
  again. Changes made from the CLI (`autostart`, `log`, `theme`, `lang`) are
  reflected live in an open UI.

### Diagnostic logs

Enabled by `on --log`, `log on`, or by enabling from the graphical interface
(can be changed live without restarting explorer):

- `%LOCALAPPDATA%\SoundIconHider\agent.log`
- `%LOCALAPPDATA%\SoundIconHider\payload.log`
- `HKCU\Software\SoundIconHider`: `Enabled`, `Log`, `HookPid`, `HookEarly`,
  `AppliedPid`, `Kick`, `LastInjectStep`, `LastInjectError`, `GuiX`, `GuiY`,
  `GuiWidth`, `GuiHeight`, `GuiTheme`, `Lang`.

Logs are capped at ~2 MiB (the previous file is rotated to `.old`) and the UI
only reads their tail (last 250 lines).

## How it works

1. `SoundIconHiderAgent.exe` (resident windowless agent) finds the
   `explorer.exe` process owning `Shell_TrayWnd` and injects
   `SoundIconHiderPayload.dll` into it (`OpenProcess` + `CreateRemoteThread` +
   `LoadLibraryW`, same user).
2. The payload installs a `MinHook` hook on the
   `winrt::SystemTray::implementation::IconView::IconView(void)` constructor of
   `SystemTray.dll` (fixed address in the target version). On each `Loaded`
   event of a taskbar `IconView`, it reads the `TextBlock` (`InnerTextBlock`)
   glyph: if it is a Volume glyph (U+E74F, U+E992–E995, U+EA85, U+EBC5) and the
   setting is enabled, it hides the content and recomputes the
   `ControlCenterButton` panel layout (WrapGrid or StackPanel) so Network and
   Battery move back without a gap.
3. `SystemTray.dll` loads about 2 s after explorer starts. If the payload is
   injected after `SystemTray.dll` has loaded, existing icons miss the hook:
   the payload reports it (`HookEarly=0`) and the agent then restarts explorer
   once so it can inject early (`HookEarly=1`), only when explorer has just
   started (less than 2 minutes ago); otherwise it logs a warning and asks to
   restart explorer manually so open windows are not closed. This is the
   typical sign-in case: the icon is hidden ~4–5 s after sign-in, with a brief
   explorer restart.
4. The agent automatically re-injects into any new explorer instance (manual
   taskbar restart, etc.) and checks via `AppliedPid` that the icon is actually
   handled.

Masking only affects the notification area icon. The volume slider in the
Quick Settings flyout and third-party icons (for example EarTrumpet) are not
modified.

## Building

```bat
build.cmd
```

Requirements:

- Visual Studio Build Tools with the C++ x64 workload (discovered through
  `vswhere.exe`, fallback to Visual Studio 2019 Build Tools);
- Windows SDK 10.0.19041.0 with the C++/WinRT headers
  (`Include\10.0.19041.0\cppwinrt`);
- MinHook 1.3.3 vendored in `third_party\minhook` (BSD 2-Clause,
  `third_party\minhook\LICENSE.txt`).

Outputs in `bin\`: `SoundIconHider.exe` (CLI), `SoundIconHiderAgent.exe`
(windowless agent), `SoundIconHiderGui.exe` (graphical interface) and
`SoundIconHiderPayload.dll`.

Close the UI and the agent before rebuilding (running `.exe` files are locked
by Windows). If `SoundIconHiderPayload.dll` is already loaded in explorer, the
script cannot overwrite it: it writes the new file to
`bin\SoundIconHiderPayload.dll.new` and prints a warning. Procedure:

```powershell
.\bin\SoundIconHider.exe off
Stop-Process -Name explorer -Force   # or sign out
# wait for explorer to restart, run build.cmd again, then:
.\bin\SoundIconHider.exe on
```

## Compatibility

Targeted constants (verified in `src\payload\SoundIconHiderPayload.cpp`):

| Item | Value |
|---|---|
| `SystemTray.dll` | `C:\Windows\SystemApps\MicrosoftWindows.Client.Core_cw5n1h2txyewy\SystemTray.dll`, version 2610.23000.0 (Windows 11 26H2, build 26300.10253) |
| PE `TimeDateStamp` | `0x6ADBF8AA` |
| `SizeOfImage` | `0x204000` |
| `IconView::IconView(void)` constructor RVA | `0x3AE28` |
| Expected prologue | `48 89 5C 24 10 48 89 74 24 18 55 57 41 54` |

If `SystemTray.dll` does not match exactly (Windows update, another build),
the hook **refuses to install** (no crash) and the icon stays visible. To
update:

1. Fetch the public symbols of `SystemTray.dll` from the Microsoft symbol
   server (the PDB contains the private symbol
   `winrt::SystemTray::implementation::IconView::IconView(void)`; PDB
   identifier/age are in the PE debug directory, e.g. with
   `dumpbin /headers`).
2. Resolve the symbol address (DbgHelp `SymLoadModuleExW` +
   `SymEnumSymbolsW`), derive the RVA, then read `TimeDateStamp`,
   `SizeOfImage` and the 14 prologue bytes with `dumpbin /headers` and
   `dumpbin /disasm /range:...`.
3. Update `kExpectedTimeDateStamp`, `kExpectedSizeOfImage`,
   `kIconViewCtorRva` and `kExpectedPrologue` in the payload, then rebuild.

Known limitations:

- Per-session/per-user tool (`HKCU`); must be enabled separately for each
  Windows account.
- DLL injection into `explorer.exe` may be flagged by antivirus/EDR software
  (generic injector behaviour).
- After an unsupported Windows update, the agent may restart explorer up to
  two times before giving up (no infinite loop).
- The early hook is installed inside the `SystemTray.dll` load notification
  (under the loader lock): registry/log writes are deferred outside that lock,
  but MinHook installation itself keeps a very rare residual risk of stalling
  explorer startup.
- The automated check `tools\check_volume_icon.ps1` uses UI Automation (the
  localised accessible name of the system button — FR/EN/DE/ES/IT/PT/PL/RU/
  JA/KO, overridable with `-NamePattern`; exit code 3 “unsupported language”
  otherwise).
- Not validated: Windows whose system language is neither French nor English
  (`Auto` then falls back to English), a full Windows restart and another
  user account.
- CLI smoke test: `powershell -File tools\smoke_test.ps1` (backs up and
  restores `Log`, `GuiTheme`, `Lang` and the Run value; does not touch
  `Enabled`); log classifier and log tail reader self-tests:
  `build\test_log_classifier.exe` and `build\test_log_io.exe`; all are also run
  by GitHub Actions (`.github\workflows\build.yml`).

## Files

```
build.cmd                              build (icon resource included)
.github\workflows\build.yml            GitHub Actions CI (build + tests)
src\common\Lang.h                     shared language setting (Lang, Auto/FR/EN)
src\common\Version.h                  shared version (1.0.0)
src\gui\LogClassifier.h               FR/EN log line classifier
src\gui\LogIo.h                       log tail reader + sliding window update
src\payload\SoundIconHiderPayload.cpp  injected DLL (hook + XAML masking)
src\injector\SoundIconHider.cpp        CLI + agent (same source, /DAGENT)
src\gui\SoundIconHiderGui.cpp          GDI+ UI (theme, accent, language, logs)
src\SoundIconHider.rc                  icon resource for the .exe files
src\SoundIconHider.ico                 multi-size icon (16 to 256 px)
assets\appicon.png                     1024 px source icon
tools\make_icon.py                     regenerates appicon.png and the .ico (Pillow)
tools\check_volume_icon.ps1            UIA check of the icon visibility
tools\smoke_test.ps1                   CLI smoke test (options and error codes)
tools\test_log_classifier.cpp          log classifier self-test
tools\test_log_io.cpp                  log tail reader / sliding window self-test
third_party\minhook\                   MinHook 1.3.3 (BSD 2-Clause)
LICENSE                                GPL-3.0
CHANGELOG.md                           version history and errors/issues
README.md                              French README
README.en.md                           English README (this file)
```

## Acknowledgements

This project builds on third-party work and projects:

- **m417z** for the Windhawk mod **“Taskbar tray system icon tweaks”**
  ([ramensoftware/windhawk-mods](https://github.com/ramensoftware/windhawk-mods),
  GPL-3.0): Volume glyph list, `ControlCenterButton` panel layout logic
  (WrapGrid/StackPanel) and the `IconView::IconView(void)` constructor hook
  approach.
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
“Taskbar tray system icon tweaks” by m417z
(https://github.com/ramensoftware/windhawk-mods, GPL-3.0).
MinHook is distributed under BSD 2-Clause (`third_party\minhook\LICENSE.txt`).
