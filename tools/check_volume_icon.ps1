# SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
# Vérifie via UI Automation la présence de l'icône Volume dans la barre des tâches.
# Sortie : "VOLUME VISIBLE" ou "VOLUME ABSENT", avec les éléments trouvés.
param([switch]$Verbose)

Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$root = [System.Windows.Automation.AutomationElement]::RootElement
$cond = [System.Windows.Automation.Condition]::TrueCondition

function Find-Tray([System.Windows.Automation.AutomationElement]$parent, [string]$cls) {
  $c = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::ClassNameProperty, $cls)
  return $parent.FindFirst([System.Windows.Automation.TreeScope]::Children, $c)
}

$tray = Find-Tray $root 'Shell_TrayWnd'
if (-not $tray) { Write-Output 'BARRE INTROUVABLE'; exit 2 }

$all = $tray.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond)
$hits = @()
foreach ($el in $all) {
  $name = $el.Current.Name
  $aid = $el.Current.AutomationId
if ($el.Current.ClassName -eq 'SystemTray.OmniButtonCenter' -and
    $el.Current.AutomationId -eq 'SystemTrayIcon' -and
    $name -match '^Volume\b') {
    # Filtre limité au bouton système Windows (évite les applis tierces) ;
    # le nom accessible reste sensible à la langue de Windows (FR/EN).
    $hits += [pscustomobject]@{
      Name = $name
      Type = $el.Current.ControlType.ProgrammaticName
      Class = $el.Current.ClassName
      AutomationId = $aid
      Offscreen = $el.Current.IsOffscreen
      Bounds = $el.Current.BoundingRectangle.ToString()
    }
  }
}

if ($Verbose) {
  $hits | Format-Table -AutoSize -Wrap | Out-String -Width 200 | Write-Output
}

# Seuls les éléments réellement visibles (dans la barre, pas hors écran) comptent.
$visible = @($hits | Where-Object { -not $_.Offscreen -and $_.Bounds -ne '' -and $_.Bounds -notmatch 'Empty' })
if ($visible.Count -gt 0) {
  Write-Output ("VOLUME VISIBLE ({0} element(s))" -f $visible.Count)
  exit 0
} else {
  Write-Output 'VOLUME ABSENT'
  exit 1
}
