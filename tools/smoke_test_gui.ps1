# SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
# Smoke test GUI : lance TraySlimGui.exe, verifie par UI Automation la presence
# des boutons/options attendus (et l'absence des anciens interrupteurs), puis
# ferme la fenetre et restaure la geometrie memorisee.
# Execution locale uniquement : en CI (GITHUB_ACTIONS/CI), le runner n'a pas de
# bureau interactif exploitable par UIA et le script s'arrete avec SKIP.
param([string]$Exe = (Join-Path $PSScriptRoot '..\bin\TraySlimGui.exe'))

$ErrorActionPreference = 'Stop'
$Exe = [IO.Path]::GetFullPath($Exe)
if (-not (Test-Path $Exe)) {
  Write-Output "Introuvable : $Exe"
  exit 2
}

# Le runner GitHub n'offre pas de bureau interactif exploitable par UIA
# (fenetre creee mais aucun controle descendant accessible).
if ($env:GITHUB_ACTIONS -eq 'true' -or $env:CI -eq 'true') {
  Write-Output 'SKIP smoke test GUI : execution locale requise (pas de bureau interactif en CI).'
  exit 0
}

Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$key = 'HKCU:\Software\TraySlim'
$geometryNames = @('GuiX', 'GuiY', 'GuiWidth', 'GuiHeight')
$geometry = @{}
foreach ($name in $geometryNames) {
  $item = Get-ItemProperty $key -Name $name -ErrorAction SilentlyContinue
  if ($null -eq $item) { $geometry[$name] = $null }
  else { $geometry[$name] = [uint32]$item.$name }
}

$failures = 0
$proc = $null
$skip = $false

function Check([bool]$cond, [string]$label) {
  if ($cond) { Write-Output "OK   $label" }
  else { Write-Output "FAIL $label"; $script:failures++ }
}

function Test-ButtonName([hashtable]$names, [string]$pattern) {
  foreach ($n in $names.Keys) {
    if ($n -match $pattern) { return $true }
  }
  return $false
}

try {
  $proc = Start-Process -FilePath $Exe -PassThru
  $root = [Windows.Automation.AutomationElement]::RootElement
  $condPid = New-Object Windows.Automation.PropertyCondition(
    [Windows.Automation.AutomationElement]::ProcessIdProperty, $proc.Id)
  $condCls = New-Object Windows.Automation.PropertyCondition(
    [Windows.Automation.AutomationElement]::ClassNameProperty, 'TraySlimGuiWindow')
  $cond = New-Object Windows.Automation.AndCondition($condPid, $condCls)
  $win = $null
  for ($i = 0; $i -lt 50 -and $null -eq $win; $i++) {
    Start-Sleep -Milliseconds 200
    $win = $root.FindFirst([Windows.Automation.TreeScope]::Children, $cond)
  }
  if ($null -eq $win -and
      ($env:GITHUB_ACTIONS -eq 'true' -or $env:CI -eq 'true')) {
    $skip = $true
    Write-Output 'SKIP smoke test GUI : fenetre introuvable (pas de bureau interactif en CI).'
  } else {
    Check ($null -ne $win) 'fenetre GUI ouverte'
  }

  if ($null -ne $win) {
    $condB = New-Object Windows.Automation.PropertyCondition(
      [Windows.Automation.AutomationElement]::ControlTypeProperty,
      [Windows.Automation.ControlType]::Button)
    $names = @{}
    for ($i = 0; $i -lt 30; $i++) {
      Start-Sleep -Milliseconds 200
      $btns = $win.FindAll([Windows.Automation.TreeScope]::Descendants, $condB)
      $names = @{}
      foreach ($b in $btns) {
        $n = $b.Current.Name
        if ($n) { $names[$n] = $true }
      }
      if (Test-ButtonName $names '(Red\u00e9marrer Explorer|Restart Explorer)') { break }
    }

    Check (Test-ButtonName $names '^Volume$') 'bouton Volume'
    Check (Test-ButtonName $names '^(R\u00e9seau|Network)$') 'bouton Reseau'
    Check (Test-ButtonName $names '^(Batterie|Battery)$') 'bouton Batterie'
    Check (Test-ButtonName $names '^(Red\u00e9marrer Explorer|Restart Explorer)$') 'bouton Redemarrer Explorer'
    Check (Test-ButtonName $names '(R\u00e9duire la largeur dans la barre des t\u00e2ches|Reduce width in the taskbar)') 'bouton reduire la largeur'
    Check (Test-ButtonName $names "(D\u00e9placer l'ordre des fen\u00eatres dans la barre des t\u00e2ches|Reorder windows in the taskbar)") 'bouton deplacer l''ordre'
    Check (Test-ButtonName $names '(D\u00e9marrer avec Windows|Start with Windows)') 'bouton demarrer avec Windows'
    Check (Test-ButtonName $names '^(\u00c0 propos|About)$') 'bouton A propos'
    Check (-not (Test-ButtonName $names "(Notification d'\u00e9chec|Failure notification)")) 'aucune option de notification'
    Check (-not (Test-ButtonName $names '(Masquer les ic\u00f4nes|Hide icons)')) 'aucun interrupteur global de masquage'

    try {
      $win.GetCurrentPattern([Windows.Automation.WindowPattern]::Pattern).Close()
    } catch {
    }
    Start-Sleep -Milliseconds 800
  }
} catch {
  Write-Output "FAIL exception : $_"
  $failures++
} finally {
  if ($null -ne $proc) {
    try {
      if (-not $proc.HasExited) {
        if (-not $proc.CloseMainWindow()) { }
        if (-not $proc.WaitForExit(3000)) {
          Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
        }
      }
    } catch {
    }
  }
  foreach ($name in $geometryNames) {
    if ($null -eq $geometry[$name]) {
      Remove-ItemProperty $key -Name $name -ErrorAction SilentlyContinue
    } else {
      Set-ItemProperty $key -Name $name -Value $geometry[$name] -Type DWord
    }
  }
}

if ($skip) {
  exit 0
}
if ($failures -gt 0) {
  Write-Output "$failures test(s) GUI en echec."
  exit 1
}
Write-Output 'Tous les tests GUI sont passes.'
exit 0
