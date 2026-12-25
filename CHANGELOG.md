# Changelog — TraySlim

Toutes les dates sont au format AAAA-MM-JJ.

> **⚠️ Convention** : dans chaque version, la rubrique **« Erreurs et
> problèmes »** apparaît en premier et signale clairement ce qui a cassé,
> régressé ou reste limité (✅ corrigé, ⚠️ limite ouverte, ❌ non testé).


## ⚠️ Problèmes connus (état actuel)

- ❌ **Non testé** : redémarrage complet de Windows (seule la clé Run et un
  explorer neuf ont été simulés) et autre compte utilisateur.
- ❌ **Non testé** : débranchement physique d'un écran (comportement de
  secours simulé par une position hors écran et une taille trop grande).
- ❌ **Non testé** : changement de mise à l'échelle à chaud via les Paramètres
  Windows (le même `WM_DPICHANGED` est déjà validé par déplacement entre les
  deux écrans).
- ⚠️ **Hook précoce sous loader lock** : l'installation MinHook dans la
  notification de chargement de `SystemTray.dll` reste sous loader lock (nécessaire
  pour précéder la création des icônes) ; les écritures registre/journal sont,
  elles, différées hors de ce verrou.
- ⚠️ **« Démarrer avec Windows » désactivé** : l'icône reste masquée pour la
  session en cours, mais plus automatiquement au prochain logon tant que
  l'agent n'est pas relancé.
- ⚠️ **Dépendance de version** : le hook cible `SystemTray.dll` 2610.23000.0 et `Taskbar.View.dll` 2610.27000.0 (Windows 11 26H2, build 26300.10253) et détecte les fonctions par signature ; avec une autre version, le hook concerné refuse de s'installer (masquage ou mode compact indisponible) ; pour le masquage, l'agent abandonne alors sans redémarrer explorer (`HookUnsupported`).
- ⚠️ **Antivirus/EDR** : l'injection de DLL dans `explorer.exe` peut être
  signalée (comportement de type injecteur générique).
- ⚠️ **Recompilation** : `TraySlimGui.exe` et `TraySlimAgent.exe`
  en cours d'exécution verrouillent leur fichier (LNK1104), et
  `TraySlimPayload.dll` chargée dans explorer ne peut pas être écrasée
  (nouveau fichier écrit en `.new`). Fermer l'interface, arrêter l'agent et
  faire `off` + redémarrer explorer avant de recompiler.
- ⚠️ **Largeur (600 DIP)** : fenêtre élargie pour afficher les libellés
  complets et loger les pictogrammes des icônes ; les lignes de journal longues
  passent à la ligne.
- ⚠️ **Infobulle d'aide** : le « ? » à côté d'Installer utilise le contrôle
  tooltip standard de Windows (fond clair même avec le thème sombre de
  l'application) et s'affiche au survol ; texte accessible du bouton défini
  pour les lecteurs d'écran.
- ⚠️ **Barre des tâches adaptative** : bornes fixes 32–180 DIP (libellé masqué
  sous 48 DIP), active uniquement quand le masquage est activé (`on`), non
  testée sur barre des tâches verticale ou secondaire (multi-écrans) ; le menu
  « ... » de Windows reste utilisé quand tous les boutons sont à 32 DIP.
- ⚠️ **Réordonnancement des miniatures** : Windows 11 24H2+ uniquement, voie
  XAML (`Taskbar.dll` 10.0.10011.16384, `Taskbar.View.dll` 2610.27000.0,
  `comctl32!DPA_GetPtr`) ; miniatures adjacentes uniquement, ordre non conservé
  au redémarrage d'explorer ou de Windows, barres verticale/secondaire non
  testées ; une version antérieure à 24H2 ou une signature absente/ambiguë
  n'empêche pas le masquage mais est signalée comme non prise en charge dans
  `status`, l'interface (interrupteur grisé) et le journal
  (`ThumbnailReorderSupport=2`).
- ⚠️ **Redémarrage de l'explorateur** : `restart-explorer` et le bouton « Redémarrer Explorer » ferment la barre des tâches et les fenêtres de l'explorateur (les autres applications restent ouvertes) ; une confirmation est demandée dans l'interface.

## 2026-12-25 - Version 1.4.7 : redémarrage de l'explorateur, corrections d'audit et tests GUI

### ⚠️ Erreurs et problèmes

- ⚠️ **Redémarrage de l'explorateur** : le bouton « Redémarrer Explorer » (confirmation demandée) et `TraySlim.exe restart-explorer` ferment la barre des tâches et les fenêtres de l'explorateur, puis relancent `explorer.exe` et l'agent si `Enabled=1` ; les applications des autres processus ne sont pas fermées. En cas d'échec, consulter les journaux.
- ⚠️ **Non testé** : redémarrage complet de Windows, autre compte utilisateur, barres des tâches verticale/secondaire ; smoke test GUI exécuté localement avec PowerShell 7 (`pwsh`) et une session interactive ; sur le runner GitHub, la fenêtre s'ouvre mais UIA n'expose aucun contrôle descendant (run `51697277572`), le script s'arrête donc avec `SKIP` en CI.
- ⚠️ **Smoke test payload** : `tools\smoke_test_payload.ps1` est un test d'intégration local interactif (non exécuté sur la CI, où il s'arrête avec `SKIP`) ; il redémarre brièvement l'agent et le masquage puis restaure le registre et la clé Run.

### Nouveautés

- **Redémarrer l'explorateur** : commande `TraySlim.exe restart-explorer` et bouton « Redémarrer Explorer » dans la carte Démarrage (avec confirmation) pour réinjecter le payload après un échec d'injection ou une icône non masquée. La commande relance l'agent si `Enabled=1` ; aide `help` et parité GUI/CLI documentées.
- **`--keep-autostart`** : `on [--log] [--keep-autostart]` et `off [--keep-autostart]` permettent de ne pas modifier la clé Run ; l'interface graphique les utilise pour que les boutons d'icônes ne touchent jamais au choix « Démarrer avec Windows ». Le parsing de `on` accepte les options dans n'importe quel ordre et refuse les doublons.

### Corrections

- **GUI (`WndProc`)** : retours manquants après les branches `WM_LBUTTONDOWN` et `WM_SETCURSOR` (comportement indéfini, avertissement C4715 à chaque build) corrigés par `DefWindowProcW`.
- **Installation** : pré-vérification des 4 cibles remplaçables, copies vers des fichiers `.new` puis sauvegarde `.bak` des cibles et remplacement avec rollback complet (y compris si l'écriture de la clé Run échoue) ; `uninstall` valide le dossier avant de désactiver et signale si le dossier est conservé pour d'autres fichiers.
- **`restart-explorer`** : vérifie le retour de `LaunchAgent()` et renvoie 1 avec un message si l'agent n'a pas pu être relancé ; l'interface adapte son message d'erreur.
- **`on`** : la valeur et le type exacts de la clé Run précédente sont sauvegardés et restaurés si l'écriture ou le lancement de l'agent échoue.
- **Attente CLI GUI** : `RunCliWaitCode` termine l'enfant après le délai de 15 s au lieu de le laisser poursuivre en arrière-plan après un message d'échec.
- **Désinstallation différée** : remplacement de la boucle `cmd.exe` (30 s, `%` interprété, `cmd.exe` résolu par PATH) par un script PowerShell détaché encodé en Base64 (chemin décodé, suppression dès que les fichiers sont libérés, sans échéance courte).
- **Journal payload** : accès concurrents sérialisés par mutex et ouverture avec `FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE` (plus de ligne perdue en cas d'écritures simultanées UI/watcher).
- **Interface** : quand le masquage est désactivé, aucun bouton d'icône n'apparaît sélectionné et un clic sur une icône l'active ; plus de restauration asynchrone de la clé Run après un `off` (course éliminée par `--keep-autostart`) ; noms accessibles des boutons de réduction/réordonnancement alignés sur les nouveaux libellés.
- **Journaux** : `LogClassifier` reconnaît `incomplet`/`incomplete` (échecs d'installation des hooks) et 2 cas de test ajoutés.
- **Attribution** : le mod « Taskbar Thumbnail Reorder » de m417z (GPL-3.0) est maintenant cité dans `TraySlim.exe about` et le panneau À propos, comme dans le README.
- **CI** : job `release` limité à `refs/heads/main` ; smoke test CLI tolérant au build Windows et testant le refus `ThumbnailReorderSupport=2` ; ajout du smoke test GUI (`tools\smoke_test_gui.ps1`, 11 vérifications UIA) aux jobs PR et release ; il s'arrête avec `SKIP` en CI, le runner GitHub ne fournissant pas de bureau interactif exploitable par UIA (vérifié sur le run `51697277572`) ; nouveau `tools\smoke_test_payload.ps1` d'intégration locale (7 vérifications, `SKIP` en CI).
- **Payload** : suppression du double `PostTaskbarReapply()` pour un même changement de `TaskbarCompact` ; recalcul adaptatif déclenché par `SizeChanged` du répéteur et repli périodique ralenti à 1 s (au lieu de 400 ms).
- **À propos** : le résultat de `update-check` n'est plus alloué sur tas et transmis par `PostMessage` (fuite possible à la fermeture pendant la vérification) ; résultat global protégé par mutex, génération de requête et fenêtre cible atomique.
- **Versions** : `tools\version.ps1` choisit le dernier tag global (`git tag --sort=-version:refname`) et non plus seulement un tag atteignable, cohérent avec la CI ; section du changelog alignée sur la prochaine version `1.4.7` (le tag `v1.4.6` existe déjà).
- **Lean** : liste unique `kInstalledFiles` partagée par `install`, `uninstall` et la suppression différée.
- **Documentation** : README FR/EN, CHANGELOG FR/EN et `AGENTS.md` mis à jour (toutes les commandes, tests et limites).

### Tests

- `build.cmd` OK sans avertissement C4715 (seul le C4002 de l'en-tête C++/WinRT du SDK subsiste) ; `test_log_classifier` (35 cas), `test_log_io`, `test_update_check`, `test_agent_policy` (19 cas), `smoke_test.ps1` (55 vérifications), `pwsh -File tools\smoke_test_gui.ps1` (11 vérifications), `pwsh -File tools\smoke_test_payload.ps1` (7 vérifications) OK.
- Test réel Windows 11 : nouvelle interface contrôlée par capture d'écran (ligne « Redémarrer l'explorateur Windows », boutons et crédits À propos complets) ; clic UIA sur Volume (désélection : `Enabled=0`, `HideIcons=0`, clé Run inchangée ; resélection : `Enabled=1`, `HideIcons=1`, clé Run inchangée, masquage actif) ; bouton « Redémarrer Explorer » avec confirmation (IDYES) : nouvel explorateur, agent relancé, payload hooké précocement. Test d'installation/désinstallation dans un environnement `LOCALAPPDATA`/`APPDATA` temporaire : installation OK (aucun `.bak` résiduel), `install` avec fichier verrouillé refuse sans modifier les 4 fichiers, `uninstall` avec fichier verrouillé planifie la suppression et supprime le dossier par le PowerShell détaché après libération ; registre restauré. Test payload local : hooks, `AppliedPid`, masquage actif puis `off` et remise à 0.
- État initial restauré (registre, agent et interface lancés depuis `bin`, explorer redémarré ; agent unique, réordonnancement désactivé).

## 2026-12-23 - Version 1.4.5 : réordonnancement des miniatures de la barre des tâches

### ⚠️ Erreurs et problèmes

- ⚠️ **Windows 11 24H2+ uniquement** : la fonctionnalité cible la voie XAML de la barre des tâches (hooks dans `Taskbar.dll`, `Taskbar.View.dll` et `comctl32!DPA_GetPtr`) ; ni Windows 10 ni l'ancienne barre des tâches ne sont pris en charge. Sur une version non prise en charge, les hooks ne sont pas installés, `status` et l'interface l'indiquent explicitement (interrupteur grisé et sous-titre « non pris en charge »), `reorder on` refuse le réglage (code 2) et le journal le note.
- ⚠️ **Miniatures adjacentes uniquement** : seul le dépôt d'une miniature sur l'une de ses deux voisines échange les applications ; un dépôt plus loin est ignoré ; l'ordre choisi n'est pas conservé au redémarrage d'explorer ou de Windows.
- ⚠️ **Dépendance de version** : signatures d'octets uniques dans `Taskbar.dll` 10.0.10011.16384 et `Taskbar.View.dll` 2610.27000.0 ; une mise à jour de Windows peut nécessiter leur mise à jour. Une signature absente ou ambiguë n'empêche pas le masquage des icônes ; le réordonnancement est alors signalé comme non pris en charge (`status`, interface, `ThumbnailReorderSupport=2` et journal).
- ⚠️ **Non testé** : barre des tâches verticale ou secondaire (multi-écrans), redémarrage complet de Windows, autre compte utilisateur.

### Nouveautés

- **Réordonnancement des miniatures de la barre des tâches** (`reorder on|off`, `ThumbnailReorder`, réglage « Déplacer l'ordre des fenêtres dans la barre des tâches » dans la carte Masquage) : glisser-déposer d'une miniature sur une miniature adjacente dans la liste XAML (Windows 11 24H2+) pour échanger les deux applications dans le groupe et réordonner les boutons de la barre des tâches. Appliqué à chaud sans redémarrer explorer, indépendant du masquage ; ordre non conservé au redémarrage. Adapté du mod Windhawk « Taskbar Thumbnail Reorder » de m417z (GPL-3.0, attribution conservée).
- **Hooks** : `TaskItemThumbnail` (constructeur), `TaskGroup::Thumbnails`, `TaskItemFilter::IsTaskAllowed`, `CTaskListWnd::HandleExtendedUIClick`/`TaskInclusionChanged`, `CTaskListWnd::_GetTBGroupFromGroup`, `CTaskBtnGroup::GetGroupType`/`IndexOfTaskItem`, `CTaskGroup::GetNumItems`, vecteur `Size`/`GetAt` dans `Taskbar.dll` ; `DPA_GetPtr`/`DPA_DeletePtr`/`DPA_InsertPtr` dans `comctl32.dll` ; `HoverFlyoutModel::TargetItemKey`, `TaskItemThumbnailList::OnPointerMoved`, `FlyoutFrame::UpdateFlyoutPosition` dans `Taskbar.View.dll`. Accès WinUI 2 par appels COM bruts (`IItemsRepeater`, `IItemsSourceView`), sans projection C++/WinRT.
- **Interface et CLI** : interrupteur et ligne « Réduire la largeur dans la barre des tâches », puis interrupteur et ligne « Déplacer l'ordre des fenêtres dans la barre des tâches » dans la carte Masquage (fenêtre agrandie : hauteur minimale 866 DIP, hauteur par défaut 916 DIP), commande `reorder on|off` (refus avec code 2 si non pris en charge), ligne « Miniatures » dans `status` affichant « non pris en charge » lorsque la version de Windows ou les signatures ne conviennent pas, aide `help` ; synchronisation à chaud avec le payload via `ThumbnailReorder`. Le payload vérifie la version de Windows (`RtlGetVersion`, build 26100 minimum), n'installe pas les hooks hors 24H2+, écrit `ThumbnailReorderSupport` (0 en attente, 1 hooks installés, 2 non pris en charge) et l'interface grise l'interrupteur avec un sous-titre explicatif.
- **Interface épurée** : suppression de l'interrupteur global « Masquer les icônes système » — les boutons d'icônes Volume / Réseau / Batterie activent ou arrêtent désormais le masquage (au moins une icône sélectionnée lance `on --log`, la dernière désélectionnée lance `off`) ; suppression de l'option de notification d'échec, toujours active (`notify on|off`, `Notify` et la ligne correspondante de `status` retirés de l'interface et de la CLI) ; renommages « Icônes à masquer dans la zone de notification » (sous-titre « Icônes système en bas à droite. »), « Réduire la largeur dans la barre des tâches » et « Déplacer l'ordre des fenêtres dans la barre des tâches » ; blocs plus espacés (écart 12 DIP) et fenêtre élargie à 600 DIP pour afficher les libellés complets.
- **Documentation** : README FR/EN (résumé synthétique « En bref », fonctionnalité, parité GUI/CLI, compatibilité, limites, crédits/licence) et CHANGELOG FR/EN ; `tools\smoke_test.ps1` étendu (sauvegarde/restauration de `ThumbnailReorder`) et adapté (option `notify` retirée, 49 vérifications).

### Tests

- `build.cmd` OK ; `test_log_classifier` (33 cas), `test_log_io`, `test_update_check`, `test_agent_policy` (19 cas), `smoke_test.ps1` (49 vérifications) OK.
- Test réel sur Windows 11 : payload reconstruit chargé dans un nouvel explorer, hooks journalisés installés dans `Taskbar.dll`, `Taskbar.View.dll` et `comctl32!DPA_GetPtr` ; `reorder on` puis glisser-déposer de la 1re miniature Outlook sur la 2e : les boutons de la barre des tâches ont échangé leur ordre, puis glisser inverse pour restaurer l'ordre ; `reorder off` et bascule de l'interrupteur de réordonnancement vérifiés (`ThumbnailReorder -> 0/1` dans le journal) ; indication « non pris en charge » vérifiée en forçant `ThumbnailReorderSupport=2` (`status`, `reorder on` code 2, interrupteur grisé) puis en restaurant la valeur du payload ; interface vérifiée par capture d'écran (libellés complets, blocs espacés, aucun interrupteur d'activation ni option de notification) et clic UIA sur Volume (désélection : `Enabled=0`, `HideIcons=0` ; resélection : `Enabled=1`, `HideIcons=1`, masquage actif) ; état initial restauré (registre, agent et interface installés, explorer redémarré, ordre Outlook d'origine).

## 2026-12-23 - Version 1.4.4 : panneau À propos utilisable au clavier

### ⚠️ Erreurs et problèmes

- ✅ **Panneau À propos** : navigation clavier désormais disponible (Tab/Maj+Tab entre le lien du dépôt, le lien de release, « Vérifier les mises à jour » et « Fermer », Entrée/Espace pour activer, Échap pour fermer, anneau de focus visible, focus initial sur **Fermer**) ; l'absence signalée en 1.4.3 est corrigée.

### Corrections

- **Panneau À propos** : le focus clavier ignore le lien de release absent et le bouton de vérification pendant la vérification, et revient sur **Fermer** si le lien de release disparaît.

### Tests

- `build.cmd` OK ; `tests\smoke_test.ps1` OK ; vérification visuelle de l'anneau de focus et de Tab (lien du dépôt, bouton de vérification), Échap, Entrée/Espace sur **Fermer**, Entrée sur « Vérifier les mises à jour » (statut et lien de release affichés, focus déplacé sur **Fermer** pendant la vérification) ; payload actif dans explorer.

## 2026-12-22 - Version 1.4.3 : corrections d'audit (migration retirée, agent, barre des tâches, désinstallation)

### ⚠️ Erreurs et problèmes

- ⚠️ **Migration retirée** : la copie automatique depuis `HKCU\Software\SoundIconHider` (registre, valeur Run, dossier de journaux, raccourci) n'est plus effectuée ; elle avait déjà été faite sur le seul poste concerné.
- ⚠️ **Panneau À propos** : navigation clavier toujours absente (non traitée dans cette version).
- ⚠️ **Non testé** : redémarrage complet de Windows, autre compte utilisateur, barres des tâches verticales/secondaires (inchangé).
- ⚠️ **Barre des tâches** : le correctif des boutons épinglés devenus « en cours » est vérifié par compilation et journal du payload, pas par une bascule visuelle épinglé → en cours sur un bouton réel.

### Corrections

- **Agent** : une bascule rapide `off` puis `on` ne conclut plus à un échec ; le nouvel agent attend la libération du mutex et l'ancien redemande au payload déjà hooké de republier son état (`Kick`). Un `AppliedPid` périmé n'est plus cru sans vérifier que la DLL est chargée (`IsPayloadLoaded`).
- **Hook non pris en charge** : le payload écrit `HookUnsupported=pid` (signature absente/ambiguë ou échec MinHook) ; l'agent abandonne avec une seule notification, sans redémarrer explorer.
- **Barre des tâches** : largeur et visibilité d'origine mémorisées juste avant la première modification ; seuls les boutons modifiés par TraySlim sont restaurés, les autres ne sont plus touchés.
- **Désinstallation** : les fichiers encore utilisés sont supprimés par une boucle détachée sans fenêtre dès la fermeture de TraySlim ; l'interface installée se ferme d'elle-même après confirmation pour permettre la suppression.
- **Interface** : sous-titre « Aucune icône sélectionnée. » quand `HideIcons=0` au lieu d'« En attente de l'agent… ».
- **CI** : push sur `main` touchant `tools/**` ou `.github/workflows/**` → build et tests sans release ; release patch seulement si `src/**` ou `build.cmd` change ; `build\test_agent_policy.exe` ajouté aux tests.
- **Divers** : `update-check` renvoie « network error » au lieu de « HTTP 0 » si l'en-tête de statut échoue ; `build.cmd` gère l'absence de `VCToolsVersion` ; constantes, chemins et utilitaires partagés dans `src\common\Common.h`, décisions de l'agent dans `src\injector\AgentPolicy.h`, vidage des journaux unifié (mêmes réessais GUI/CLI), `LogClassifier` reconnaît « non pris en charge ».

### Tests

- `build.cmd` OK ; `test_log_classifier` (33 cas), `test_log_io`, `test_update_check`, `test_agent_policy` (19 cas), smoke test CLI (49 vérifications) OK.
- Suppression différée testée dans un dossier isolé (fichier verrouillé puis libéré : dossier supprimé), valeurs du registre restaurées.
- Sous-titre « Aucune icône sélectionnée. » vérifié par capture d'écran ; bascule `off` puis `on` rapide : même pid explorer, un seul agent, masquage actif, aucune notification d'échec ; nouveau payload chargé dans explorer (hooks `MinScalableWidth`, `UpdateVisualStates`, `IconView` installés), Volume masqué (`check_volume_icon.ps1` : VOLUME ABSENT).

## 2026-12-22 - Version 1.4.2 : vérification opt-in des mises à jour, version par tags et CI commune

### ⚠️ Erreurs et problèmes

- ⚠️ **Réseau requis** : `update-check` et le bouton « Vérifier les mises à jour »
  interrogent l'API GitHub Releases (`api.github.com`) via WinHTTP ; hors
  connexion ou en cas de réponse HTTP non 200, la vérification échoue proprement
  (code 1, message explicite). Aucun téléchargement ni exécution automatique ;
  la vérification n'est jamais lancée au démarrage.
- ⚠️ **Payload verrouillé** : si `bin\TraySlimPayload.dll` est chargé dans
  explorer, le nouveau fichier reste en `.new` jusqu'à un `off` puis un
  redémarrage d'explorer (procédure inchangée).
- ⚠️ **Non testé** : redémarrage complet de Windows, autre compte utilisateur,
  et affichage du panneau À propos agrandi sur d'autres thèmes/DPI.
- ⚠️ **Version locale** : sans tag exact sur HEAD, le binaire local affiche
  `X.Y.Z-dev-dirty` ; la CI injecte la version propre du tag.

### Nouveautés

- **Vérification opt-in des mises à jour** (`src\common\UpdateCheck.cpp/.h`) :
  `TraySlim.exe update-check` et bouton « Vérifier les mises à jour » dans le
  panneau À propos (vérification asynchrone, résultat affiché dans le panneau),
  messages FR/EN, délais WinHTTP, limite de taille de réponse, lecture du
  `tag_name` de la dernière release, comparaison sémantique (une version finale
  est plus récente qu'une `-dev`).
- **Version par tags Git** : `tools\version.ps1` génère `build\Version.generated.h`
  (`APP_VERSION` en CI, dernier tag + `-dev`/`-dirty` en local) ;
  `src\common\Version.h`, les ressources `.rc` et le CLI/GUI consomment cet
  en-tête. Plus aucun numéro de version édité à la main.
- **CI commune** (`.github\workflows\release.yml` et `dependabot.yml`) reprise
  du modèle KeyBacklightSync : build + tests sur PR sans release ; sur push
  `main` touchant `src/**` ou `build.cmd` (et lancement manuel), calcul du patch
  suivant, build avec `APP_VERSION`, vérification que `version` correspond au
  tag, tests, `SHA256SUMS.txt`, archive portable
  `TraySlim-vX.Y.Z.zip` (binaires + payload + README/CHANGELOG FR/EN + LICENSE)
  et release `gh release create --target <sha>` ; actions épinglées SHA.
- **C++** : `build.cmd` sélectionne `/std:c++23` (ou `/std:c++23preview`) sur
  MSVC récent et retombe sur `/std:c++20` sur Visual Studio 2019 Build Tools ;
  le payload C++/WinRT reste en `/std:c++17`.
- **Tests** : nouveau `tools\test_update_check.cpp`
  (`build\test_update_check.exe`, hors ligne) compilé par `build.cmd` et
  exécuté par la CI.
- **Documentation** : `CHANGELOG.en.md`, `AGENTS.md`, README FR/EN mis à jour
  (version/CI/update-check/C++).
- **Panneau À propos harmonisé** avec KeyBacklight Sync et WindowShadowTuner :
  fenêtre 480 × 470, coins arrondis, bouton **Fermer** accentué, bouton
  « Vérifier les mises à jour » grisé pendant la vérification, lien cliquable
  vers la release (`https://github.com/JC-LGMS/TraySlim/releases/tag/v<version>`)
  quand une version plus récente est trouvée (également affiché par la CLI
  `update-check`). `bin\TraySlimPayload.dll` reconstruit et remplacé dans
  explorer (procédure `TraySlim.exe off` + redémarrage d'explorer puis `on`).

### Tests

- `build.cmd` OK ; `build\test_log_classifier.exe` (32 cas),
  `build\test_log_io.exe`, `build\test_update_check.exe` (10 cas) OK ;
  `tools\smoke_test.ps1` OK ; `TraySlim.exe update-check` vérifié en réseau
  (release `v1.4.1` détectée, code 0) et erreurs hors ligne gérées par tests
  unitaires ; vérification visuelle du panneau À propos et du lien de release
  (DPI 125 %, thème sombre) ; payload actif dans le nouvel explorer.

## 2026-12-22 — Version 1.4.1 : nouvelle icône TraySlim

### ⚠️ Erreurs et problèmes

- ⚠️ **Cache d'icônes Windows** : Explorer peut conserver l'ancienne icône
  en cache après la mise à jour ; redémarrer explorer ou vider le cache
  d'icônes si nécessaire.
- ⚠️ **Icône à 16 px** : les trois boutons et le point orange sont agrandis
  (facteur 1,12) pour rester lisibles ; au-delà de 24 px, même géométrie que
  le grand format.
- ⚠️ **Non testé** : redémarrage complet de Windows, autre compte utilisateur.

### Nouveautés

- **Nouvelle icône TraySlim** dans `tools\make_icon.py` : carré arrondi
  dégradé bleu → violet, barre des tâches blanche, trois boutons
  d'applications qui se réduisent de gauche à droite et point orange dans le
  bouton compact ; déclinée en 16, 20, 24, 32, 40, 48, 64, 128 et 256 px.
- `assets\appicon.png` et `src\TraySlim.ico` régénérés ; icône intégrée aux
  trois `.exe` (`TraySlim.exe`, `TraySlimAgent.exe`, `TraySlimGui.exe`).
- Versions synchronisées **1.4.1** et release GitHub `v1.4.1`.

### Tests

- `python tools\make_icon.py` OK ; ICO vérifié (9 tailles de 16 à 256 px) ;
  aperçu des petites tailles contrôlé.
- Build OK ; smoke test 49 vérifications (version 1.4.1), classifieur 32 cas,
  `test_log_io` OK ; propriétés de version des 3 `.exe` à 1.4.1 ; CI et
  release `v1.4.1` vérifiées.

## 2026-12-22 — Version 1.4.0 : renommage TraySlim et releases GitHub

### ⚠️ Erreurs et problèmes

- ⚠️ **Migration du nom** : tous les binaires, dossiers, clés de registre et
  chemins passent de SoundIconHider à TraySlim. Les réglages existants sous
  `HKCU\Software\SoundIconHider` sont migrés automatiquement au premier
  lancement vers `HKCU\Software\TraySlim` (ancienne clé, ancienne valeur Run,
  ancien raccourci et ancien dossier de journaux traités) ; une installation
  précédente dans `%LOCALAPPDATA%\Programs\SoundIconHider` n'est pas supprimée
  automatiquement (désinstaller avec l'ancienne version ou supprimer le
  dossier).
- ⚠️ **Binaires non signés** : l'archive de release contient les exécutables
  non signés ; Windows SmartScreen peut afficher un avertissement.
- ⚠️ **Workflow de release** : la publication se déclenche sur les tags `v*`
  avec `permissions: contents: write` ; la première release (`v1.4.0`) sert de
  test réel. Les releases sont créées par GitHub Actions, sans signature ni
  SBOM.
- ⚠️ **Non testé** : redémarrage complet de Windows, autre compte utilisateur.

### Nouveautés

- **Renommage complet en TraySlim** : `TraySlim.exe`, `TraySlimAgent.exe`,
  `TraySlimGui.exe`, `TraySlimPayload.dll`, sources `TraySlim*.cpp/.rc/.ico`,
  namespace C++ `trayslim`, macros `TRAYSLIM_VERSION_*`, registre
  `Software\TraySlim`, dossier de journaux `%LOCALAPPDATA%\TraySlim`,
  raccourci `TraySlim.lnk`, classe de fenêtre `TraySlim*`, mutex
  `Local\TraySlimAgent`, documentation et liens GitHub.
- **Migration automatique** : au premier lancement, copie des valeurs de
  `HKCU\Software\SoundIconHider` vers `HKCU\Software\TraySlim`, suppression de
  l'ancienne clé et de l'ancienne valeur Run, déplacement du dossier de
  journaux et suppression de l'ancien raccourci du menu Démarrer.
- **Releases GitHub** : le workflow `.github\workflows\build.yml` publie
  automatiquement `TraySlim-vX.Y.Z.zip` (exécutables, DLL payload, licence,
  README FR/EN et CHANGELOG) sur chaque tag `v*` ; release `v1.4.0` créée.
- **Versions synchronisées** : `1.4.0` dans `Version.h`, les ressources
  Windows des trois `.exe`, le CLI (`version`/`status`), la GUI, les README et
  le smoke test.

### Tests

- Build OK ; smoke test 49 vérifications OK (version 1.4.0), classifieur 32
  cas, `test_log_io` OK ; migration du registre et des journaux vérifiée au
  premier lancement de `TraySlim.exe` ; exécutables renommés lancés depuis le
  nouveau dossier `TraySlim`.
- CI GitHub Actions (build + tests) et job de release déclenchés par le tag
  `v1.4.0` ; archive de release vérifiée.

## 2026-12-22 — Version 1.3.1 : réglage barre des tâches déplacé sous les icônes avec explication

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — réglage mal placé** : « Barre des tâches » se trouvait dans
  la carte *Apparence*, loin des icônes système qu'il complète. → déplacé
  comme troisième ligne de la carte *Masquage*, juste sous « Icônes à
  masquer », avec un séparateur interne supplémentaire.
- ⚠️ **Corrigé — explication absente** : le sous-titre n'indiquait que l'état
  (« Réduction auto jusqu'aux icônes » / « Boutons Windows par défaut »). →
  explication permanente : « Réduit les applications jusqu'aux icônes si la
  barre est pleine. » / « Shrinks applications to icons when the taskbar is
  full. ».
- ⚠️ **Limite — largeur d'explication** : le sous-titre français mesure
  ~362 px pour ~384 px disponibles ; avec une police système plus large, il
  peut être tronqué par « … » (pas d'info-bulle sur ce réglage).
- ⚠️ **Non testé** : redémarrage complet de Windows, autre compte utilisateur.

### Nouveautés

- **Interface** : carte *Masquage* = activation + icônes à masquer + barre des
  tâches ; carte *Apparence* = thème + langue. La hauteur totale de la fenêtre
  est inchangée (une ligne de 56 DIP passe d'*Apparence* à *Masquage*).
- Version 1.3.1.

### Tests

- Build OK ; captures GUI en français et en anglais : ligne « Barre des
  tâches » sous « Icônes à masquer », explication lisible, séparateurs et pied
  de fenêtre corrects.
- Non-régression : smoke test 49 vérifications (version 1.3.1), classifieur
  32 cas, `test_log_io` ; CI GitHub Actions exécutée sur le commit poussé.

## 2026-12-22 — Version 1.3.0 : réduction adaptative de la barre des tâches jusqu'aux icônes

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — largeur forcée à 32 DIP en permanence** : la version 1.2.0
  réduisait tous les boutons d'applications à une icône dès l'activation,
  même quand la barre avait de la place, au lieu de ne réduire que lorsqu'elle
  se remplit. → répartition adaptative : chaque bouton d'application en cours
  reçoit `espace disponible / nombre de boutons`, borné entre 32 et 180 DIP ;
  sous 48 DIP le libellé est masqué et la largeur continue de diminuer jusqu'à
  32 DIP avant que Windows n'affiche « ... » pour les applications en trop.
- ⚠️ **Corrigé — boutons recyclés/obsolètes comptés dans le calcul** : après
  fermeture de fenêtres, des `TaskListButton` recyclés du
  `TaskbarFrameRepeater` restaient dans les enfants et étaient comptés, ce qui
  bloquait la largeur à sa valeur réduite (libellés masqués alors que la barre
  était presque vide). → seuls les enfants actifs
  (`0 <= x < début de Taskbar.TaskbarExtensionElement`) sont comptés/appliqués ;
  vérifié après fermeture de 16 onglets console : retour de
  `running=36/label=0/largeur=38,2` à `running=20/label=1/largeur=67,2`.
- ⚠️ **Corrigé — égalité des objets WinRT** : `weak_ref::get() == button`
  pouvait créer des entrées en double lors des mises à jour de boutons ; →
  comparaison par `winrt::get_abi` (`SameTaskbarElement`).
- ⚠️ **Limite — bornes et latence** : largeurs bornées à 32–180 DIP, libellé
  masqué sous 48 DIP, réévaluation toutes les ~400 ms (latence maximale
  perceptible ~0,4 s) et à chaque `UpdateVisualStates` ; au-delà de la capacité
  à 32 DIP par bouton, le menu « ... » de Windows reste utilisé. Barres
  verticales/secondaires non testées ; signatures `Taskbar.View.dll`
  2610.27000.0 uniquement.
- ⚠️ **Non testé** : redémarrage complet de Windows, autre compte utilisateur.

### Nouveautés

- **Réduction adaptative** : réutilisation du réglage `TaskbarCompact`
  (`compact on|off`, interrupteur « Barre des tâches » dans Apparence) avec un
  nouveau comportement automatique : libellés et largeurs Windows conservés
  quand il y a de la place, réduction progressive jusqu'aux icônes quand la
  barre se remplit, sans afficher « ... » tant que les boutons peuvent encore
  se réduire.
- **Payload** : répartition calculée à partir des enfants actifs du
  `TaskbarFrameRepeater` et de l'extension droite
  (`Taskbar.TaskbarExtensionElement`), thread de surveillance
  (`TaskbarWatchThread`, 400 ms) + réapplication via `CoreDispatcher` ;
  largeur et visibilité du libellé d'origine mémorisées et restaurées par
  `compact off` ou `off`.
- **Libellés** : interface, CLI et `status` mis à jour (« Réduction auto
  jusqu'aux icônes » / « Auto-shrink down to icons »), version 1.3.0.

### Tests

- Barre avec 20 boutons d'applications : largeur ~67 DIP, libellés visibles,
  aucun « ... » (boutons UIA visibles avant/après).
- Ouverture de 8 puis 8 fenêtres console : 26 boutons → largeur 52,9 DIP
  (libellés visibles, 30/30 visibles, overflow 0) ; 36 boutons → largeur
  38,2 DIP, libellés masqués (`label=0`), 40/40 visibles, overflow 0.
- Fermeture des fenêtres console : retour à 20 boutons actifs, largeur 67,2
  DIP, libellés réaffichés (`label=1`) malgré 35 entrées suivies (15 recyclées
  ignorées).
- `compact off/on`, `off`/`on --log` : restauration puis réapplication à chaud ;
  `VOLUME ABSENT` ; smoke test 49 vérifications, classifieur 32 cas,
  `test_log_io` OK ; CI GitHub Actions sur le commit poussé.

## 2026-12-22 — Version 1.2.0 : barre des tâches compacte (icônes seules)

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — crash de la barre des tâches avec la surcharge des ressources
  XAML** : la première implémentation remplaçait les ressources
  `MediumTaskbarButtonExtent`, `SmallTaskbarButtonExtent`,
  `MediumTaskbarLabeledButtonMinWidth/MaxWidth` et
  `SmallTaskbarLabeledButtonMinWidth` via un hook sur
  `ResourceDictionary::Lookup`. Si la largeur seule fonctionnait, la surcharge
  de `MediumTaskbarLabeledButtonMaxWidth` provoquait une boucle de crash
  d'explorer (`Windows.UI.Xaml.dll`, code `0xc000027b`, toutes les ~5 s). →
  approche abandonnée : le payload accroche `TaskListButton::UpdateVisualStates`
  et agit directement sur l'élément XAML (largeur `Width=32` DIP et
  `LabelControl` masqué), avec mémorisation de l'état d'origine par bouton.
  Vérifié stable et réversible à chaud (`compact off/on`, `off`/`on`).
- ⚠️ **Corrigé — restauration incomplète lors d'un changement à chaud** : un
  simple retour à la largeur par défaut ne restaurait pas les libellés ni les
  largeurs d'origine. → chaque bouton mémorise sa largeur (`Width` d'origine)
  et la visibilité d'origine de son `LabelControl`, restaurées par
  `ReapplyTaskbarButtonsOnUIThread` (thread XAML via `CoreDispatcher`) ;
  `off` restaure aussi la barre des tâches.
- ⚠️ **Corrigé — pied de fenêtre tronqué** : l'ajout d'une ligne dans la carte
  Apparence dépassait la hauteur minimale (780 DIP externes, ~749 DIP
  clients). → hauteur minimale portée à 810 DIP et hauteur par défaut à
  860 DIP ; lignes d'options compactées à 56 DIP ; capture vérifiée (pied
  complet : À propos, v1.2.0, ?, Installer).
- ⚠️ **Limite — compatibilité `Taskbar.View.dll`** : les signatures de
  `ITaskbarButton::get_MinScalableWidth` (RVA `0x121900`) et
  `TaskListButton::UpdateVisualStates` (RVA `0x41B10`) sont propres à la
  version 2610.27000.0 (build 26300.10253). En cas d'absence ou d'ambiguïté,
  le hook compact n'est pas installé, journalisé, et les boutons restent
  inchangés ; le masquage des icônes système continue de fonctionner.
- ⚠️ **Limite — mode compact** : largeur fixe 32 DIP (identique aux boutons
  épinglés), seuls les boutons des applications en cours avec libellé sont
  réduits (les épinglés et Démarrer gardent leur taille Windows) ; actif
  uniquement lorsque le masquage est activé (`on`) ; `compact off` ou `off`
  restaure libellés et largeurs d'origine. Non testé : barre des tâches
  verticale, barre secondaire d'un autre écran, libellés d'accessibilité après
  réduction.
- ⚠️ **Non testé** : redémarrage complet de Windows, autre compte utilisateur.

### Nouveautés

- **Barre des tâches compacte** : nouveau réglage `TaskbarCompact` (défaut 0),
  commande CLI `compact on|off`, ligne `Barre des tâches : boutons compacts
  (icônes seules)` dans `status`, interrupteur dans la carte **Apparence** de
  l'interface (« Barre des tâches » / « Boutons compacts (icônes seules) »).
- **Payload** : accroches MinHook dans `Taskbar.View.dll`
  (`ITaskbarButton::get_MinScalableWidth` et
  `TaskListButton::UpdateVisualStates`) avec détection automatique par
  signature (32 octets, unique), suivi par bouton (`g_taskbarButtons`),
  réapplication à chaud via le `CoreDispatcher` XAML et restauration sur
  `compact off` ou `off`.
- **Interface** : nouvelle ligne dans la carte Apparence, lignes d'options
  compactées (56 DIP) et hauteur minimale ajustée (810 DIP) ; version 1.2.0.

### Tests

- CLI : `compact on/off/peut-etre` (codes 0/0/2), `status` ; captures de la
  barre des tâches avant/après : libellés restaurés (`compact off`), icônes
  seules (`compact on`), restauration par `off` puis réapplication par
  `on --log`.
- GUI : ligne « Barre des tâches » avec interrupteur (clic → `TaskbarCompact`
  1 → 0 → 1, répercussion à chaud dans explorer), capture complète du pied de
  fenêtre (v1.2.0, « ? », Installer).
- Payload : journaux `TaskbarCompact -> 0/1`, hooks MinScalableWidth RVA
  `121900` et UpdateVisualStates RVA `41B10` installés, aucune erreur XAML ni
  redémarrage d'explorer pendant les bascules à chaud.
- Non-régression : smoke test 49 vérifications OK, classifieur 32 cas OK,
  `test_log_io` OK ; CI GitHub Actions (build + tests) exécutée sur le commit
  poussé.

## 2026-12-21 — Version 1.1.1 : interface réorganisée, icônes sur les boutons, aide à l'installation

### ⚠️ Erreurs et problèmes

- ⚠️ **Limite — infobulle système** : l'aide de l'installation est une
  infobulle standard Windows (apparence claire en thème sombre), déclenchée
  au survol du « ? » ; le texte français/anglais et la mise à jour à chaud
  lors du changement de langue sont vérifiés par captures.
- ⚠️ **Limite — largeur de fenêtre** : passage de 440 à 480 DIP pour loger
  les libellés + pictogrammes sans troncature ; une largeur mémorisée plus
  petite est ramenée à 480 DIP à l'ouverture, la hauteur n'est pas modifiée.
- ⚠️ **Non testé** : lecteur d'écran sur le bouton « ? » (libellé accessible
  `Aide sur l'installation`/`Install help` défini), redémarrage complet de
  Windows, autre compte utilisateur.
- ✅ **Aucune régression CLI/payload** : code de l'agent et du payload
  inchangé, seule la version partagée passe à 1.1.1 ; smoke test CLI rejoué.

### Nouveautés

- **Interface réorganisée en cartes** : *Masquage* (activation + choix des
  icônes), *Démarrage et alertes* (démarrage avec Windows + notification
  d'échec), *Apparence* (thème + langue), *État*, *Journaux* ; séparateurs
  internes entre les lignes, pied de fenêtre avec *À propos*, version centrée,
  aide et *Installer*.
- **Pictogrammes sur les boutons d'icônes système** : haut-parleur (Volume),
  globe (Réseau), batterie (Batterie), dessinés en vectoriel GDI+ à gauche du
  libellé ; boutons élargis en conséquence.
- **Aide à l'installation** : bouton « ? » à côté d'Installer avec infobulle
  expliquant ce que fait l'installation (copie dans
  `%LOCALAPPDATA%\Programs\TraySlim`, raccourci Menu Démarrer, démarrage
  avec Windows, sans droits administrateur) et la désinstallation ; texte
  bilingue mis à jour à chaud.

### Tests

- Build OK ; captures GUI en français et en anglais (thème sombre) :
  réorganisation lisible, pictogrammes nets, aucun débordement.
- Infobulle d'installation vérifiée au survol du « ? » : texte complet en
  français puis en anglais après changement de langue.
- Interactions GUI : clic sur Réseau (`HideIcons` 1 → 3 → 1), bascule
  principale (agent démarré, `VOLUME ABSENT`), démarrage avec Windows activé.
- Non-régression CLI : smoke test 45 vérifications (version 1.1.1 OK),
  classifieur 32 cas OK, `test_log_io` OK ; CI GitHub Actions (build +
  tests) exécutée sur le commit poussé.

## 2026-12-21 — Version 1.1.0 : choix des icônes, À propos, installation, détection auto, notification

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — icônes non choisies réaffichées** : la première version du
  masquage multi-icônes forçait `Visibility::Visible` sur toute icône non
  sélectionnée, ce qui réaffichait une icône (Réseau) déjà masquée par
  Windows. → chaque entrée mémorise désormais si le payload l'a masquée
  lui-même (`hiddenByUs`/`disabledByUs`) ; il ne restaure que ces icônes et ne
  touche pas aux autres. Vérifié : `icons volume` masque Volume et laisse
  Réseau/Batterie dans leur état Windows ; `icons network` restaure Volume ;
  `icons all` masque les trois puis `off` les restaure toutes.
- ⚠️ **Corrigé — faux positif UIA quand Volume et Réseau sont masqués
  ensemble** : `check_volume_icon.ps1` voyait un reste d'élément
  `SystemTray.OmniButtonCenter` de 5 px désactivé (`IsEnabled=false`) et
  annonçait `VOLUME VISIBLE`. → le contrôle exige désormais un élément actif
  (`Enabled`) ; vérifié `VOLUME ABSENT` Volume masqué et `VOLUME VISIBLE`
  Volume visible (Réseau masqué).
- ⚠️ **Limite — notification d'échec** : bulle système
  `Shell_NotifyIcon` (désactivable via `Notify=0`) ; son affichage dépend des
  réglages Windows (notifications / mode Ne pas déranger). Le chemin d'échec
  réel (payload temporairement retiré, injection en échec, deux redémarrages
  d'explorer puis abandon) a été exécuté : journal `notification d'echec
  envoyee` ; l'apparition visuelle de la bulle n'a pas été contrôlée avec Ne
  pas déranger actif.
- ⚠️ **Limite — détection automatique de `SystemTray.dll`** : la signature de
  30 octets du constructeur `IconView::IconView(void)` reste propre à la
  version 2610.23000.0 ; une mise à jour Windows la change et le hook refuse
  alors de s'installer proprement (journal + `HookUnsupported`, aucun crash).
- ⚠️ **Limite — désinstallation** : si l'interface ou l'agent est lancé depuis
  `%LOCALAPPDATA%\Programs\TraySlim`, ses fichiers sont verrouillés ;
  `uninstall` retire quand même `Enabled`, la clé Run et les fichiers non
  utilisés, puis signale qu'il faut fermer l'application et supprimer le
  dossier. Les réglages et journaux sont conservés volontairement.
- ⚠️ **Non testé** : redémarrage complet de Windows, autre compte utilisateur,
  et affichage visuel de la notification avec Ne pas déranger actif.

### Nouveautés

- **Numéro de version** déplacé en bas au centre de l'interface (`v1.1.0`),
  retiré de la barre de titre et de l'en-tête Journaux ; `Status` et `about`
  affichent `1.1.0`.
- **Journaux** : titres `Agent (agent.log)` et `Payload (payload.log)`
  soulignés et cliquables (ouvre l'explorateur avec `/select` sur le fichier,
  ou le dossier s'il n'existe pas) ; bouton corbeille avec confirmation pour
  supprimer `agent.log`, `payload.log` et leurs `.old` (mêmes fichiers que
  `log clear --yes`). CLI : `log path|open|clear [--yes]`.
- **Panneau « À propos »** : fenêtre modale thémée (titre, version, licence
  GPL-3.0-or-later, copyright, lien dépôt cliquable, remerciements, bouton
  Fermer ; Échap/Entrée ferment). CLI : `about`.
- **Choix des icônes système** : `HideIcons` (bits 1=Volume, 2=Réseau,
  4=Batterie ; défaut Volume), segments Volume/Réseau/Batterie dans
  l'interface, commande `icons [all|none|volume,network,battery]` (alias
  français `reseau`/`réseau`/`batterie`). Payload : listes de glyphes Réseau et
  Batterie du mod Windhawk + `SystemTray.BatteryIconContent`, mémorisation
  par icône, réapplication à chaud sur changement de `HideIcons`.
- **Installer / Désinstaller** : bouton dans le pied de fenêtre et commandes
  `install`/`uninstall` ; copie des 4 binaires dans
  `%LOCALAPPDATA%\Programs\TraySlim`, raccourci
  `%APPDATA%\Microsoft\Windows\Start Menu\Programs\TraySlim.lnk` vers
  l'interface, clé Run pointant vers l'agent installé, sans élévation ;
  désinstallation réversible (Enabled=0, clé Run et raccourci retirés,
  fichiers supprimés, journaux conservés).
- **Détection automatique de `SystemTray.dll`** : recherche de la signature du
  constructeur dans les sections exécutables (unique), plus de
  `TimeDateStamp`/`SizeOfImage`/RVA codés en dur ; RVA journalisée.
- **Notification d'échec** : interrupteur dans l'interface, `notify on|off`,
  ligne `Notification` dans `status` ; bulle système émise par l'agent quand
  il abandonne après deux redémarrages ou refuse de redémarrer un explorer
  trop ancien.
- **État** : libellé « Icônes » (Masquées/Visibles) au lieu de « Icône
  Volume », `Masquage actif` tient compte de `HideIcons=0`.

### Tests

- `smoke_test.ps1` étendu à 45 vérifications (version 1.1.0, `icons`, `notify`,
  `about`, `log path`, `log clear` sans `--yes`, arguments invalides) ;
  sauvegarde/restauration de `Log`, `GuiTheme`, `Lang`, `HideIcons`, `Notify`
  et de la clé Run.
- CLI : `install`/`uninstall` testés (4 fichiers copiés, clé Run pointant vers
  le dossier installé, désinstallation complète) ; `status` avec Volume /
  Réseau / Batterie masqués puis restaurés ; `about`.
- GUI : captures clair/sombre ; segments Volume/Réseau/Batterie (passage
  Volume+Réseau+Batterie → Volume seul vérifié dans `HideIcons`) ;
  interrupteur notification ; panneau À propos (capture, fermeture Échap) ;
  Installer/Désinstaller avec confirmation ; corbeille (Annuler conserve les
  2 journaux, Oui les supprime) ; liens Agent et Payload (ouverture de
  l'explorateur dans un nouvel onglet/fenêtre sur le dossier des journaux) ;
  interrupteur principal (masquage effectif, `VOLUME ABSENT`) ; démarrage
  auto.
- Payload : détection auto (RVA `3AE28` journalisée), masquage/restauration
  Volume, Réseau, Batterie (journal payload : 1, 1 puis 3 masquages et
  restaurations).
- Échec réel de notification : payload retiré temporairement, agent lancé à la
  main → 3 échecs d'injection, 2 redémarrages d'explorer, abandon et
  `notification d'echec envoyee` dans `agent.log` ; payload restauré et état
  final rétabli (`on --log`, icône Volume masquée, agent + interface ouverts).
- Build OK, classifieur 32 cas et lecture des journaux OK ; CI GitHub Actions
  (Compilation, classifieur, lecture journaux, smoke test CLI) verte sur le
  commit `f132a98`.
## 2026-12-21 — Numéro de version 1.0.0

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — aucune version identifiable** : les exécutables et
  l'interface n'affichaient aucune version. → `src\common\Version.h`
  (`TRAYSLIM_VERSION_*`, `1.0.0`) partagé par le C++, les ressources Windows,
  le CLI et la GUI ; ressource `VS_VERSION_INFO` (FileVersion/ProductVersion
  1.0.0) intégrée aux trois `.exe`.
- ⚠️ **Corrigé — parité GUI/CLI** : commande CLI `version` (alias
  `--version`, `-v`) et ligne `Version` dans `status` ; version affichée dans
  le titre de la fenêtre (`TraySlim 1.0.0 — icône Volume` / `— Volume
  icon`) et dans l'en-tête de la carte Journaux (`v1.0.0`) quand les journaux
  sont actifs.

### Tests

- `TraySlim.exe version` / `--version` → `TraySlim 1.0.0` ;
  `status` affiche `Version : 1.0.0` ; smoke test étendu (27 vérifications).
- Build OK, `test_log_classifier.exe` 32 cas OK, `test_log_io.exe` OK ; CI
  GitHub Actions verte ; ressource de version vérifiée via les propriétés des
  exécutables.

## 2026-12-21 — Corrections du quatrième audit

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — optimisations des journaux non testées par la CI** :
  `ReadLog`/`ComputeLogWindowUpdate` déplacés dans `src\gui\LogIo.h` et testés
  par `tools\test_log_io.cpp` (fenêtre glissante, fichier UTF-8 300 lignes,
  gros journaux UTF-8 et UTF-16LE > 1 Mio, fichier absent), compilé en
  `build\test_log_io.exe` et exécuté par la CI.
- ⚠️ **Corrigé — journaux sans limite de taille** : `AgentLog` et `Log`
  font tourner le fichier au-delà de 2 Mio (`agent.log.old`/`payload.log.old`),
  ce qui borne l'espace disque ; vérifié avec un `payload.log` de 2,52 Mo →
  rotation en `.old` puis nouveau fichier de 0,4 Ko.
- ⚠️ **Corrigé — relecture complète du 1 Mio de queue** : `ReadLog` remonte
  désormais par blocs de 64 Kio depuis la fin et s'arrête dès qu'il y a assez
  de lignes (> 251), ne lisant que le nécessaire (plafond 1 Mio conservé).
- ⚠️ **Corrigé — code dupliqué** : clé de registre `Software\TraySlim`
  définie une seule fois dans `Lang.h` (`using trayslim::kRegSubKey`) ; lancement du
  CLI GUI factorisé dans `LaunchCli` (`RunCli`/`RunCliWait`).
- ⚠️ **Corrigé — `check_volume_icon.ps1` limité à FR/EN** : libellés par
  défaut étendus (DE/ES/IT/PT/PL/RU/JA/KO, échappés Unicode pour PowerShell
  5.1) + paramètre `-NamePattern` ; code 3 si aucun libellé ne correspond.
- ⚠️ **Corrigé — avertissement CI `actions/checkout@v4`** : passage à
  `actions/checkout@v5`.

### Tests

- `test_log_io.exe` OK ; `test_log_classifier.exe` 32 cas OK ;
  `smoke_test.ps1` 24/24 OK ; `check_volume_icon.ps1` → `VOLUME ABSENT`
  (icône masquée).
- Rotation `payload.log` vérifiée (2,52 Mo → `.old`, nouveau fichier) puis
  journaux d'origine restaurés ; CI GitHub Actions exécute build, classifieur,
  lecture des journaux et smoke test.

## 2026-12-21 — Optimisation réelle des journaux (lecture et affichage)

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — lecture complète des journaux à chaque changement** : l'ancien
  `ReadFileBytes` chargeait et décodait tout le fichier (plafond 16 Mo, au-delà
  « aucun journal »). → `ReadLog` lit uniquement la fin du fichier (1 Mio max)
  avec détection d'encodage sur l'en-tête (BOM UTF-8/UTF-16LE ou motif UTF-16LE
  brut), alignement UTF-16 et saut de la première ligne partielle ; les
  journaux de plus de 16 Mo sont désormais affichés normalement. Suppression du
  code devenu mort (`ReadFileBytes`, `DecodeText`, `DecodeUtf16`, constante
  `kMaxLogBytes`, commentaire `shortcut:`).
- ⚠️ **Corrigé — reconstruction complète des zones RichEdit dès que le journal
  dépasse 250 lignes** : le nouveau texte n'était plus un préfixe de l'ancien
  (une ligne de tête sortait), donc chaque nouvelle ligne réinsérait 250 lignes
  formatées. → `ComputeLogWindowUpdate` détecte le décalage de fenêtre glissante
  et `UpdateLogControl` supprime les lignes de tête dans le contrôle
  (`EM_LINEINDEX` + `EM_SETSEL`/`EM_REPLACESEL`) puis n'insère que le suffixe ;
  reconstruction complète réservée aux remplacements/troncatures/thèmes.

### Tests

- Journal `agent.log` synthétique de 300 lignes : 250 lignes affichées (051 à
  300) ; ajout d'une ligne → 052 à 301 sans reconstruction complète (texte du
  contrôle RichEdit vérifié).
- Journal `agent.log` UTF-8 de 23,2 Mo : 250 dernières lignes affichées, ligne
  d'erreur finale présente.
- Journal `payload.log` UTF-16LE brut de 17,9 Mo : 250 dernières lignes
  affichées, dernière ligne « Échec d'écriture registre AppliedPid (err=5) »
  présente.
- Journaux d'origine restaurés après tests ; build OK, `test_log_classifier`
  32 cas OK, `smoke_test.ps1` 24/24 OK, CI GitHub Actions verte.

## 2026-12-21 — Optimisation de la peinture et du rafraîchissement

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — statut système relu à chaque peinture** : `PaintWindow`
  appelait `ReadStatus()` (`FindWindowW`, `OpenMutex`, 4 lectures registre) à
  chaque `WM_PAINT`, y compris pendant un redimensionnement continu.
  → Statut mis en cache dans `g.status` par `Refresh()` (timer 500 ms) et
  réutilisé par la peinture.
- ⚠️ **Corrigé — double `Refresh()`** lors d'un changement de thème ou de
  langue : `RefreshTheme()`/`RefreshLanguage()` appelaient `Refresh()` puis
  l'appelant le refaisait aussitôt. → `Refresh()` retiré des deux fonctions,
  appelé une seule fois par les gestionnaires concernés.
- ⚠️ **Corrigé — allocations inutiles à chaque tick** : `SetButtonText`
  construisait huit `std::wstring` par cycle de 500 ms et `setLog` copiait
  l'ancien journal complet avant mise à jour. → `SetButtonText` compare
  directement en `wchar_t*` (`wcscmp`) ; `UpdateLogControl` lit l'ancien texte
  avant remplacement sans copie intermédiaire.

### Tests

- Build OK, `test_log_classifier.exe` 32 cas OK, `smoke_test.ps1` 24/24 OK.
- GUI : clics `Clair`, `EN`, `Auto`, `Auto` (langue) → thème/langue appliqués
  et statut revenu à `auto` ; interface relancée sans erreur.

## 2026-12-21 — Corrections du troisième audit

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — CI rouge sur chaque push** : les en-têtes C++/WinRT du SDK
  10.0.26100 (runner GitHub `windows-latest`, MSVC 14.52) échouaient avec
  `STL1011` (`<experimental/coroutine>` déprécié). → Définition
  `/D_SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS` ajoutée à la
  compilation du payload dans `build.cmd`.
- ⚠️ **Corrigé — erreur française « Échec d'écriture registre … » non
  surlignée** : le classement ne repliait que `A-Z` (le `É` majuscule restait
  inchangé). → `ClassifyLogLine` déplacé dans `src\gui\LogClassifier.h`,
  repli via `CharLowerW` (accents compris), motif `échec` ajouté.
- ⚠️ **Corrigé — couverture de tests limitée au CLI** : ajout de
  `tools\test_log_classifier.cpp` (32 cas FR/EN : erreurs, avertissements,
  lignes normales), compilé par `build.cmd` en
  `build\test_log_classifier.exe` et exécuté par la CI avant le smoke test.
- ⚠️ **Corrigé — hauteur minimale trop petite** après l'ajout des cartes
  Thème et Langue : `kMinHeight` porté de 620 à 700 DIP.
- ⚠️ **Corrigé — message trompeur si l'âge d'explorer est illisible** :
  `ProcessAgeOf` distingue `Recent` / `Old` / `Unknown` ; l'agent journalise
  « âge de l'explorer inconnu » au lieu d'affirmer « plus de 120 s ».
- ⚠️ **Corrigé — échec registre du payload jamais journalisé si `Log=0` au
  premier échec** : `logged` n'est armé que si les journaux sont actifs ; un
  échec ultérieur avec `Log=1` est bien écrit.
- ⚠️ **Corrigé — smoke test dépendant de la langue de Windows** : sur le
  runner CI anglais, `status affiche le theme clair/sombre` échouait car la
  sortie était en anglais ; les motifs acceptent désormais `clair|light` et
  `sombre|dark`.
- ⚠️ **Corrigé — documentation** : `Lang` ajouté à la liste des valeurs
  sauvegardées par `smoke_test.ps1` dans `README.md` ; limite « langue
  système non FR/EN → anglais » ajoutée dans les deux README ; nouveaux
  fichiers `LogClassifier.h` et `test_log_classifier.cpp` listés.

### Tests

- `build.cmd` OK ; `build\test_log_classifier.exe` : 32 cas OK (dont
  « Échec d'écriture registre » français et anglais).
- `tools\smoke_test.ps1` : 24/24 OK.
- Workflow GitHub Actions relancé après push : build, test classifieur et
  smoke test CLI.

## 2026-12-21 — Documentation bilingue

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — README disponible uniquement en français** : ajout de
  `README.en.md` (traduction anglaise complète : fonctionnalités, commandes,
  tableau de parité GUI/CLI, compilation, compatibilité, limites, fichiers,
  remerciements, licence) et sélecteur de langue `Français | English` en tête
  des deux fichiers.
- ⚠️ **Limite** : le `CHANGELOG.md` reste en français uniquement.

### Tests

- Relecture croisée du README français et du README anglais (mêmes commandes,
  options, clés de registre et constantes de compatibilité).

## 2026-12-21 — Multilingue français / anglais

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — application uniquement en français** : interface, CLI, agent
  et payload étaient figés en français. → Multilingue FR/EN avec réglage
  `Lang` (0 auto = langue Windows, 1 français, 2 anglais), disponible dans
  l'interface (carte « Langue » `Auto`/`FR`/`EN`) et en CLI
  (`lang auto|fr|en`, alias `francais`/`french`/`english`/`anglais`).
- ⚠️ **Limite** : les lignes déjà écrites dans `agent.log`/`payload.log`
  conservent leur langue d'origine ; seules les nouvelles lignes suivent le
  réglage. Les journaux désactivés/erreurs sont reconnus dans les deux
  langues par l'interface.
- ⚠️ **Non testé** : Windows dont la langue système n'est ni le français ni
  l'anglais (`Auto` bascule alors sur l'anglais par défaut).

### Ajouts

- `src\common\Lang.h` : lecture de `Lang`, détection de la langue Windows
  (`GetUserDefaultUILanguage`), assistant de traduction `Tr`.
- Interface : carte « Langue » avec segments `Auto`/`FR`/`EN`, titre de
  fenêtre, textes, infobulles/états et noms accessibles des contrôles
  traduits ; bascule à chaud (timer 500 ms) y compris via le CLI.
- CLI : commande `lang`, sortie `status` et messages/erreurs traduits ;
  agent et payload traduisent leurs messages de journal (l'interface colore
  les erreurs/avertissements en français et en anglais).
- README (commandes, tableau de parité GUI/CLI, clé `Lang`) et
  `tools\smoke_test.ps1` (tests `lang`, 24 vérifications) mis à jour.

### Tests

- CLI : `lang en` → `status` en anglais (`Setting : enabled (on)`), usage
  anglais ; `lang fr` → statut français ; `lang auto` → retour à la langue
  Windows ; `lang rose` → code 2 ; `smoke_test.ps1` 24/24 OK.
- GUI : bascule à chaud via CLI puis via les boutons `FR`/`EN`/`Auto` ;
  captures contrôlées en français et en anglais (textes, titre, cartes
  Thème/Langue/État/Journaux, aucun débordement à la largeur 440 DIP).
- Journaux : après `lang en`, `off`/`on --log` produisent bien
  `Enabled=0, stopping`, `(last=...)`, `Restoring the volume icon`,
  `Hiding the volume icon` dans les journaux ; retour en `auto` (français).

## 2026-12-21 — Corrections du second audit

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — redémarrage forcé d'explorer** : l'agent ne redémarre plus
  explorer que s'il a démarré depuis moins de 2 minutes (cas logon) ; sinon il
  journalise un avertissement (`restart explorer ignore...`, surligné en
  orange dans l'interface) et laisse l'utilisateur relancer explorer, sans
  fermer ses fenêtres ouvertes.
- ⚠️ **Corrigé — surveillance payload à 4 Hz permanente** : le timeout de
  `SettingsWatcherThread` reste à 250 ms uniquement tant que le hook n'est pas
  décidé, puis repasse à 2 s ; `g_hookUnsupported` est atomique et
  `MH_Initialize` en échec le positionne.
- ⚠️ **Corrigé — échecs d'écriture registre ignorés** : `WriteRegDword`
  renvoie un booléen et journalise une fois `Échec d'écriture registre ...`
  (ligne rouge dans l'interface).
- ⚠️ **Corrigé — contraste élevé ignoré** : détection `SPI_GETHIGHCONTRAST`,
  palette système (`GetSysColor`) appliquée automatiquement (fenêtre, cartes,
  accents, erreurs/avertissements, interrupteurs).
- ⚠️ **Corrigé — arguments CLI laxistes** : `on` n'accepte que `on` ou
  `on --log` ; `off`, `status`, `autostart`, `log`, `theme` refusent les
  arguments en trop (usage + code 2).
- ⚠️ **Corrigé — polling GUI même minimisée** : rafraîchissement toutes les
  2 s quand la fenêtre est minimisée, immédiat au retour à l'état normal.
- ⚠️ **Corrigé — test de fumée non résilient** : sauvegarde `Log`, `GuiTheme`
  et clé Run dans un fichier temporaire restauré au démarrage suivant en cas
  d'interruption brutale ; 3 tests d'arguments invalides ajoutés (19 au
  total) ; workflow GitHub Actions `.github\workflows\build.yml` (build +
  smoke test).
- ⚠️ **Corrigé — helpers autostart dupliqués** : la GUI appelle désormais
  `TraySlim.exe autostart on|off` via `RunCliWait` au lieu de réécrire
  la clé Run elle-même.
- ⚠️ **Corrigé — fonction morte** : `FindChildPanel` supprimée du payload.
- ⚠️ **Corrigé — `tools\make_icon.py` s'exécutait à l'import** : génération
  déplacée dans `main()` sous `if __name__ == "__main__"`.
- ⚠️ **Corrigé — `check_volume_icon.ps1` faux négatif en langue non gérée** :
  sortie dédiée `LANGUE NON PRISE EN CHARGE` (code 3) au lieu de
  `VOLUME ABSENT`.
- ⚠️ **Corrigé — documentation** : risque résiduel du hook sous loader lock
  et code 3 du script UIA ajoutés aux limites du README.

### Tests

- Build OK (`build.cmd`), `tools\smoke_test.ps1` : 19 vérifications OK.
- Vérification du thème haut contraste et de la garde de redémarrage
  d'explorer par revue de code (non testées dynamiquement avec un thème
  Contraste élevé / un explorer ancien sur cette session).

## 2026-12-21 — Corrections d'audit

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — bloc distant libéré trop tôt** (`TraySlim.cpp`) : en cas
  de timeout (5 s) du thread distant d'injection, `VirtualFreeEx` libérait le
  chemin pendant que `LoadLibraryW` pouvait encore le lire (crash explorer).
  → Libération uniquement si le thread est terminé ; sinon allocation laissée
  en place (fuite bornée).
- ⚠️ **Corrigé — hook déclaré avant validation** (`TraySlimPayload.cpp`) :
  `HookPid`/`HookEarly` étaient écrits et `g_hookDone` posé avant les contrôles
  de version/prologue et `MH_CreateHook`/`MH_EnableHook` ; en cas d'échec,
  `status` affichait « hooké oui (précoce) » et l'agent attendait 15 s.
  → Statut publié après `MH_EnableHook` réussi, `MH_RemoveHook` sur échec
  d'activation, drapeau « non prise en charge » distinct.
- ⚠️ **Corrigé — écritures registre/journal sous loader lock** : la
  notification de chargement DLL écrivait le registre et le journal.
  → Statut du hook et messages mis en file puis publiés par
  `SettingsWatcherThread` hors loader lock (réveil toutes les 250 ms).
- ⚠️ **Corrigé — icône bloquée masquée après `off`** : si le glyphe courant
  n'était plus reconnu, la restauration sortait avant de réafficher l'icône.
  → Les entrées déjà mémorisées sont restaurées même si le glyphe n'est plus
  reconnu.
- ⚠️ **Corrigé — l'interface réactivait `Log=1` à chaque ouverture** :
  `log off` était annulé par l'ouverture de la GUI. → Écriture supprimée ;
  l'interface conserve le réglage `Log` (une activation via l'interface passe
  toujours `on --log`).
- ⚠️ **Corrigé — `on` laissait un état partiel en cas d'échec** : `Enabled=1`,
  `Log` et la clé Run étaient conservés si `WriteRunEntry`/`LaunchAgent`
  échouait. → Valeurs précédentes restaurées et clé Run retirée si elle
  n'existait pas.
- ⚠️ **Corrigé — interrupteur GUI « Démarrer avec Windows » sans contrôle de
  l'agent** : la clé Run pouvait pointer vers un exécutable absent. → Même
  contrôle d'existence que le CLI ajouté dans `SetAutostart`.
- ⚠️ **Corrigé — `build.cmd` dépendait d'un chemin VS 2019 en dur** :
  détection via `vswhere.exe` (dernière installation avec outils C++ x64),
  repli sur le chemin Visual Studio 2019 Build Tools.
- ⚠️ **Corrigé — absence de tests automatisés** : ajout de
  `tools\smoke_test.ps1` (options CLI, codes d'erreur, sauvegarde/restauration
  de `Log`, `GuiTheme` et de la clé Run ; ne touche pas à `Enabled`).
- ⚠️ **Corrigé — abandon silencieux de l'agent** : ajout d'une ligne de
  journal « abandon apres 2 redemarrages » et ralentissement de la boucle
  après abandon.
- ⚠️ **Corrigé — sondage 10 Hz de l'agent** : sommeil porté à 500 ms en état
  stable (1000 ms après abandon).
- ⚠️ **Corrigé — icône de barre de titre non rechargée au changement de DPI** :
  rechargement des icônes 32/16 px et mise à jour classe/fenêtre dans
  `WM_DPICHANGED`.
- ⚠️ **Corrigé — `check_volume_icon.ps1` trop large** : filtre limité au
  bouton système Windows (`Class=SystemTray.OmniButtonCenter`,
  `AutomationId=SystemTrayIcon`) ; le nom accessible « Volume » reste sensible
  à la langue (FR/EN).
- ⚠️ **Corrigé — includes morts** : `<vector>` et `<algorithm>` retirés de
  `TraySlim.cpp`.
- ⚠️ **Limite résiduelle** : l'installation MinHook elle-même reste effectuée
  sous loader lock (nécessaire pour un hook précoce).

### Tests

- Build OK via `build.cmd` (détection `vswhere`).
- `tools\smoke_test.ps1` : 16 vérifications OK (options `theme`/`log`/
  `autostart`, `status`, codes d'erreur 2).
- Nouveau payload chargé dans un explorer neuf : `on --log` masque l'icône,
  `HookPid`/`HookEarly` publiés et journal « Hook IconView::IconView
  installé » présent ; `status` confirme hook précoce et icône masquée.
- GUI ouverte avec `Log=0` : `Log` reste à 0 et bandeau « Journaux désactivés
  (Log=0) » affiché ; `log on` rétablit l'affichage.
- Déplacement GUI vers l'écran secondaire (96 DPI) puis retour (120 DPI) :
  redimensionnement et icônes rechargés sans erreur.

## 2026-12-21 — Optimisation du rafraîchissement des journaux

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — lectures inutiles des journaux toutes les 500 ms** :
  l'interface relisait et décodait intégralement `agent.log` et
  `payload.log` (jusqu'à 16 Mo chacun) à chaque tick, même sans nouveau
  contenu. → Vérification préalable de la taille et de la date de modification
  (`GetFileAttributesExW`) ; le contenu n'est relu et mis en cache que si le
  fichier a changé.
- ⚠️ **Corrigé — reconstruction complète des zones RichEdit** à chaque
  nouvelle ligne (jusqu'à 250 lignes réinsérées avec formatage). → Quand le
  nouveau texte prolonge l'ancien (cas courant d'un ajout en fin de journal),
  seul le suffixe est inséré et formaté ; reconstruction complète uniquement
  en cas de troncature, remplacement ou changement de thème (recoloriage à
  partir du texte en cache, sans relecture des fichiers).

### Tests

- Lignes d'erreur/avertissement ajoutées à `agent.log` : apparition
  immédiate et formatée (rouge) en n'insérant que le suffixe ; restauration
  du fichier → reconstruction correcte.
- Passage en thème clair via le CLI avec texte en cache → journaux
  entièrement recolorés sans relire les fichiers ; retour `Auto`.

## 2026-12-21 — Toutes les options en ligne de commande

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — options de l'interface indisponibles en CLI** : le démarrage
  automatique séparé, les journaux et le thème ne pouvaient pas être réglés
  sans passer par l'interface ou le registre. → Commandes `autostart on|off`,
  `log on|off` et `theme auto|light|dark` (alias `clair`/`sombre`), et
  `status` complété (démarrage auto, journaux, thème).
- ⚠️ **Corrigé — `on` réinitialisait `Log=0`** même si les journaux venaient
  d'être activés par `log on`. → `on` ne modifie plus `Log`, sauf `--log` qui
  l'active.
- ⚠️ **Limite** : l'interface graphique réactive `Log=1` à son ouverture ;
  un `log off` effectué avant doit être refait après ouverture de l'interface
  si l'on veut garder les journaux désactivés.
- ⚠️ **Limite** : `autostart on` exige que `TraySlimAgent.exe` soit
  présent à côté du CLI.

### Ajouts

- `TraySlim.exe autostart on|off` : pilote uniquement
  `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\TraySlim`.
- `TraySlim.exe log on|off` : écrit `Log` (pris en compte à chaud par
  l'agent et le payload).
- `TraySlim.exe theme auto|light|dark` : écrit `GuiTheme` (0/1/2),
  pris en compte à chaud par l'interface ouverte.
- `status` affiche désormais : démarrage auto, journaux, thème.
- L'interface répercute à chaud `autostart` changé en CLI (resynchronisation
  de l'interrupteur quand aucune opération `on`/`off` n'est en cours) et
  « Journaux désactivés (Log=0) » quand `Log` change.

### Tests

- `autostart off` → clé Run supprimée, `status` et interrupteur GUI
  désactivés ; `autostart on` → clé Run recréée, les deux réactivés.
- `log off` → `status` `Log=0`, bandeau « Journaux désactivés » dans
  l'interface ; `log on` → `Log=1`, bandeau retiré.
- `theme light` / `theme dark` / `theme auto` → thème appliqué à chaud dans
  l'interface ouverte et reflété par `status`.
- `on` sans `--log` conserve `Log=1` déjà activé ; `on --log` l'active.
- Arguments invalides (`theme rose`, `log peut-être`, commande inconnue) :
  message d'usage et code de sortie 2.

## 2026-12-21 — Suppression du scintillement au redimensionnement

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — scintillement des interrupteurs/boutons/journaux** lors
  d'un redimensionnement continu (script AHK, glisser de bord) : chaque
  `WM_SIZE` déplaçait les 7 contrôles un par un avec `MoveWindow(..., TRUE)`
  (repeinture immédiate de chacun) puis repeignait la fenêtre, et les boutons
  owner-draw laissaient le fond système s'afficher avant `WM_DRAWITEM`.
  → Déplacement groupé `BeginDeferWindowPos`/`DeferWindowPos` avec
  `SWP_NOREDRAW`, puis une seule invalidation
  `RedrawWindow(RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE)` ; les cinq
  boutons owner-draw sont sous-classés pour renvoyer 1 à `WM_ERASEBKGND`
  (plus de fond clair système avant le dessin).

### Tests

- Rafale de 9 redimensionnements rapprochés (650×800 à 820×1000 px) :
  mise en page finale correcte (capture contrôlée), interrupteurs et segments
  de thème toujours cliquables (clic `Clair` puis `Auto` → `GuiTheme=1` puis
  `0`), journaux et barres de défilement intacts.

## 2026-12-21 — Thème clair/sombre et couleur d'accentuation système

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — thème unique figé** : l'interface n'avait qu'une palette
  claire et un accent bleu fixe `#0067C0`, sans suivi du réglage Windows.
  → Palettes claire et sombre complètes, mode `Auto` (réglage Windows
  `AppsUseLightTheme`) ou choix manuel `Clair`/`Sombre` mémorisé
  (`GuiTheme`), mise à jour à chaud (`WM_SETTINGCHANGE` « ImmersiveColorSet »
  + vérification toutes les 500 ms).
- ⚠️ **Corrigé — barre de titre figée (ne suivait pas le thème)** :
  `GetModuleHandleW(L"dwmapi.dll")` renvoyait `NULL` (DLL non chargée dans le
  processus), donc `DwmSetWindowAttribute` n'était jamais appelé — ni pour la
  barre de titre, ni pour les coins arrondis. → chargement explicite via
  `LoadLibraryW` dans `SetDwmAttribute`, barre de titre sombre/clair mise à
  jour à chaud dans les deux sens (`DWMWA_USE_IMMERSIVE_DARK_MODE`).
- ⚠️ **Corrigé — interrupteurs non repeints à la volée** : lors d'un
  changement de thème système/auto ou d'accent sans clic sur un contrôle,
  les boutons owner-draw (interrupteurs, segments de thème) pouvaient garder
  leurs anciennes couleurs ; `RefreshTheme` les invalide désormais
  explicitement (`g.toggle`, `g.autostart`, segments).
- ⚠️ **Corrigé — barres de défilement RichEdit blanches en thème sombre**
  (repéré à la première capture) : `SetWindowTheme(..., "DarkMode_Explorer")`
  appliqué aux zones de journaux en thème sombre, `Explorer` en thème clair.
- ⚠️ **Corrigé — accent non repris du système** : lecture de
  `HKCU\...\Explorer\Accent\AccentColorMenu` (repli `ColorizationColor` du
  DWM, sinon `#0067C0`), éclairci de 22 % en thème sombre pour la lisibilité
  et appliqué aux interrupteurs, au segment sélectionné, au focus et à
  l'indicateur d'opération.
- ⚠️ **Limite** : l'icône de barre de titre n'est toujours pas rechargée lors
  d'un changement de thème/DPI (cosmétique).
- ❌ **Non testé via l'UI Windows** : les bascules système ont été simulées
  en modifiant temporairement `AppsUseLightTheme` et `AccentColorMenu` dans le
  registre (valeurs d'origine restaurées et contrôlées), pas via les
  Paramètres Windows.

### Ajouts

- Carte « Thème » avec contrôle segmenté `Auto` | `Clair` | `Sombre` et
  sous-titre indiquant le mode effectif ; couleur de texte sur accent
  choisie selon la luminance (blanc ou foncé).
- Journaux d'erreurs/avertissements recolorés pour les deux thèmes (texte
  clair sur fond sombre en mode sombre), zones Agent/Payload adaptées
  (bleu nuit / violet nuit).

### Tests

- Mode `Auto` sur système sombre (`AppsUseLightTheme=0`) : capture sombre
  conforme (accent violet, barres de défilement sombres) ; passage temporaire
  de `AppsUseLightTheme` à `1` → bascule clair à chaud ; retour à `0` →
  sombre.
- Clic `Clair` (`GuiTheme=1`) → thème clair, barre de titre claire ; clic
  `Sombre`/`Auto` (`GuiTheme=0`) → thème sombre à chaud, barre de titre
  sombre ; fermeture/réouverture → reste sur le thème choisi.
- Comparaison pixel à pixel entre bascule à chaud et lancement direct (clair
  et sombre) : seuls les pixels du curseur de focus sur le segment de thème
  diffèrent (≈ 230 px), aucun élément resté dans l'ancien thème.
- Accent temporaire bleu (`AccentColorMenu=0xFFD47800`) → interrupteurs et
  segment sélectionné bleus ; restauration de la valeur d'origine → accent
  violet rétabli.
- Erreur et avertissement injectés dans `agent.log` en thème sombre :
  contraste vérifié sur capture, journaux d'origine restaurés.

## 2026-12-21 — Mise en évidence des erreurs dans les journaux

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — erreurs noyées dans les journaux** : les journaux affichés
  dans l'interface étaient en texte uniforme ; un échec d'injection
  (`-> echec`), un hook impossible (`MH_CreateHook a échoué`,
  `SystemTray.dll non prise en charge`, `Prologue inattendu`) ou un élément
  XAML introuvable ne ressortait pas. → Les zones de journaux passent en
  **RichEdit** (`msftedit.dll`) :
  - **Erreurs** : rouge gras sur fond rosé (`injection ... -> echec`,
    `échou`, `non prise en charge`, `prologue inattendu`, `introuvable`,
    redémarrage avec `noHook=1` ou `timeout=1`).
  - **Avertissements** : orange foncé gras sur fond ambré (`restart explorer`
    pour hook tardif, `WrapGrid non géré`, `enfant non géré`,
    `pas d'ItemsControl`).
  - Repli automatique en `EDIT` texte brut si `msftedit.dll` est absent.
- ⚠️ **Limite** : une panne silencieuse sans ligne de journal (agent arrêté,
  explorateur sans payload) reste visible uniquement dans la grille d'état
  (`Agent : Arrêté`, `Icône Volume : Visible`), pas dans les journaux.

### Ajouts

- Classification des lignes (`ClassifyLogLine`) et rendu coloré par ligne
  dans les deux zones Agent et Payload, fond de contrôle conservé, sélection
  et copie toujours possibles (lecture seule).

### Tests

- Lignes d'erreur/avertissement de test ajoutées aux journaux réels (échec
  d'injection, redémarrages `lateHook`/`noHook`, DLL non prise en charge,
  élément introuvable, `MH_CreateHook a échoué`, `WrapGrid non géré`) :
  capture contrôlée, couleurs et lisibilité conformes ; journaux d'origine
  restaurés → retour au style normal.
- Déplacement sur l'écran secondaire (96 DPI) puis retour au principal
  (120 DPI) : journaux RichEdit correctement remis à l'échelle.

## 2026-12-21 — Interface : finitions, mémoire et DPI par écran

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — DPI mixte non géré** : l'interface n'était que « system DPI
  aware » et ne traitait pas `WM_DPICHANGED` (texte flou ou taille figée en
  changeant d'écran, taille/position mémorisées avec un mauvais facteur).
  → Passage en conscience **par moniteur v2**, recréation des polices et
  redimensionnement sur le rectangle suggéré.
- ⚠️ **Corrigé — position mémorisée en coordonnées logiques** : incorrecte
  avec deux écrans de DPI différents. → Position en **pixels physiques**
  (`GuiX`/`GuiY`), taille en unités 96 DPI du moniteur
  (`GuiWidth`/`GuiHeight`).
- ⚠️ **Corrigé — écran absent à la réouverture** : une position sur un écran
  débranché pouvait placer la fenêtre hors champ. → `MonitorFromPoint(...,
  MONITOR_DEFAULTTONEAREST)`, DPI et zone de travail du moniteur le plus
  proche, recadrage de la position et de la taille.
- ⚠️ **Corrigé — fenêtre trop large / zones vides** : largeur par défaut
  ramenée à 440 DIP (550 px à 125 %), marges réduites de moitié,
  interrupteurs 48×32, cartes resserrées, état en grille 3 × 2.
- ⚠️ **Corrigé — en-tête en doublon** : icône et titre internes redondants
  avec la barre de titre, supprimés.
- ⚠️ **Corrigé — journaux peu lisibles** : un seul bloc mélangeait
  `agent.log` et `payload.log`. → Deux zones distinctes et colorées (Agent en
  bleu, Payload en violet), chacune avec son défilement automatique.
- ⚠️ **Corrigé — position oubliée** : seule la taille était mémorisée. →
  Position et taille restaurées à l'identique, sur l'écran d'origine.

### Ajouts

- Mémorisation de la position et de la taille de la fenêtre
  (`HKCU\Software\TraySlim\GuiX`, `GuiY`, `GuiWidth`, `GuiHeight`).
- Support des deux écrans (principal 2560×1600 à 125 %, secondaire 1920×1080
  à 100 %) : redimensionnement automatique 550×975 ↔ 440×780, taille logique
  conservée (600×800 en 100 % → 750×1000 en 125 %).
- Recadrage dans la zone de travail si la position ou la taille dépasse
  l'écran restant.

### Tests

- Déplacement écran principal ↔ secondaire, redimensionnement, fermeture,
  réouverture sur l'écran d'origine, position hors écran, taille géante,
  valeurs effacées : OK, captures d'écran contrôlées aux deux échelles.
- Icône Volume toujours masquée (`VOLUME ABSENT`) et interface laissée ouverte
  sur l'écran principal.

## 2026-12-21 — Interface graphique (Win32 puis GDI+)

### ⚠️ Erreurs et problèmes

- ⚠️ **Corrigé — `build.cmd` : `/DAGENT` perdu** sur la ligne de compilation
  de `TraySlimAgent.exe` : l'agent était compilé comme le CLI (sous-
  système console au lieu de fenêtre). → Option restaurée.
- ⚠️ **Corrigé — `Log` non pris en compte à chaud** par le payload : il fallait
  redémarrer explorer. → `g_logEnabled` passé en `std::atomic<bool>` et relu
  dans `SettingsWatcherThread`.
- ⚠️ **Corrigé — journaux illisibles dans l'interface** : `agent.log` est en
  UTF-8 avec BOM, `payload.log` en UTF-16LE sans BOM. → Décodage adapté
  (détection BOM/motif UTF-16, repli UTF-8), conversion des fins de ligne.
- ⚠️ **Corrigé — `TraySlim.exe on`/`off` écrasaient la clé Run** :
  l'interface rétablit le choix de l'utilisateur après chaque opération.
- ⚠️ **Corrigé — manifeste `.manifest` parasite** : manifeste Common Controls
  embarqué via `/MANIFEST:EMBED`.

### Ajouts

- `TraySlimGui.exe` : activer/désactiver, état détaillé, « Démarrer avec
  Windows », journaux ; réutilise `TraySlim.exe on --log` / `off`.
- Refonte GDI+ : cartes arrondies, interrupteurs dessinés, grille d'état,
  journaux séparés, coins arrondis Windows 11, icône de l'application.
- Icône multi-tailles (`src\TraySlim.ico`) intégrée aux trois exécutables.

### Tests

- Clics programmatiques sur les interrupteurs, contrôle de la clé Run, UIA
  (`VOLUME ABSENT` / `VOLUME VISIBLE`), captures `PrintWindow`.

## 2026-12-21 — Version initiale (CLI + agent + payload)

### ⚠️ Erreurs et problèmes

- ⚠️ **Limite de version** : dépend de `SystemTray.dll` 2610.23000.0
  (`TimeDateStamp` `0x6ADBF8AA`, `SizeOfImage` `0x204000`, RVA du constructeur
  `IconView::IconView(void)` `0x3AE28`, prologue vérifié). En cas de mise à
  jour Windows, le hook refuse de s'installer sans crash.
- ⚠️ **Injection tardive** : si le payload arrive après le chargement de
  `SystemTray.dll`, l'agent redémarre explorer (max 2 fois, espacées de 8 s)
  pour injecter tôt (`HookEarly=1`).
- ⚠️ **Risque antivirus/EDR** signalé dès la conception.

### Ajouts

- `TraySlim.exe` : `on [--log]`, `off`, `status` (HKCU uniquement, sans
  élévation).
- `TraySlimAgent.exe` : agent résident, réinjection dans tout nouvel
  explorer, démarrage automatique via `HKCU\...\Run`.
- `TraySlimPayload.dll` : hook MinHook 1.3.3 sur
  `winrt::SystemTray::implementation::IconView::IconView(void)`, masquage du
  `TextIconContent` Volume et recalcul du panneau `ControlCenterButton`
  (adapté du mod Windhawk « taskbar-tray-system-icon-tweaks », GPL-3.0).
- Build `build.cmd`, licence GPL-3.0-or-later, MinHook BSD 2-Clause, en-têtes
  SPDX, `tools\check_volume_icon.ps1`, `tools\make_icon.py`, README.

### Tests

- `on` sur explorer neuf : 4,9 s ; `off` : ~0,14 s ; cycles répétés : ~0,14 s ;
  réinjection après redémarrage manuel d'explorer : ~3 s ; simulation clé Run :
  4,5 s ; stabilité > 2 min ; UIA et captures d'écran confirmées.
