# SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
# Smoke test CLI : vérifie les options autostart/log/theme/lang/icons/compact/reorder/
# status/about/version et les codes d'erreur, puis restaure les valeurs
# d'origine (ne touche pas à Enabled ni aux journaux).
param([string]$Exe = (Join-Path $PSScriptRoot '..\bin\TraySlim.exe'))

$ErrorActionPreference = 'Stop'
$Exe = [IO.Path]::GetFullPath($Exe)
if (-not (Test-Path $Exe)) {
  Write-Output "Introuvable : $Exe"
  exit 2
}

$key = 'HKCU:\Software\TraySlim'
$runKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$backupFile = Join-Path $env:TEMP 'TraySlim-smoke-backup.clixml'
$failures = 0

function Check([bool]$cond, [string]$label) {
  if ($cond) { Write-Output "OK   $label" }
  else { Write-Output "FAIL $label"; $script:failures++ }
}

function Invoke-Cli([string[]]$cliArgs) {
  $out = & $Exe @cliArgs 2>&1 | Out-String
  return [pscustomobject]@{ Code = $LASTEXITCODE; Out = $out }
}

function Get-RegDword([string]$name) {
  $item = Get-ItemProperty $key -Name $name -ErrorAction SilentlyContinue
  if ($null -eq $item) { return $null }
  return [uint32]$item.$name
}

function Get-RunValue {
  $item = Get-ItemProperty $runKey -Name TraySlim -ErrorAction SilentlyContinue
  if ($null -eq $item) { return $null }
  return [string]$item.TraySlim
}

function Restore-RegDword([string]$name, $value) {
  if ($null -eq $value) {
    Remove-ItemProperty $key -Name $name -ErrorAction SilentlyContinue
  } else {
    Set-ItemProperty $key -Name $name -Value ([uint32]$value) -Type DWord
  }
}

function Restore-Values($values) {
  foreach ($pair in @(@('Log', $values.Log), @('GuiTheme', $values.GuiTheme),
                      @('Lang', $values.Lang), @('HideIcons', $values.HideIcons),
                      @('TaskbarCompact', $values.TaskbarCompact),
                      @('ThumbnailReorder', $values.ThumbnailReorder),
                      @('ThumbnailReorderSupport', $values.ThumbnailReorderSupport))) {
    Restore-RegDword $pair[0] $pair[1]
  }
  if ($null -eq $values.Run) {
    Remove-ItemProperty $runKey -Name TraySlim -ErrorAction SilentlyContinue
  } else {
    Set-ItemProperty $runKey -Name TraySlim -Value ([string]$values.Run) -Type String
  }
}

# Restaure une sauvegarde laissée par une exécution interrompue précédemment.
if (Test-Path $backupFile) {
  try {
    Restore-Values (Import-Clixml $backupFile)
  } catch {
  }
  Remove-Item $backupFile -Force -ErrorAction SilentlyContinue
}

$origLog = Get-RegDword 'Log'
$origTheme = Get-RegDword 'GuiTheme'
$origLang = Get-RegDword 'Lang'
$origIcons = Get-RegDword 'HideIcons'
$origCompact = Get-RegDword 'TaskbarCompact'
$origReorder = Get-RegDword 'ThumbnailReorder'
$origSupport = Get-RegDword 'ThumbnailReorderSupport'
$origRun = Get-RunValue
[pscustomobject]@{ Log = $origLog; GuiTheme = $origTheme; Lang = $origLang
                   HideIcons = $origIcons
                   TaskbarCompact = $origCompact
                   ThumbnailReorder = $origReorder
                   ThumbnailReorderSupport = $origSupport
                   Run = $origRun } | Export-Clixml -Path $backupFile

try {
  $r = Invoke-Cli @('inconnu')
  Check ($r.Code -eq 2) 'commande inconnue -> code 2'
  $r = Invoke-Cli @('theme', 'rose')
  Check ($r.Code -eq 2) 'theme invalide -> code 2'
  $r = Invoke-Cli @('theme', 'light')
  Check ($r.Code -eq 0 -and (Get-RegDword 'GuiTheme') -eq 1) 'theme light -> GuiTheme=1'
  $r = Invoke-Cli @('status')
  Check ($r.Out -match '(clair|light)') 'status affiche le theme clair'
  $r = Invoke-Cli @('theme', 'dark')
  Check ($r.Code -eq 0 -and (Get-RegDword 'GuiTheme') -eq 2) 'theme dark -> GuiTheme=2'
  $r = Invoke-Cli @('status')
  Check ($r.Out -match '(sombre|dark)') 'status affiche le theme sombre'
  $r = Invoke-Cli @('theme', 'clair')
  Check ($r.Code -eq 0 -and (Get-RegDword 'GuiTheme') -eq 1) 'alias clair -> GuiTheme=1'
  $r = Invoke-Cli @('theme', 'auto')
  Check ($r.Code -eq 0 -and (Get-RegDword 'GuiTheme') -eq 0) 'theme auto -> GuiTheme=0'
  $r = Invoke-Cli @('lang', 'en')
  Check ($r.Code -eq 0 -and (Get-RegDword 'Lang') -eq 2) 'lang en -> Lang=2'
  $r = Invoke-Cli @('status')
  Check ($r.Out -match 'Setting\s*:') 'status en anglais'
  $r = Invoke-Cli @('lang', 'fr')
  Check ($r.Code -eq 0 -and (Get-RegDword 'Lang') -eq 1) 'lang fr -> Lang=1'
  $r = Invoke-Cli @('lang', 'auto')
  Check ($r.Code -eq 0 -and (Get-RegDword 'Lang') -eq 0) 'lang auto -> Lang=0'
  $r = Invoke-Cli @('lang', 'rose')
  Check ($r.Code -eq 2) 'lang invalide -> code 2'
  $r = Invoke-Cli @('version')
  Check ($r.Code -eq 0 -and $r.Out -match 'TraySlim \d+\.\d+\.\d+(?:-[a-z]+)*') 'version'
  $ver = if ($r.Out -match '(\d+\.\d+\.\d+(?:-[a-z]+)*)') { $Matches[1] } else { '' }
  $r = Invoke-Cli @('--version')
  Check ($r.Code -eq 0 -and $ver -and $r.Out -match [regex]::Escape($ver)) '--version'
  $r = Invoke-Cli @('status')
  Check ($r.Out -match ('Version\s*:\s*' + [regex]::Escape($ver)) -and $ver) 'status affiche la version'
  $r = Invoke-Cli @('log', 'off')
  Check ($r.Code -eq 0 -and (Get-RegDword 'Log') -eq 0) 'log off -> Log=0'
  $r = Invoke-Cli @('status')
  Check ($r.Out -match 'Log=0') 'status affiche Log=0'
  $r = Invoke-Cli @('log', 'on')
  Check ($r.Code -eq 0 -and (Get-RegDword 'Log') -eq 1) 'log on -> Log=1'
  $r = Invoke-Cli @('status')
  Check ($r.Out -match 'Log=1') 'status affiche Log=1'
  $r = Invoke-Cli @('autostart', 'off')
  Check ($r.Code -eq 0 -and $null -eq (Get-RunValue)) 'autostart off -> cle Run absente'
  $r = Invoke-Cli @('autostart', 'on')
  Check ($r.Code -eq 0 -and (Get-RunValue) -match 'TraySlimAgent\.exe') 'autostart on -> cle Run presente'
  $r = Invoke-Cli @('autostart', 'peut-etre')
  Check ($r.Code -eq 2) 'autostart invalide -> code 2'
  $r = Invoke-Cli @('log', 'peut-etre')
  Check ($r.Code -eq 2) 'log invalide -> code 2'
  $r = Invoke-Cli @('on', 'foo')
  Check ($r.Code -eq 2) 'on argument invalide -> code 2'
  $r = Invoke-Cli @('on', '--log', 'extra')
  Check ($r.Code -eq 2) 'on arguments en trop -> code 2'
  $r = Invoke-Cli @('on', '--log', '--log')
  Check ($r.Code -eq 2) 'on option dupliquee -> code 2'
  $r = Invoke-Cli @('off', '--keep-autostart', 'extra')
  Check ($r.Code -eq 2) 'off arguments en trop -> code 2'
  $r = Invoke-Cli @('restart-explorer', 'extra')
  Check ($r.Code -eq 2) 'restart-explorer argument en trop -> code 2'
  $r = Invoke-Cli @('status', 'extra')
  Check ($r.Code -eq 2) 'status argument en trop -> code 2'
  $r = Invoke-Cli @('icons', 'network')
  Check ($r.Code -eq 0 -and (Get-RegDword 'HideIcons') -eq 2) 'icons network -> HideIcons=2'
  $r = Invoke-Cli @('icons')
  Check ($r.Code -eq 0 -and $r.Out -match '(seau|network)') 'icons affiche le choix'
  $r = Invoke-Cli @('icons', 'volume', 'battery')
  Check ($r.Code -eq 0 -and (Get-RegDword 'HideIcons') -eq 5) 'icons volume battery -> HideIcons=5'
  $r = Invoke-Cli @('icons', 'all')
  Check ($r.Code -eq 0 -and (Get-RegDword 'HideIcons') -eq 7) 'icons all -> HideIcons=7'
  $r = Invoke-Cli @('icons', 'none')
  Check ($r.Code -eq 0 -and (Get-RegDword 'HideIcons') -eq 0) 'icons none -> HideIcons=0'
  $r = Invoke-Cli @('icons', 'volume')
  Check ($r.Code -eq 0 -and (Get-RegDword 'HideIcons') -eq 1) 'icons volume -> HideIcons=1'
  $r = Invoke-Cli @('icons', 'inconnue')
  Check ($r.Code -eq 2) 'icons invalide -> code 2'
  $r = Invoke-Cli @('status')
  Check ($r.Out -match 'volume') 'status affiche les icones'
  $r = Invoke-Cli @('compact', 'on')
  Check ($r.Code -eq 0 -and (Get-RegDword 'TaskbarCompact') -eq 1) 'compact on -> TaskbarCompact=1'
  $r = Invoke-Cli @('compact', 'off')
  Check ($r.Code -eq 0 -and (Get-RegDword 'TaskbarCompact') -eq 0) 'compact off -> TaskbarCompact=0'
  $r = Invoke-Cli @('compact', 'peut-etre')
  Check ($r.Code -eq 2) 'compact invalide -> code 2'
  $winBuild = 0
  try {
    $winBuild = [int](Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion').CurrentBuildNumber
  } catch {
  }
  $reorderSupported = $winBuild -ge 26100 -and $origSupport -ne 2
  $r = Invoke-Cli @('reorder', 'on')
  if ($reorderSupported) {
    Check ($r.Code -eq 0 -and (Get-RegDword 'ThumbnailReorder') -eq 1) 'reorder on -> ThumbnailReorder=1'
  } else {
    Check ($r.Code -eq 2) 'reorder on refuse hors prise en charge -> code 2'
  }
  $r = Invoke-Cli @('status')
  Check ($r.Out -match '(Miniatures|Thumbnails)\s*:') 'status affiche le reordonnancement des miniatures'
  $r = Invoke-Cli @('reorder', 'off')
  Check ($r.Code -eq 0 -and (Get-RegDword 'ThumbnailReorder') -eq 0) 'reorder off -> ThumbnailReorder=0'
  $r = Invoke-Cli @('reorder', 'peut-etre')
  Check ($r.Code -eq 2) 'reorder invalide -> code 2'
  Set-ItemProperty $key -Name 'ThumbnailReorderSupport' -Value 2 -Type DWord
  $r = Invoke-Cli @('reorder', 'on')
  Check ($r.Code -eq 2 -and (Get-RegDword 'ThumbnailReorder') -eq 0) 'reorder refuse si signatures introuvables'
  $r = Invoke-Cli @('status')
  Check ($r.Out -match '(non pris en charge|not supported)') 'status affiche non pris en charge'
  Restore-RegDword 'ThumbnailReorderSupport' $origSupport
  $r = Invoke-Cli @('status')
  Check ($r.Out -match '(Barre des t|Taskbar)') 'status affiche la barre des taches'
  $r = Invoke-Cli @('about')
  Check ($r.Code -eq 0 -and $r.Out -match 'GPL-3\.0-or-later' -and
         $r.Out -match 'github\.com/JC-LGMS/TraySlim') 'about'
  $r = Invoke-Cli @('log', 'path')
  Check ($r.Code -eq 0 -and $r.Out -match 'TraySlim') 'log path'
  $r = Invoke-Cli @('log', 'clear')
  Check ($r.Code -eq 2 -and $r.Out -match '--yes') 'log clear sans --yes -> code 2'
  $r = Invoke-Cli @('log', 'clear', '--yes', 'extra')
  Check ($r.Code -eq 2) 'log clear argument en trop -> code 2'
  $r = Invoke-Cli @('install', 'extra')
  Check ($r.Code -eq 2) 'install argument en trop -> code 2'
  $r = Invoke-Cli @('uninstall', 'extra')
  Check ($r.Code -eq 2) 'uninstall argument en trop -> code 2'
} finally {
  Restore-Values ([pscustomobject]@{ Log = $origLog; GuiTheme = $origTheme
    Lang = $origLang; HideIcons = $origIcons
    TaskbarCompact = $origCompact; ThumbnailReorder = $origReorder
    ThumbnailReorderSupport = $origSupport
    Run = $origRun })
  Remove-Item $backupFile -Force -ErrorAction SilentlyContinue
}

if ($failures -gt 0) {
  Write-Output "$failures test(s) en echec."
  exit 1
}
Write-Output 'Tous les tests CLI sont passes.'
exit 0
