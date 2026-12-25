# TraySlim

**Français** | [English](README.en.md)

**En bref :**

- **Masquer / restaurer** les icônes système **Volume**, **Réseau** et **Batterie** de la zone de notification.
- **Réduire la largeur** des boutons de la barre des tâches quand elle est pleine.
- **Réordonner les fenêtres** dans la barre des tâches par glisser-déposer des miniatures (Windows 11 24H2+, miniatures adjacentes uniquement).
- **Interface graphique et CLI** en français / anglais : thème clair/sombre, démarrage avec Windows, redémarrage de l'explorateur, journaux, installation / désinstallation, vérification opt-in des mises à jour.

Masque les icônes système **Volume**, **Réseau** et **Batterie** (au choix) de
la zone de notification (barre d'état système) de Windows 11, sans désinstaller
ni modifier les autres applications.

Windows 11 24H2+ ne propose plus de case native pour masquer les icônes
système (Volume / Réseau / Batterie) : Paramètres → Personnalisation → Barre
des tâches ne liste plus que Emoji et Menu Affichage, et l'ancienne valeur
`HideSCAVolume` n'a plus d'effet. Cet outil agit directement sur l'interface
XAML de la barre des tâches.

## Téléchargement

Les versions publiées sont disponibles dans les
[releases GitHub](https://github.com/JC-LGMS/TraySlim/releases) (archive
`TraySlim-vX.Y.Z.zip` avec les exécutables, la DLL payload, la licence et la
documentation). Un push sur `main` touchant `src/`, `build.cmd`, `tools/` ou
`.github/workflows/` déclenche le workflow GitHub Actions qui compile et teste ;
s'il touche `src/` ou `build.cmd`, il publie en plus automatiquement la release
patch suivante taguée `vX.Y.Z`.

## Fonctionnalités

- Masquage et restauration immédiats des icônes système choisies (Volume,
  Réseau, Batterie ; Volume par défaut) ; les icônes non choisies ne sont pas
  touchées, même si Windows les masque déjà.
- Tout fonctionne en utilisateur normal, sans droits administrateur ; réglages
  par utilisateur dans `HKCU` et réversibilité complète (`off`).
- CLI (`on`, `off`, `status`, `icons`, `autostart`, `compact`, `reorder`,
  `restart-explorer`, `log`, `theme`, `lang`, `about`, `update-check`,
  `install`/`uninstall`, `version`), agent résident et démarrage automatique à
  l'ouverture de session.
- Interface graphique réorganisée en cartes espacées : **Masquage** (boutons
  Volume / Réseau / Batterie avec pictogrammes, qui activent ou désactivent le
  masquage, + réglages « Réduire la largeur dans la barre des tâches » et
  « Déplacer l'ordre des fenêtres dans la barre des tâches » avec explications),
  **Démarrage** (démarrage avec Windows, bouton « Redémarrer Explorer » avec
  confirmation en cas de problème d'injection ou d'icône non masquée),
  **Apparence** (thème + langue),
  **État** et **Journaux** ; interrupteurs, fenêtre 600 DIP de large,
  notification d'échec toujours active (sans option), état détaillé, journaux
  Agent et Payload colorés (les erreurs et
  avertissements sont mis en évidence), **noms de fichiers de journaux
  cliquables** (ouvre l'explorateur sur le fichier) et **poubelle avec
  confirmation** pour vider les journaux, panneau **« À propos »**, bouton
  **Installer / Désinstaller** dans `%LOCALAPPDATA%\Programs\TraySlim`
  avec un **« ? » d'aide** (infobulle expliquant l'installation), numéro de
  version centré en pied de fenêtre, thème clair/sombre `Auto` ou manuel (avec
  palette système en mode Contraste élevé) reprenant la couleur d'accentuation
  Windows, **langue française ou anglaise** (`Auto` suit Windows, choix manuel
  `FR`/`EN`), adaptation aux écrans de DPI différents, mémorisation de la
  position et de la taille de la fenêtre.
- **Barre des tâches adaptative** (`compact on|off`, `TaskbarCompact`) :
  lorsque la barre est pleine, les boutons des applications en cours (avec
  libellé) se réduisent progressivement pour partager l'espace entre Démarrer
  et la zone de notification ; sous 48 DIP le libellé est masqué et le bouton
  continue de se réduire jusqu'à 32 DIP (icône seule) avant que Windows ne
  bascule les applications en trop dans le menu « ... ». Les boutons épinglés
  et Démarrer gardent leur taille Windows. Appliqué à chaud sans redémarrer
  explorer, actif quand le masquage est activé (`on`), restauré par `off`.
- **Réordonnancement des miniatures de la barre des tâches** (`reorder on|off`,
  `ThumbnailReorder`, réglage « Déplacer l'ordre des fenêtres dans la barre des
  tâches ») : glisser-déposer d'une miniature sur une miniature
  **adjacente** pour inverser leurs deux applications dans le groupe de la
  barre des tâches (voie XAML, **Windows 11 24H2+ uniquement**). Appliqué à
  chaud sans redémarrer explorer et indépendant du masquage ; l'ordre choisi
  n'est pas conservé au redémarrage d'explorer ni de Windows. Si la version de
  Windows n'est pas prise en charge (24H2+ requis) ou si les signatures des
  hooks sont introuvables, `status` et l'interface l'indiquent explicitement
  (interrupteur grisé) et `reorder on` refuse le réglage (code 2).
- Détection automatique de `SystemTray.dll` et `Taskbar.View.dll` par
  signature (plus de RVA ni de `TimeDateStamp` figés) et notification système
  en cas d'échec du masquage (toujours active, sans option).
- Multilingue français / anglais sur toute l'application : interface, CLI,
  messages de l'agent et du payload ; les journaux déjà écrits conservent
  leur langue d'origine.
- **Vérification opt-in des mises à jour** : bouton « Vérifier les mises à
  jour » dans le panneau À propos ou commande `update-check` (API GitHub
  Releases via WinHTTP, délais et limite de taille ; aucun appel automatique,
  aucun téléchargement ni exécution) ; si une version plus récente est trouvée,
  la CLI et le panneau À propos affichent un lien cliquable vers la release.
- **Panneau À propos harmonisé** avec KeyBacklight Sync et WindowShadowTuner
  (même contenu et mêmes boutons, fenêtre 480 × 470, bouton **Fermer**
  accentué, bouton de vérification grisé pendant la vérification), utilisable
  au clavier : Tab/Maj+Tab entre les liens et boutons, Entrée/Espace pour
  activer, Échap pour fermer, anneau de focus visible (focus initial sur
  **Fermer**).

## Utilisation

```powershell
cd bin

.\TraySlimGui.exe              # interface graphique
.\TraySlim.exe on              # masque les icônes choisies + démarre l'agent + démarrage auto
.\TraySlim.exe off             # restaure les icônes + retire le démarrage auto
.\TraySlim.exe status          # état complet
.\TraySlim.exe on --log        # idem "on" en activant les journaux de diagnostic
.\TraySlim.exe icons           # affiche les icônes choisies
.\TraySlim.exe icons volume    # Volume seul (défaut)
.\TraySlim.exe icons volume,network,battery   # combinaison (ou all / none)
.\TraySlim.exe autostart on    # active le démarrage de l'agent avec Windows
.\TraySlim.exe autostart off   # retire le démarrage avec Windows
.\TraySlim.exe log on          # active les journaux de diagnostic (à chaud)
.\TraySlim.exe log off         # désactive les journaux de diagnostic (à chaud)
.\TraySlim.exe log path        # dossier des journaux
.\TraySlim.exe log open        # ouvre le dossier des journaux dans l'explorateur
.\TraySlim.exe log clear --yes # vide agent.log / payload.log et leurs .old
.\TraySlim.exe compact on      # réduit les boutons des applications jusqu'aux icônes quand la barre est pleine
.\TraySlim.exe compact off     # boutons Windows par défaut
.\TraySlim.exe reorder on      # réordonne les miniatures par glisser-déposer (Windows 11 24H2+, adjacentes)
.\TraySlim.exe reorder off     # ordre des miniatures par défaut
.\TraySlim.exe restart-explorer # redémarre l'explorateur Windows (barre des tâches) en cas de problème d'injection
.\TraySlim.exe theme auto      # thème de l'interface : suit Windows
.\TraySlim.exe theme light     # thème clair (alias : clair)
.\TraySlim.exe theme dark      # thème sombre (alias : sombre)
.\TraySlim.exe lang auto       # langue : suit Windows
.\TraySlim.exe lang fr         # français (alias : francais, french)
.\TraySlim.exe lang en         # anglais (alias : english, anglais)
.\TraySlim.exe about           # informations, licence, dépôt, remerciements
.\TraySlim.exe update-check    # vérifie si une nouvelle version est publiée (opt-in, réseau)
.\TraySlim.exe install         # copie dans %LOCALAPPDATA%\Programs\TraySlim + clé Run
.\TraySlim.exe uninstall       # désactive, retire la clé Run et supprime les fichiers installés (différé si utilisés)
.\TraySlim.exe version         # version (alias : --version, -v)
```

Toutes les options de l'interface graphique sont accessibles en ligne de
commande ; toute nouvelle fonctionnalité doit respecter cette parité
GUI/CLI :

| Option | Commande | Effet |
|---|---|---|
| Masquer / restaurer les icônes | `on` / `off` | Active/désactive le masquage, l'agent et (pour `on`/`off` sauf `--keep-autostart`) le démarrage auto |
| Redémarrer l'explorateur | `restart-explorer` | Redémarre `explorer.exe` (barre des tâches, fenêtres de l'explorateur fermées puis rouvertes) et relance l'agent si `Enabled=1` ; bouton équivalent avec confirmation dans la carte Démarrage |
| Icônes système à masquer | `icons [all\|none\|volume,network,battery]` | Écrit `HideIcons` (bits 1=Volume, 2=Réseau, 4=Batterie ; défaut 1) ; appliqué à chaud |
| Démarrer avec Windows | `autostart on\|off` | Ajoute/retire uniquement la valeur Run, sans couper l'agent en cours |
| Journaux de diagnostic | `log on\|off` (ou `on --log`) | Modifie `Log` à chaud, sans redémarrer explorer |
| Dossier / vidage des journaux | `log path\|open\|clear [--yes]` | Affiche le dossier, l'ouvre, ou supprime `agent.log`, `payload.log` et les `.old` (confirmation `--yes` obligatoire) |
| Barre des tâches adaptative | `compact on\|off` | Écrit `TaskbarCompact` (défaut 0) : répartit l'espace entre Démarrer et la zone de notification en réduisant les boutons des applications en cours de 180 à 32 DIP, libellé masqué sous 48 DIP ; appliqué à chaud, actif quand le masquage est activé (`on`) |
| Réordonnancement des miniatures | `reorder on\|off` | Écrit `ThumbnailReorder` (défaut 0) : glisser-déposer entre miniatures **adjacentes** (Windows 11 24H2+ uniquement) ; appliqué à chaud, ordre non conservé au redémarrage d'explorer ; si la version de Windows ou les signatures ne conviennent pas, `status`/l'interface l'indiquent et `reorder on` renvoie le code 2 |
| Thème de l'interface | `theme auto\|light\|dark` | `auto` suit Windows ; alias `clair` et `sombre` ; appliqué à chaud si l'interface est ouverte |
| Langue de l'application | `lang auto\|fr\|en` | `auto` suit Windows ; alias `francais`/`french` et `anglais`/`english` ; appliqué à chaud (interface + nouveaux journaux) |
| À propos | `about` | Nom, version, licence GPL-3.0-or-later, dépôt GitHub, remerciements, bouton « Vérifier les mises à jour » et lien cliquable vers la release le cas échéant (même panneau dans l'interface) |
| Mises à jour | `update-check` | Interroge la dernière release GitHub (WinHTTP, opt-in, aucun appel/téléchargement automatique) ; code 0 si à jour ou version plus récente trouvée, 1 en cas d'erreur réseau/HTTP |
| Installer / désinstaller | `install` / `uninstall` | Copie les 4 binaires dans `%LOCALAPPDATA%\Programs\TraySlim`, crée un raccourci dans le menu Démarrer et pointe la clé Run dessus ; `uninstall` remet `Enabled=0`, retire la clé Run et le raccourci, et supprime les fichiers installés (ceux encore utilisés sont supprimés à la fermeture de TraySlim ; journaux conservés) |
| Version | `version` (ou `--version`, `-v`) | Affiche `TraySlim X.Y.Z` (version injectée au build depuis le tag Git) ; version aussi affichée en pied de fenêtre (centrée) et dans `status` |
| État complet | `status` | Réglage, agent, explorer, payload, icônes masquées, démarrage auto, journaux, barre des tâches, miniatures, thème, langue, version |

- `on` écrit `HKCU\Software\TraySlim\Enabled=1`, installe la valeur
  `TraySlim` dans `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`
  (lance `TraySlimAgent.exe` à l'ouverture de session) et injecte le
  payload dans `explorer.exe`. Il ne modifie pas le réglage des journaux,
  sauf avec `--log` qui l'active (`Log=1`), ni le choix des icônes.
  `on --keep-autostart` ne modifie pas la clé Run (utilisé par l'interface
  graphique) ; en cas d'échec de lancement de l'agent, la clé Run précédente
  est restaurée à l'identique.
- `off` remet `Enabled=0` : le payload restaure immédiatement les icônes qu'il
  a masquées et les boutons de la barre des tâches (libellés et largeurs
  d'origine), l'agent s'arrête et la clé Run est supprimée. Le payload reste
  chargé dans explorer jusqu'à sa prochaine fermeture, sans effet.
  `off --keep-autostart` conserve la clé Run.
- `restart-explorer` (bouton « Redémarrer Explorer » avec confirmation dans
  l'interface) tue le processus de la barre des tâches, relance
  `explorer.exe`, puis relance l'agent si `Enabled=1` afin qu'il réinjecte le
  payload ; utile après un échec d'injection ou une icône non masquée. Les
  fenêtres de l'explorateur et la barre des tâches sont fermées puis
  rouvertes ; les autres applications ne sont pas fermées.
- `compact on` active la répartition adaptative des boutons d'applications en
  cours entre le bouton Démarrer et la zone de notification : largeur calculée
  à partir de l'espace libre, bornée entre 32 DIP (icône seule) et 180 DIP ;
  sous 48 DIP, le libellé est masqué et le bouton continue de se réduire
  jusqu'à 32 DIP avant que Windows n'affiche le menu « ... » pour les
  applications en trop. Les boutons épinglés et Démarrer ne sont pas modifiés.
  Le changement s'applique à chaud (réévaluation environ toutes les 400 ms et
  à chaque mise à jour des boutons) ; `compact off` restaure les libellés et
  largeurs d'origine. Le réglage n'agit que lorsque le masquage est activé
  (`on`).
- `reorder on` autorise le réordonnancement des miniatures de la barre des
  tâches par glisser-déposer dans la liste XAML (Windows 11 24H2+ uniquement).
  Si la version de Windows est antérieure ou si les signatures des hooks sont
  introuvables dans `Taskbar.dll`/`Taskbar.View.dll`, la commande refuse le
  réglage (code 2, message explicite) et `status` ainsi que l'interface
  affichent « non pris en charge » (valeur `ThumbnailReorderSupport=2` écrite
  par le payload, interrupteur grisé et sous-titre explicatif). Sinon, seul le
  dépôt sur une miniature adjacente est
  pris en compte : la miniature glissée et sa voisine échangent leur place
  dans le groupe de tâches et les boutons de la barre des tâches sont
  réordonnés en conséquence. Le changement est lu à chaud par le payload sans
  redémarrer explorer ; l'ordre n'est pas mémorisé et revient à l'ordre
  Windows après un redémarrage d'explorer. `reorder off` rétablit le
  comportement d'origine du glisser-déposer.
- `install` copie `TraySlim.exe`, `TraySlimAgent.exe`,
  `TraySlimGui.exe` et `TraySlimPayload.dll` dans
  `%LOCALAPPDATA%\Programs\TraySlim` (aucune élévation), crée le
  raccourci `%APPDATA%\Microsoft\Windows\Start Menu\Programs\TraySlim.lnk`
  vers l'interface installée et fait pointer la clé Run vers l'agent installé,
  sans lancer ni fermer l'application en cours ; `uninstall` désactive le
  masquage, retire le démarrage auto et le raccourci. Si un fichier installé
  est en cours d'utilisation (interface ou agent encore ouverts), une boucle
  détachée planifie sa suppression dès la fermeture de TraySlim ; l'interface
  installée se ferme d'elle-même après confirmation pour permettre la
  suppression. Les réglages du registre et les journaux sont conservés.
- L'interface graphique n'active pas les journaux à l'ouverture : elle
  conserve le réglage `Log` existant (utiliser `log on|off` pour le changer).
  Les boutons d'icônes pilotent le masquage : sélectionner au moins une icône
  appelle `TraySlim.exe on --log --keep-autostart` (active donc les journaux),
  désélectionner la dernière appelle `off --keep-autostart` ; quand le
  masquage est désactivé, aucun bouton n'apparaît sélectionné et un clic sur
  une icône l'active. La notification d'échec est toujours active (aucune
  option). L'interrupteur « Démarrer avec Windows » pilote uniquement la clé
  Run, sans couper l'agent en cours ; son choix est conservé après un
  `on`/`off` car l'interface utilise `--keep-autostart`.
  Désactivé, l'icône reste masquée
  pour la session en cours mais ne sera plus masquée automatiquement à la
  prochaine ouverture de session tant que l'agent n'est pas relancé. Un
  changement fait en CLI (`autostart`, `icons`, `compact`, `reorder`,
  `theme`, `lang`) est répercuté à chaud dans l'interface ouverte.

### Journaux de diagnostic

Activés par `on --log`, `log on`, ou par la sélection d'une icône dans
l'interface graphique (modifiable à chaud sans redémarrer explorer) :

- `%LOCALAPPDATA%\TraySlim\agent.log`
- `%LOCALAPPDATA%\TraySlim\payload.log`
- `HKCU\Software\TraySlim` : `Enabled`, `HideIcons`,
  `TaskbarCompact`, `ThumbnailReorder`, `ThumbnailReorderSupport`, `Log`,
  `HookPid`, `HookEarly`, `HookUnsupported`, `AppliedPid`, `Kick`,
  `LastInjectStep`, `LastInjectError`, `GuiX`, `GuiY`, `GuiWidth`, `GuiHeight`,
  `GuiTheme`, `Lang`.

Les journaux sont limités à ~2 Mio (rotation de l'ancien fichier en `.old`) et
l'interface n'en lit que la fin (dernières 250 lignes). Dans l'interface, les
titres soulignés `Agent (agent.log)` et `Payload (payload.log)` sont cliquables
(ouvre l'explorateur en sélectionnant le fichier) ; la corbeille en haut de la
carte Journaux vide les journaux applicatifs après confirmation (mêmes fichiers
que `log clear --yes`).

## Fonctionnement

1. `TraySlimAgent.exe` (agent résident, sans fenêtre) repère le
   processus `explorer.exe` qui possède `Shell_TrayWnd` et y injecte
   `TraySlimPayload.dll` (`OpenProcess` + `CreateRemoteThread` +
   `LoadLibraryW`, même utilisateur).
2. Le payload détecte automatiquement le constructeur
   `winrt::SystemTray::implementation::IconView::IconView(void)` dans
   `SystemTray.dll` en recherchant sa signature de 30 octets dans les sections
   exécutables (aucune adresse ni date de compilation figée). Il installe un
   hook `MinHook` dessus. À chaque `Loaded` d'un `IconView` de la barre, il
   identifie le type d'icône : `SystemTray.BatteryIconContent` pour la
   Batterie, sinon le glyphe du `TextBlock` (`InnerTextBlock`) pour Volume,
   Réseau ou Batterie (listes de glyphes du mod Windhawk). Si l'icône est
   choisie et que le réglage est actif, il masque son contenu (`Collapsed`,
   `IsEnabled=false`) et recalcule la mise en page du panneau
   `ControlCenterButton` (WrapGrid ou StackPanel). Le payload mémorise pour
   chaque icône s'il l'a masquée lui-même (`hiddenByUs`) afin de ne restaurer
   que celles qu'il a modifiées et de ne pas afficher une icône déjà masquée
   par Windows.
3. `SystemTray.dll` se charge ~2 s après le lancement d'explorer. Si le
   payload est injecté après le chargement de `SystemTray.dll`, les icônes
   déjà créées échappent au hook : le payload le signale (`HookEarly=0`) et
   l'agent redémarre alors explorer jusqu'à deux fois pour injecter à temps
   (`HookEarly=1`), uniquement si explorer vient d'être lancé (moins de
   2 minutes) ; sinon il journalise un avertissement, affiche une notification
   d'échec et demande de relancer explorer manuellement pour ne
   pas fermer les fenêtres en cours. C'est le cas typique au démarrage de
   session : les icônes sont masquées ~4–5 s après l'ouverture de session, avec
   un bref redémarrage d'explorer. Si la signature de `SystemTray.dll` est
   absente ou ambiguë, ou si `MH_CreateHook` échoue, le payload écrit
   `HookUnsupported=pid` : l'agent abandonne avec une seule notification, sans
   redémarrer explorer.
4. L'agent réinjecte automatiquement dans tout nouvel explorer (redémarrage
   manuel de la barre des tâches, etc.) et vérifie via `AppliedPid` que le
   réglage est réellement pris en charge ; après deux redémarrages sans effet
   ou un redémarrage refusé (explorer trop ancien), il abandonne et émet la
   notification d'échec (bulle système `Shell_NotifyIcon`, sans élévation).
   Après un `off` suivi d'un `on` rapide, il redemande au payload déjà chargé
   de republier son état (`Kick`) au lieu de conclure à un échec.

Le masquage ne touche que les icônes système sélectionnées de la zone de
notification. Le curseur de volume du panneau Centre de contrôle (flyout Quick
Settings) et les icônes d'applications tierces (par exemple EarTrumpet) ne sont
pas modifiés. En mode barre des tâches adaptative, seuls les boutons des
applications en cours (libellés visibles) se réduisent progressivement jusqu'à
l'icône ; les épinglés et Démarrer gardent leur taille Windows.

Pour `TaskbarCompact=1` (avec `Enabled=1`), le payload accroche aussi dans
`Taskbar.View.dll` `ITaskbarButton::get_MinScalableWidth` et
`TaskListButton::UpdateVisualStates`. À chaque évaluation (changement de
mise en page, ouverture/fermeture de fenêtre, toutes les ~400 ms), le payload
parcourt les enfants actifs du `TaskbarFrameRepeater`, identifie les boutons
d'applications en cours portant un libellé, calcule l'espace disponible entre
le bouton Démarrer et l'extension droite (zone de notification) et répartit
cet espace entre eux : largeur bornée `[32, 180]` DIP, `LabelControl` masqué
sous 48 DIP. La largeur et la visibilité d'origine sont mémorisées par bouton
juste avant la première modification de TraySlim puis restaurées à la
désactivation de l'option ou à `off` ; un bouton que TraySlim n'a pas modifié
n'est pas touché (un bouton épinglé qui devient « en cours » garde ainsi sa
taille Windows actuelle).

Pour `ThumbnailReorder=1` (Windows 11 24H2+ uniquement), le payload accroche
la création des miniatures (`TaskItemThumbnail`), la récupération de leur
liste (`TaskGroup::Thumbnails`) et le glisser-déposer dans `Taskbar.View.dll`
(`HoverFlyoutModel::TargetItemKey`, `TaskItemThumbnailList::OnPointerMoved`,
`FlyoutFrame::UpdateFlyoutPosition`), ainsi que le réordonnancement des boutons
et le filtre des tâches dans `Taskbar.dll` (`CTaskListWnd`, `TaskItemFilter`,
`CTaskBtnGroup`) et `comctl32!DPA_GetPtr`. Au dépôt d'une miniature sur l'une
de ses deux voisines (états XAML `Pressed`/`RequestingAttentionPressed` et
survol), il échange les tâches correspondantes dans le groupe puis réinsère
les boutons décalés dans la barre des tâches ; l'ordre des miniatures et des
boutons est ainsi cohérent pendant la session.

## Compilation

```bat
build.cmd
```

Prérequis :

- Visual Studio Build Tools avec la charge de travail C++ x64 (détecté via
  `vswhere.exe`, repli sur Visual Studio 2019 Build Tools) ; dernière norme
  C++ supportée par le compilateur (`/std:c++23` ou `/std:c++23preview` sur un
  Visual Studio récent, repli `/std:c++20` ; payload maintenu en `/std:c++17`
  pour les en-têtes C++/WinRT du SDK) ;
- Windows SDK 10.0.19041.0 avec les en-têtes C++/WinRT
  (`Include\10.0.19041.0\cppwinrt`) ;
- MinHook 1.3.3 vendorisé dans `third_party\minhook` (BSD 2-Clause,
  `third_party\minhook\LICENSE.txt`).

Sorties dans `bin\` : `TraySlim.exe` (CLI), `TraySlimAgent.exe`
(agent, sous-système Windows), `TraySlimGui.exe` (interface graphique) et
`TraySlimPayload.dll`.

Fermer l'interface et l'agent avant de recompiler (leurs `.exe` en cours
d'exécution sont verrouillés par Windows). Si `TraySlimPayload.dll` est
déjà chargé dans explorer, le script ne peut pas l'écraser : il enregistre le
nouveau fichier en `bin\TraySlimPayload.dll.new` et affiche un
avertissement. Procédure :

```powershell
.\bin\TraySlim.exe off
Stop-Process -Name explorer -Force   # ou fermer la session
# attendre le redémarrage d'explorer, relancer build.cmd, puis :
.\bin\TraySlim.exe on
```

Version : les tags Git `vX.Y.Z` sont l'unique source de vérité. `tools\version.ps1`
génère `build\Version.generated.h` (`APP_VERSION` en CI ; sinon dernier tag
avec suffixe `-dev`/`-dirty` si HEAD n'est pas exactement sur un tag). Aucun
fichier de version n'est commité. CI (`.github/workflows/release.yml`) : push
sur `main` touchant `src/**`, `build.cmd`, `tools/**` ou `.github/workflows/**`
(et lancement manuel) → build, tests unitaires et smoke test ; si le push
touche `src/**` ou `build.cmd`, tag patch suivant `vX.Y.Z` et release (binaires,
payload, README et CHANGELOG FR/EN, `LICENSE`, `SHA256SUMS.txt`, zip portable)
une fois la version du binaire vérifiée égale au tag ; les pull requests
exécutent build et tests sans release. Actions épinglées SHA et Dependabot mis
à jour chaque semaine.

## Compatibilité

`SystemTray.dll` ciblée (vérifiée dans `src\payload\TraySlimPayload.cpp`) :

| Élément | Valeur |
|---|---|
| Module | `C:\Windows\SystemApps\MicrosoftWindows.Client.Core_cw5n1h2txyewy\SystemTray.dll`, version 2610.23000.0 (Windows 11 26H2, build 26300.10253) |
| Détection | signature de 30 octets du constructeur `IconView::IconView(void)` recherchée dans les sections exécutables ; doit être **unique** |
| Signature | `48 89 5C 24 10 48 89 74 24 18 55 57 41 54 41 56 41 57 48 8D 6C 24 C9 48 81 EC 90 00 00 00` |
| RVA observée sur ce build | `0x3AE28` (journalisée à l'installation du hook, non codée en dur) |

Si `SystemTray.dll` ne contient pas exactement une occurrence de la signature
(mise à jour Windows, autre build), le hook **refuse de s'installer** (aucun
crash), journalise le nombre d'occurrences, le `TimeDateStamp` et la taille du
module, écrit `HookUnsupported=pid` et les icônes ne sont pas masquées ; l'agent
abandonne alors avec une notification, sans redémarrer explorer. Pour mettre à
jour :

1. Récupérer les symboles publics de `SystemTray.dll` depuis le serveur de
   symboles Microsoft (le PDB contient le symbole privé
   `winrt::SystemTray::implementation::IconView::IconView(void)` ; identifiant
   PDB/âge dans le répertoire de débogage PE, par ex. avec `dumpbin /headers`).
2. Résoudre l'adresse du symbole (DbgHelp `SymLoadModuleExW` +
   `SymEnumSymbolsW`), en déduire la RVA, puis extraire les premiers octets du
   constructeur (prologue + cadre de pile) avec
   `dumpbin /disasm /range:...`.
3. Mettre à jour `kCtorSignature` dans le payload (en vérifiant qu'elle reste
   unique dans `.text`), recompiler.

`Taskbar.View.dll` ciblée (mode barre des tâches adaptative) :

| Élément | Valeur |
|---|---|
| Module | `C:\Windows\SystemApps\MicrosoftWindows.Client.Core_cw5n1h2txyewy\Taskbar.View.dll`, version 2610.27000.0 (Windows 11 26H2, build 26300.10253) |
| Hook 1 | `ITaskbarButton::get_MinScalableWidth` (TaskListButton), signature 32 octets `48 89 5C 24 10 57 48 83 EC 20 48 8B FA 48 8B D9 48 8D 81 CC 03 00 00 B9 EC 03 00 00 48 85 DB 48`, RVA observée `0x121900`, doit être **unique** |
| Hook 2 | `TaskListButton::UpdateVisualStates`, signature 32 octets `48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 54 41 55 41 56 41 57 48 8D 68 A1 48 81 EC 00`, RVA observée `0x41B10`, doit être **unique** |
| Effet | Répartition adaptative de l'espace entre Démarrer et la zone de notification : largeur des boutons d'applications en cours bornée entre 32 DIP (icône seule) et 180 DIP, `LabelControl` masqué sous 48 DIP ; état d'origine restauré par bouton |

Si l'une des signatures de `Taskbar.View.dll` est absente ou ambiguë, le payload
le journalise (timestamp et taille du module), n'installe pas le hook compact
concerné et les boutons de la barre des tâches restent inchangés ; le masquage
des icônes système continue de fonctionner. Pour mettre à jour : mêmes étapes
que ci-dessus avec les symboles
`winrt::impl::produce<winrt::Taskbar::implementation::TaskListButton,winrt::Taskbar::ITaskbarButton>::get_MinScalableWidth`
et `winrt::Taskbar::implementation::TaskListButton::UpdateVisualStates`, puis
mettre à jour `kMinScalableWidthSignature` et `kUpdateVisualStatesSignature`.

Réordonnancement des miniatures (Windows 11 24H2+ uniquement) :

| Élément | Valeur |
|---|---|
| Modules | `Taskbar.dll` 10.0.10011.16384 (constructeur `TaskItemThumbnail` à 7 paramètres, `TaskGroup::Thumbnails`, `TaskItemFilter::IsTaskAllowed`, `CTaskListWnd::HandleExtendedUIClick`/`TaskInclusionChanged`, `CTaskListWnd::_GetTBGroupFromGroup`, `CTaskBtnGroup::GetGroupType`/`IndexOfTaskItem`, `CTaskGroup::GetNumItems`, vecteur de miniatures `Size`/`GetAt`) ; `comctl32.dll` (`DPA_GetPtr`, `DPA_DeletePtr`, `DPA_InsertPtr`) ; `Taskbar.View.dll` 2610.27000.0 (`HoverFlyoutModel::TargetItemKey`, `TaskItemThumbnailList::OnPointerMoved`, `FlyoutFrame::UpdateFlyoutPosition`) |
| Détection | signatures d'octets uniques dans les sections exécutables (aucune RVA ni date figées) ; vtable `ITaskListUI` retrouvée en cherchant le pointeur de `CTaskListWnd::TaskInclusionChanged` au slot 14 |
| Accès WinUI 2 | appels COM bruts sur `IItemsRepeater` et `IItemsSourceView` (IID et slots vtable, sans projection C++/WinRT WinUI 2) |
| Effet | glisser-déposer entre miniatures **adjacentes** uniquement : échange des deux tâches dans le groupe et réinsertion des boutons dans la barre des tâches ; ordre non conservé au redémarrage d'explorer |

Limites connues :

- Outil par session/utilisateur (HKCU) ; à activer séparément pour chaque
  compte Windows.
- L'injection de DLL dans `explorer.exe` peut être signalée par un
  antivirus/EDR (comportement de type injecteur générique).
- Une signature de hook absente ou ambiguë n'entraîne aucun redémarrage
  d'explorer (`HookUnsupported=pid`, notification unique) ; seuls les échecs
  d'injection ou de hook tardif peuvent encore redémarrer explorer jusqu'à deux
  fois s'il vient d'être lancé (aucune boucle infinie).
- Le hook précoce est installé dans la notification de chargement de
  `SystemTray.dll` (sous loader lock) : les écritures registre/journal sont
  différées hors de ce verrou, mais l'installation MinHook elle-même garde un
  risque résiduel très rare de blocage au démarrage d'explorer.
- La détection automatique repose sur la signature exacte du constructeur
  d'une version donnée de `SystemTray.dll` : une mise à jour Windows change
  généralement le binaire et nécessite la mise à jour de `kCtorSignature`.
- Le mode barre des tâches adaptative cible `Taskbar.View.dll` 2610.27000.0 par
  deux signatures (même limite de version) ; les bornes sont fixes
  (32 à 180 DIP, libellé masqué sous 48 DIP) et le réglage n'agit que lorsque
  le masquage est activé (`on`). Quand toutes les applications en cours sont à
  32 DIP, le menu « ... » de Windows reste utilisé pour celles qui ne tiennent
  plus. Les barres des tâches verticales et secondaires (multi-écrans) n'ont
  pas été testées.
- Le réordonnancement des miniatures cible la voie XAML de Windows 11 24H2+
  uniquement (pas de voie Win10 ni `TaskListThumbnailWnd`) : seules les
  miniatures **adjacentes** peuvent être échangées et l'ordre n'est pas
  conservé au redémarrage d'explorer ou de Windows. Une version de Windows
  antérieure à 24H2 ou une signature absente/ambiguë dans
  `Taskbar.dll`/`Taskbar.View.dll` n'empêche pas le masquage des icônes ; le
  réordonnancement est alors signalé comme non pris en charge (`status`,
  interface avec interrupteur grisé, `ThumbnailReorderSupport=2` et journal).
  La barre secondaire (multi-écrans) n'a pas été testée.
- L'identification Réseau/Batterie repose sur les glyphes Segoe Fluent listés
  par le mod Windhawk ; un glyphe inconnu d'une icône déjà masquée par le
  payload reste masqué tant que `Enabled=1` et est restauré à `off`.
- La notification d'échec utilise une bulle système (`Shell_NotifyIcon`) :
  son affichage dépend des réglages Windows (notifications, mode Ne pas
  déranger) ; le chemin d'échec et son journal ont été vérifiés, l'affichage
  visuel de la bulle n'a pas été contrôlé avec Ne pas déranger actif.
- Les journaux peuvent être supprimés depuis l'interface ou par
  `log clear --yes` pendant que l'agent/le payload tournent (rotation et
  nouvelles écritures recréent le fichier) ; un fichier momentanément
  verrouillé provoque un message d'erreur.
- La vérification automatisée `tools\check_volume_icon.ps1` utilise UI
  Automation (nom accessible localisé du bouton système — FR/EN/DE/ES/IT/PT/
  PL/RU/JA/KO, surchargeable avec `-NamePattern` ; code 3 « langue non prise en
  charge » sinon).
- Non testé : Windows dont la langue système n'est ni le français ni
  l'anglais (`Auto` bascule alors sur l'anglais par défaut).
- Non validé : redémarrage complet de Windows et autre compte utilisateur.
- Smoke test CLI : `powershell -File tools\smoke_test.ps1` (55 vérifications ;
  sauvegarde et restaure `Log`, `GuiTheme`, `Lang`, `HideIcons`,
  `TaskbarCompact`, `ThumbnailReorder`, `ThumbnailReorderSupport` et la clé Run ;
  ne touche ni à `Enabled` ni aux journaux) ; smoke test GUI (PowerShell 7) :
  `pwsh -File tools\smoke_test_gui.ps1` (11 vérifications UIA des boutons,
  options retirées, fermeture et restauration de la géométrie ; `SKIP` en CI,
  le runner GitHub n'offrant pas de bureau interactif exploitable par UIA) ;
  test d'intégration local du payload :
  `pwsh -File tools\smoke_test_payload.ps1` (7 vérifications : `on --log`,
  hooks/AppliedPid, masquage actif, `off`, remise à zéro ; `SKIP` en CI ;
  restaure registre et clé Run) ;
  auto-tests du classement des journaux, de la lecture de queue, de
  `update-check` et des décisions de l'agent : `build\test_log_classifier.exe`
  (35 cas), `build\test_log_io.exe`, `build\test_update_check.exe` et
  `build\test_agent_policy.exe` (19 cas) ; exécutés aussi par GitHub Actions
  (`.github\workflows\release.yml`).
- Limites de `restart-explorer` : les fenêtres de l'explorateur et la barre des
  tâches sont fermées puis rouvertes (les autres applications restent
  ouvertes) ; une confirmation est demandée dans l'interface graphique ; en
  cas d'échec, consulter les journaux.

## Fichiers

```
build.cmd                              compilation (ressource icône incluse)
tools\version.ps1                      génère build\Version.generated.h depuis les tags Git / APP_VERSION
.github\workflows\release.yml          CI GitHub Actions (build/tests sur PR et push ; release patch sur main si src/build.cmd)
.github\dependabot.yml                 mises à jour hebdomadaires des GitHub Actions
src\common\Lang.h                     langue partagée (Lang, Auto/FR/EN)
src\common\Common.h                   constantes, chemins et utilitaires partagés
src\common\Version.h                  macros de version depuis Version.generated.h
src\common\UpdateCheck.cpp/.h         vérification opt-in des mises à jour (WinHTTP)
src\gui\LogClassifier.h               classement FR/EN des lignes de journal
src\gui\LogIo.h                       lecture de queue des journaux + fenêtre glissante
src\payload\TraySlimPayload.cpp      DLL injectée (hook + masquage XAML)
src\injector\TraySlim.cpp             CLI + agent (même source, /DAGENT)
src\injector\AgentPolicy.h            décisions de l'agent (testables hors ligne)
src\gui\TraySlimGui.cpp               interface graphique GDI+ (thème, accent, langue, journaux)
src\TraySlim.rc                       ressource icône des .exe
src\TraySlim.ico                      icône multi-tailles (16 à 256 px)
assets\appicon.png                     source 1024 px de l'icône
tools\make_icon.py                     régénère appicon.png et le .ico (Pillow)
tools\check_volume_icon.ps1            contrôle UIA de la visibilité de l'icône
tools\smoke_test.ps1                   smoke test CLI (options et codes d'erreur)
tools\smoke_test_gui.ps1               smoke test GUI (UIA, boutons et options)
tools\smoke_test_payload.ps1           test d'intégration local du payload (hooks, masquage, on/off)
tools\test_log_classifier.cpp          auto-test du classement des journaux
tools\test_log_io.cpp                  auto-test lecture de queue / fenêtre glissante
tools\test_update_check.cpp            test hors ligne d'update-check (comparaison + extraction du tag)
tools\test_agent_policy.cpp            auto-test des décisions de l'agent
third_party\minhook\                   MinHook 1.3.3 (BSD 2-Clause)
LICENSE                                GPL-3.0
AGENTS.md                              consignes du projet (français uniquement)
CHANGELOG.md                           historique des versions et erreurs/problèmes
CHANGELOG.en.md                        historique des versions et erreurs/problèmes (anglais)
README.md                              README français (ce fichier)
README.en.md                           README anglais

## Remerciements

Ce projet s'appuie sur des travaux et projets tiers :

- **m417z** pour le mod Windhawk **« Taskbar tray system icon tweaks »**
  (dépôt [ramensoftware/windhawk-mods](https://github.com/ramensoftware/windhawk-mods),
  GPL-3.0) : listes des glyphes Volume, Réseau et Batterie, logique de mise en
  page du panneau `ControlCenterButton` (WrapGrid/StackPanel) et principe
  d'accroche du constructeur `IconView::IconView(void)`.
- **m417z** pour le mod Windhawk **« Taskbar Thumbnail Reorder »**
  (même dépôt `ramensoftware/windhawk-mods`, GPL-3.0) : logique de
  réordonnancement des miniatures de la barre des tâches par glisser-déposer
  (voie XAML Windows 11 24H2+), hooks de `Taskbar.dll`, `Taskbar.View.dll` et
  `comctl32.dll`.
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
« Taskbar tray system icon tweaks » de m417z, et le réordonnancement des
miniatures par glisser-déposer du mod Windhawk « Taskbar Thumbnail Reorder »
du même auteur (https://github.com/ramensoftware/windhawk-mods, GPL-3.0).
MinHook est distribué sous BSD 2-Clause (`third_party\minhook\LICENSE.txt`).
