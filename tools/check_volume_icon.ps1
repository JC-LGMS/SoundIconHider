# SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
# Vérifie via UI Automation la présence de l'icône Volume dans la barre des tâches.
# Sortie : "VOLUME VISIBLE" ou "VOLUME ABSENT", avec les éléments trouvés.
param(
  [switch]$Verbose,
  # Libellés accessibles connus (FR/EN/DE/ES/IT/PT/PL/RU/JA/KO), échappés
  # Unicode pour rester compatible Windows PowerShell 5.1 sans BOM.
  [string]$NamePattern = '^(Volume|Lautst\u00e4rke|Volumen|G\u0142o\u015bno\u015b\u0107|\u0413\u0440\u043e\u043c\u043a\u043e\u0441\u0442\u044c|\u97f3\u91cf|\ubcfc\ub968)\b'
)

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
$systemButtons = @($all | Where-Object {
  $_.Current.ClassName -eq 'SystemTray.OmniButtonCenter' -and
  $_.Current.AutomationId -eq 'SystemTrayIcon'
})
$hits = @()
foreach ($el in $all) {
  $name = $el.Current.Name
  $aid = $el.Current.AutomationId
if ($el.Current.ClassName -eq 'SystemTray.OmniButtonCenter' -and
    $el.Current.AutomationId -eq 'SystemTrayIcon' -and
    $name -match $NamePattern) {
    # Filtre limité au bouton système Windows (évite les applis tierces) ;
    # libellés localisés par défaut, surchargeables avec -NamePattern.
    $hits += [pscustomobject]@{
      Name = $name
      Type = $el.Current.ControlType.ProgrammaticName
      Class = $el.Current.ClassName
      AutomationId = $aid
      Offscreen = $el.Current.IsOffscreen
      Enabled = $el.Current.IsEnabled
      Bounds = $el.Current.BoundingRectangle.ToString()
    }
  }
}

if ($Verbose) {
  $hits | Format-Table -AutoSize -Wrap | Out-String -Width 200 | Write-Output
}

# Seuls les éléments réellement visibles et actifs (dans la barre, pas hors
# écran ni désactivés par le masquage) comptent : une icône masquée peut laisser
# un reste UIA de quelques pixels avec IsEnabled=false.
$visible = @($hits | Where-Object {
  -not $_.Offscreen -and $_.Enabled -and $_.Bounds -ne '' -and
  $_.Bounds -notmatch 'Empty'
})
if ($visible.Count -gt 0) {
  Write-Output ("VOLUME VISIBLE ({0} element(s))" -f $visible.Count)
  exit 0
} elseif ($hits.Count -eq 0 -and $systemButtons.Count -gt 0) {
  # Des icônes système existent mais aucune ne commence par "Volume" :
  # langue de Windows non prise en charge (le nom accessible est localisé).
  Write-Output 'LANGUE NON PRISE EN CHARGE (nom accessible Volume introuvable)'
  exit 3
} else {
  Write-Output 'VOLUME ABSENT'
  exit 1
}
