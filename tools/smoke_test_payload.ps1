# SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
# Test d'integration local du payload (session interactive, Windows 11 24H2+) :
# lance "on --log", verifie que les hooks et le masquage sont actifs, puis
# "off" et restaure l'etat initial du registre et de la cle Run.
param([string]$Exe = (Join-Path $PSScriptRoot '..\bin\TraySlim.exe'))

$ErrorActionPreference = 'Stop'
$Exe = [IO.Path]::GetFullPath($Exe)
if (-not (Test-Path $Exe)) {
  Write-Output "Introuvable : $Exe"
  exit 2
}

if ($env:GITHUB_ACTIONS -eq 'true' -or $env:CI -eq 'true') {
  Write-Output 'SKIP smoke test payload : non execute sur runner CI.'
  exit 0
}

Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class TrayProbe {
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr FindWindow(string cls, string title);
}
'@

if ([TrayProbe]::FindWindow('Shell_TrayWnd', $null) -eq [IntPtr]::Zero) {
  Write-Output 'SKIP smoke test payload : Shell_TrayWnd introuvable.'
  exit 0
}

$key = 'HKCU:\Software\TraySlim'
$runKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$failures = 0

function Check([bool]$cond, [string]$label) {
  if ($cond) { Write-Output "OK   $label" }
  else { Write-Output "FAIL $label"; $script:failures++ }
}

function Get-RegValue([string]$name) {
  $item = Get-ItemProperty $key -Name $name -ErrorAction SilentlyContinue
  if ($null -eq $item) { return $null }
  return [uint32]$item.$name
}

function Restore-RegValue([string]$name, $value) {
  if ($null -eq $value) {
    Remove-ItemProperty $key -Name $name -ErrorAction SilentlyContinue
  } else {
    Set-ItemProperty $key -Name $name -Value ([uint32]$value) -Type DWord
  }
}

$origEnabled = Get-RegValue 'Enabled'
$origLog = Get-RegValue 'Log'
$origIcons = Get-RegValue 'HideIcons'
$origRun = (Get-ItemProperty $runKey -Name TraySlim -ErrorAction SilentlyContinue).TraySlim

function Invoke-Cli([string[]]$cliArgs) {
  $out = & $Exe @cliArgs 2>&1 | Out-String
  return [pscustomobject]@{ Code = $LASTEXITCODE; Out = $out }
}

function Wait-State([scriptblock]$cond, [int]$seconds) {
  for ($i = 0; $i -lt $seconds * 5; $i++) {
    if (& $cond) { return $true }
    Start-Sleep -Milliseconds 200
  }
  return $false
}

try {
  $r = Invoke-Cli @('off')
  Check ($r.Code -eq 0 -or $r.Code -eq 1) 'arret initial (off)'
  & $Exe icons volume | Out-Null
  $r = Invoke-Cli @('on', '--log')
  Check ($r.Code -eq 0) 'demarrage agent et payload (on --log)'
  $hookPid = 0
  $appliedPid = 0
  $active = Wait-State {
    $script:hookPid = [int](Get-RegValue 'HookPid')
    $script:appliedPid = [int](Get-RegValue 'AppliedPid')
    $script:hookPid -ne 0 -and $script:hookPid -eq $script:appliedPid
  } 20
  Check $active 'payload hooke et applique (HookPid=AppliedPid)'
  $st = Invoke-Cli @('status')
  Check ($st.Out -match 'Payload\s*hook\S*\s*:\s*(oui|yes)') 'status : payload hooke'
  Check ($st.Out -match 'Masquage\s*actif\s*:\s*(oui|yes)') 'status : masquage actif'
  $r = Invoke-Cli @('off')
  Check ($r.Code -eq 0 -or $r.Code -eq 1) 'arret du masquage (off)'
  $stopped = Wait-State {
    [int](Get-RegValue 'AppliedPid') -eq 0 -or [int](Get-RegValue 'Enabled') -eq 0
  } 10
  Check $stopped 'AppliedPid remis a 0 apres off'
} finally {
  Restore-RegValue 'Enabled' $origEnabled
  Restore-RegValue 'Log' $origLog
  Restore-RegValue 'HideIcons' $origIcons
  if ($null -eq $origRun) {
    Remove-ItemProperty $runKey -Name TraySlim -ErrorAction SilentlyContinue
  } else {
    Set-ItemProperty $runKey -Name TraySlim -Value ([string]$origRun) -Type String
  }
  if ($origEnabled -eq 1) {
    $agent = $null
    if ($origRun -match '^\s*"([^"]+)"') { $agent = $Matches[1] }
    elseif ($origRun) { $agent = ([string]$origRun).Trim() }
    if ($agent -and (Test-Path -LiteralPath $agent)) {
      Start-Process -FilePath $agent | Out-Null
    } else {
      & $Exe on --log --keep-autostart | Out-Null
    }
  }
}

if ($failures -gt 0) {
  Write-Output "$failures test(s) payload en echec."
  exit 1
}
Write-Output 'Tous les tests payload sont passes.'
exit 0
