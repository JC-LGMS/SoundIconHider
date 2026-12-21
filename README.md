# SoundIconHider

**Français** | [English](README.en.md)

Masque l'icône **Volume** de la zone de notification (barre d'état système) de
Windows 11, sans désinstaller ni modifier les autres applications.

Windows 11 24H2+ ne propose plus de case native pour masquer les icônes
système (Volume / Réseau / Batterie) : Paramètres → Personnalisation → Barre
des tâches ne liste plus que Emoji et Menu Affichage, et l'ancienne valeur
`HideSCAVolume` n'a plus d'effet. Cet outil agit directement sur l'interface
XAML de la barre des tâches.

## Fonctionnalités

- Masquage et restauration immédiats de l'icône Volume de la zone de
  notification.
- Tout fonctionne en utilisateur normal, sans droits administrateur ; réglages
  par utilisateur dans `HKCU` et réversibilité complète (`off`).
- CLI (`on`, `off`, `status`), agent résident et démarrage automatique à
  l'ouverture de session.
- Interface graphique : interrupteurs Activer / Démarrer avec Windows, état
  détaillé, journaux Agent et Payload colorés (les erreurs et avertissements
  sont mis en évidence), thème clair/sombre `Auto` ou manuel (avec palette
  système en mode Contraste élevé) reprenant la couleur d'accentuation
  Windows, **langue française ou anglaise** (`Auto` suit Windows, choix
  manuel `FR`/`EN`), adaptation aux écrans de DPI différents, mémorisation de
  la position et de la taille de la fenêtre.
- Multilingue français / anglais sur toute l'application : interface, CLI,
  messages de l'agent et du payload ; les journaux déjà écrits conservent
  leur langue d'origine.

## Utilisation

```powershell
cd bin

.\SoundIconHiderGui.exe              # interface graphique
.\SoundIconHider.exe on              # masque l'icône + démarre l'agent + démarrage auto
.\SoundIconHider.exe off             # restaure l'icône + retire le démarrage auto
.\SoundIconHider.exe status          # état complet
.\SoundIconHider.exe on --log        # idem "on" en activant les journaux de diagnostic
.\SoundIconHider.exe autostart on    # active le démarrage de l'agent avec Windows
.\SoundIconHider.exe autostart off   # retire le démarrage avec Windows
.\SoundIconHider.exe log on          # active les journaux de diagnostic (à chaud)
.\SoundIconHider.exe log off         # désactive les journaux de diagnostic (à chaud)
.\SoundIconHider.exe theme auto      # thème de l'interface : suit Windows
.\SoundIconHider.exe theme light     # thème clair (alias : clair)
.\SoundIconHider.exe theme dark      # thème sombre (alias : sombre)
.\SoundIconHider.exe lang auto       # langue : suit Windows
.\SoundIconHider.exe lang fr         # français (alias : francais, french)
.\SoundIconHider.exe lang en         # anglais (alias : english, anglais)
.\SoundIconHider.exe version         # version (alias : --version, -v)
```

Toutes les options de l'interface graphique sont accessibles en ligne de
commande ; toute nouvelle fonctionnalité doit respecter cette parité
GUI/CLI :

| Option | Commande | Effet |
|---|---|---|
| Masquer / restaurer l'icône Volume | `on` / `off` | Active/désactive le masquage, l'agent et (pour `on`/`off`) le démarrage auto |
| Démarrer avec Windows | `autostart on\|off` | Ajoute/retire uniquement la valeur Run, sans couper l'agent en cours |
| Journaux de diagnostic | `log on\|off` (ou `on --log`) | Modifie `Log` à chaud, sans redémarrer explorer |
| Thème de l'interface | `theme auto\|light\|dark` | `auto` suit Windows ; alias `clair` et `sombre` ; appliqué à chaud si l'interface est ouverte |
| Langue de l'application | `lang auto\|fr\|en` | `auto` suit Windows ; alias `francais`/`french` et `anglais`/`english` ; appliqué à chaud (interface + nouveaux journaux) |
| Version | `version` (ou `--version`, `-v`) | Affiche `SoundIconHider 1.0.0` ; version aussi affichée dans la barre de titre, l'en-tête Journaux et `status` |
| État complet | `status` | Réglage, agent, explorer, payload, icône, démarrage auto, journaux, thème, langue, version |

- `on` écrit `HKCU\Software\SoundIconHider\Enabled=1`, installe la valeur
  `SoundIconHider` dans `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`
  (lance `SoundIconHiderAgent.exe` à l'ouverture de session) et injecte le
  payload dans `explorer.exe`. Il ne modifie pas le réglage des journaux,
  sauf avec `--log` qui l'active (`Log=1`).
- `off` remet `Enabled=0` : le payload restaure immédiatement l'icône, l'agent
  s'arrête et la clé Run est supprimée. Le payload reste chargé dans explorer
  jusqu'à sa prochaine fermeture, sans effet.
- L'interface graphique n'active pas les journaux à l'ouverture : elle
  conserve le réglage `Log` existant (utiliser `log on|off` pour le changer),
  et appelle `SoundIconHider.exe on --log` / `off` (une activation via
  l'interface active donc les journaux). L'interrupteur « Démarrer
  avec Windows » pilote uniquement la clé Run, sans couper l'agent en cours ;
  son choix est conservé après un `on`/`off`. Désactivé, l'icône reste masquée
  pour la session en cours mais ne sera plus masquée automatiquement à la
  prochaine ouverture de session tant que l'agent n'est pas relancé. Un
  changement fait en CLI (`autostart`, `theme`) est répercuté à chaud dans
  l'interface ouverte.

### Journaux de diagnostic

Activés par `on --log`, `log on`, ou par une activation via l'interface
graphique (modifiable à chaud sans redémarrer explorer) :

- `%LOCALAPPDATA%\SoundIconHider\agent.log`
- `%LOCALAPPDATA%\SoundIconHider\payload.log`
- `HKCU\Software\SoundIconHider` : `Enabled`, `Log`, `HookPid`, `HookEarly`,
  `AppliedPid`, `Kick`, `LastInjectStep`, `LastInjectError`, `GuiX`, `GuiY`,
  `GuiWidth`, `GuiHeight`, `GuiTheme`, `Lang`.

Les journaux sont limités à ~2 Mio (rotation de l'ancien fichier en `.old`) et
l'interface n'en lit que la fin (dernières 250 lignes).

## Fonctionnement

1. `SoundIconHiderAgent.exe` (agent résident, sans fenêtre) repère le
   processus `explorer.exe` qui possède `Shell_TrayWnd` et y injecte
   `SoundIconHiderPayload.dll` (`OpenProcess` + `CreateRemoteThread` +
   `LoadLibraryW`, même utilisateur).
2. Le payload installe un hook `MinHook` sur le constructeur
   `winrt::SystemTray::implementation::IconView::IconView(void)` de
   `SystemTray.dll` (adresse fixe dans la version ciblée). À chaque `Loaded`
   d'un `IconView` de la barre, il lit le glyphe du `TextBlock`
   (`InnerTextBlock`) : s'il s'agit d'un glyphe Volume (U+E74F, U+E992–E995,
   U+EA85, U+EBC5) et que le réglage est actif, il masque le contenu et
   recalcule la mise en page du panneau `ControlCenterButton` (WrapGrid ou
   StackPanel), pour que Réseau/Batterie se replacent sans trou.
3. `SystemTray.dll` se charge ~2 s après le lancement d'explorer. Si le
   payload est injecté après le chargement de `SystemTray.dll`, les icônes
   déjà créées échappent au hook : le payload le signale (`HookEarly=0`) et
   l'agent redémarre alors explorer une fois pour injecter à temps
   (`HookEarly=1`), uniquement si explorer vient d'être lancé (moins de
   2 minutes) ; sinon il journalise un avertissement et demande de relancer
   explorer manuellement pour ne pas fermer les fenêtres en cours. C'est le
   cas typique au démarrage de session : l'icône est masquée ~4–5 s après
   l'ouverture de session, avec un bref redémarrage d'explorer.
4. L'agent réinjecte automatiquement dans tout nouvel explorer (redémarrage
   manuel de la barre des tâches, etc.) et vérifie via `AppliedPid` que
   l'icône est réellement prise en charge.

Le masquage ne touche que l'icône de la zone de notification. Le curseur de
volume du panneau Centre de contrôle (flyout Quick Settings) et les icônes
d'applications tierces (par exemple EarTrumpet) ne sont pas modifiés.

## Compilation

```bat
build.cmd
```

Prérequis :

- Visual Studio Build Tools avec la charge de travail C++ x64 (détecté via
  `vswhere.exe`, repli sur Visual Studio 2019 Build Tools) ;
- Windows SDK 10.0.19041.0 avec les en-têtes C++/WinRT
  (`Include\10.0.19041.0\cppwinrt`) ;
- MinHook 1.3.3 vendorisé dans `third_party\minhook` (BSD 2-Clause,
  `third_party\minhook\LICENSE.txt`).

Sorties dans `bin\` : `SoundIconHider.exe` (CLI), `SoundIconHiderAgent.exe`
(agent, sous-système Windows), `SoundIconHiderGui.exe` (interface graphique) et
`SoundIconHiderPayload.dll`.

Fermer l'interface et l'agent avant de recompiler (leurs `.exe` en cours
d'exécution sont verrouillés par Windows). Si `SoundIconHiderPayload.dll` est
déjà chargé dans explorer, le script ne peut pas l'écraser : il enregistre le
nouveau fichier en `bin\SoundIconHiderPayload.dll.new` et affiche un
avertissement. Procédure :

```powershell
.\bin\SoundIconHider.exe off
Stop-Process -Name explorer -Force   # ou fermer la session
# attendre le redémarrage d'explorer, relancer build.cmd, puis :
.\bin\SoundIconHider.exe on
```

## Compatibilité

Constantes ciblées (vérifiées dans `src\payload\SoundIconHiderPayload.cpp`) :

| Élément | Valeur |
|---|---|
| `SystemTray.dll` | `C:\Windows\SystemApps\MicrosoftWindows.Client.Core_cw5n1h2txyewy\SystemTray.dll`, version 2610.23000.0 (Windows 11 26H2, build 26300.10253) |
| `TimeDateStamp` PE | `0x6ADBF8AA` |
| `SizeOfImage` | `0x204000` |
| RVA constructeur `IconView::IconView(void)` | `0x3AE28` |
| Prologue attendu | `48 89 5C 24 10 48 89 74 24 18 55 57 41 54` |

Si `SystemTray.dll` ne correspond pas exactement (mise à jour Windows,
autre build), le hook **refuse de s'installer** (aucun crash) et l'icône
n'est pas masquée. Pour mettre à jour :

1. Récupérer les symboles publics de `SystemTray.dll` depuis le serveur de
   symboles Microsoft (le PDB contient le symbole privé
   `winrt::SystemTray::implementation::IconView::IconView(void)` ; identifiant
   PDB/âge dans le répertoire de débogage PE, par ex. avec `dumpbin /headers`).
2. Résoudre l'adresse du symbole (DbgHelp `SymLoadModuleExW` +
   `SymEnumSymbolsW`), en déduire la RVA, puis récupérer le
   `TimeDateStamp`, `SizeOfImage` et les 14 octets du prologue via
   `dumpbin /headers` et `dumpbin /disasm /range:...`.
3. Mettre à jour `kExpectedTimeDateStamp`, `kExpectedSizeOfImage`,
   `kIconViewCtorRva` et `kExpectedPrologue` dans le payload, recompiler.

Limites connues :

- Outil par session/utilisateur (HKCU) ; à activer séparément pour chaque
  compte Windows.
- L'injection de DLL dans `explorer.exe` peut être signalée par un
  antivirus/EDR (comportement de type injecteur générique).
- Après une mise à jour Windows non prise en charge, l'agent peut redémarrer
  explorer jusqu'à deux fois avant d'abandonner (aucune boucle infinie).
- Le hook précoce est installé dans la notification de chargement de
  `SystemTray.dll` (sous loader lock) : les écritures registre/journal sont
  différées hors de ce verrou, mais l'installation MinHook elle-même garde un
  risque résiduel très rare de blocage au démarrage d'explorer.
- La vérification automatisée `tools\check_volume_icon.ps1` utilise UI
  Automation (nom accessible localisé du bouton système — FR/EN/DE/ES/IT/PT/
  PL/RU/JA/KO, surchargeable avec `-NamePattern` ; code 3 « langue non prise en
  charge » sinon).
- Non testé : Windows dont la langue système n'est ni le français ni
  l'anglais (`Auto` bascule alors sur l'anglais par défaut).
- Non validé : redémarrage complet de Windows et autre compte utilisateur.
- Smoke test CLI : `powershell -File tools\smoke_test.ps1` (sauvegarde et
  restaure `Log`, `GuiTheme`, `Lang` et la clé Run ; ne touche pas à
  `Enabled`) ; auto-tests du classement des journaux et de la lecture de queue :
  `build\test_log_classifier.exe` et `build\test_log_io.exe` ; exécutés aussi
  par GitHub Actions (`.github\workflows\build.yml`).

## Fichiers

```
build.cmd                              compilation (ressource icône incluse)
.github\workflows\build.yml            CI GitHub Actions (build + tests)
src\common\Lang.h                     langue partagée (Lang, Auto/FR/EN)
src\common\Version.h                  version partagée (1.0.0)
src\gui\LogClassifier.h               classement FR/EN des lignes de journal
src\gui\LogIo.h                       lecture de queue des journaux + fenêtre glissante
src\payload\SoundIconHiderPayload.cpp  DLL injectée (hook + masquage XAML)
src\injector\SoundIconHider.cpp        CLI + agent (même source, /DAGENT)
src\gui\SoundIconHiderGui.cpp          interface graphique GDI+ (thème, accent, langue, journaux)
src\SoundIconHider.rc                  ressource icône des .exe
src\SoundIconHider.ico                 icône multi-tailles (16 à 256 px)
assets\appicon.png                     source 1024 px de l'icône
tools\make_icon.py                     régénère appicon.png et le .ico (Pillow)
tools\check_volume_icon.ps1            contrôle UIA de la visibilité de l'icône
tools\smoke_test.ps1                   smoke test CLI (options et codes d'erreur)
tools\test_log_classifier.cpp          auto-test du classement des journaux
tools\test_log_io.cpp                  auto-test lecture de queue / fenêtre glissante
third_party\minhook\                   MinHook 1.3.3 (BSD 2-Clause)
LICENSE                                GPL-3.0
CHANGELOG.md                           historique des versions et erreurs/problèmes
README.md                              README français (ce fichier)
README.en.md                           README anglais
```

## Remerciements

Ce projet s'appuie sur des travaux et projets tiers :

- **m417z** pour le mod Windhawk **« Taskbar tray system icon tweaks »**
  (dépôt [ramensoftware/windhawk-mods](https://github.com/ramensoftware/windhawk-mods),
  GPL-3.0) : liste des glyphes Volume, logique de mise en page du panneau
  `ControlCenterButton` (WrapGrid/StackPanel) et principe d'accroche du
  constructeur `IconView::IconView(void)`.
- **Windhawk** ([ramensoftware/windhawk](https://github.com/ramensoftware/windhawk)),
  plateforme de modding Windows pour laquelle ce mod a été conçu et qui a
  servi de référence.
- **MinHook** de Tsuda Kageyu
  ([TsudaKageyu/minhook](https://github.com/TsudaKageyu/minhook),
  BSD 2-Clause) : bibliothèque d'accrochage de fonctions utilisée par le
  payload.
- **Pillow** (Python Imaging Library) pour la génération de l'icône
  (`tools\make_icon.py`).

## Licence

Copyright © 2026 Jean-Cyril Poiraud <jclgms@gmail.com>.

GPL-3.0-or-later (`LICENSE`). La logique de détection des glyphes, de mise en
page du panneau `ControlCenterButton` et d'accroche du constructeur `IconView`
est adaptée du mod Windhawk
« Taskbar tray system icon tweaks » de m417z
(https://github.com/ramensoftware/windhawk-mods, GPL-3.0).
MinHook est distribué sous BSD 2-Clause (`third_party\minhook\LICENSE.txt`).
