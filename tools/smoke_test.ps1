# SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
# Smoke test CLI : vérifie les options autostart/log/theme/status et les codes
# d'erreur, puis restaure les valeurs d'origine (ne touche pas à Enabled).
param([string]$Exe = (Join-Path $PSScriptRoot '..\bin\SoundIconHider.exe'))

$ErrorActionPreference = 'Stop'
$Exe = [IO.Path]::GetFullPath($Exe)
if (-not (Test-Path $Exe)) {
  Write-Output "Introuvable : $Exe"
  exit 2
}

$key = 'HKCU:\Software\SoundIconHider'
$runKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$backupFile = Join-Path $env:TEMP 'SoundIconHider-smoke-backup.clixml'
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
  $item = Get-ItemProperty $runKey -Name SoundIconHider -ErrorAction SilentlyContinue
  if ($null -eq $item) { return $null }
  return [string]$item.SoundIconHider
}

function Restore-Values($values) {
  foreach ($pair in @(@('Log', $values.Log), @('GuiTheme', $values.GuiTheme),
                      @('Lang', $values.Lang))) {
    $name = $pair[0]
    $value = $pair[1]
    if ($null -eq $value) {
      Remove-ItemProperty $key -Name $name -ErrorAction SilentlyContinue
    } else {
      Set-ItemProperty $key -Name $name -Value ([uint32]$value) -Type DWord
    }
  }
  if ($null -eq $values.Run) {
    Remove-ItemProperty $runKey -Name SoundIconHider -ErrorAction SilentlyContinue
  } else {
    Set-ItemProperty $runKey -Name SoundIconHider -Value ([string]$values.Run) -Type String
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
$origRun = Get-RunValue
[pscustomobject]@{ Log = $origLog; GuiTheme = $origTheme; Lang = $origLang; Run = $origRun } |
  Export-Clixml -Path $backupFile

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
  Check ($r.Code -eq 0 -and $r.Out -match 'SoundIconHider 1\.0\.0') 'version'
  $r = Invoke-Cli @('--version')
  Check ($r.Code -eq 0 -and $r.Out -match '1\.0\.0') '--version'
  $r = Invoke-Cli @('status')
  Check ($r.Out -match 'Version\s*:\s*1\.0\.0') 'status affiche la version'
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
  Check ($r.Code -eq 0 -and (Get-RunValue) -match 'SoundIconHiderAgent\.exe') 'autostart on -> cle Run presente'
  $r = Invoke-Cli @('autostart', 'peut-etre')
  Check ($r.Code -eq 2) 'autostart invalide -> code 2'
  $r = Invoke-Cli @('log', 'peut-etre')
  Check ($r.Code -eq 2) 'log invalide -> code 2'
  $r = Invoke-Cli @('on', 'foo')
  Check ($r.Code -eq 2) 'on argument invalide -> code 2'
  $r = Invoke-Cli @('on', '--log', 'extra')
  Check ($r.Code -eq 2) 'on arguments en trop -> code 2'
  $r = Invoke-Cli @('status', 'extra')
  Check ($r.Code -eq 2) 'status argument en trop -> code 2'
} finally {
  Restore-Values ([pscustomobject]@{ Log = $origLog; GuiTheme = $origTheme; Lang = $origLang; Run = $origRun })
  Remove-Item $backupFile -Force -ErrorAction SilentlyContinue
}

if ($failures -gt 0) {
  Write-Output "$failures test(s) en echec."
  exit 1
}
Write-Output 'Tous les tests CLI sont passes.'
exit 0
