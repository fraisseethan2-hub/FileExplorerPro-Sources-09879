# Installation de File Explorer Pro

## Depuis le package MSI (recommandé)

1. Récupérer `FileExplorerPro-Setup-x64.msi` (artefact GitHub Actions ou build local).
2. Lancer l'installateur — des **droits administrateur** sont requis (installation **par machine**).
3. L'application est installée dans `C:\Program Files\File Explorer Pro` :
   - `FileExplorerPro.exe`
   - `settings.json` (configuration par défaut)
   - `schema.sql` (schéma SQLite)
   - `resources\themes\` (thèmes clair / sombre)
4. Un raccourci **File Explorer Pro** est créé dans le menu Démarrer.

L'installateur vérifie que le système est en **x64** (`VersionNT64`) et bloque l'installation sinon.

### Raccourci bureau (optionnel)

Par défaut, aucun raccourci n'est créé sur le bureau. Pour l'inclure lors de l'installation :

```bash
msiexec /i FileExplorerPro-Setup-x64.msi INSTALLDESKTOPSHORTCUT=1
```

## Données utilisateur

Les données propres à l'utilisateur (base SQLite, favoris, tags, historique, paramètres modifiés) sont stockées dans :

```
%LOCALAPPDATA%\FileExplorerPro\
```

Elles sont **strictement séparées** du dossier d'installation (`C:\Program Files`) et sont **préservées** lors d'une mise à jour ou d'une désinstallation du produit. L'installateur ne crée, ne modifie et ne supprime jamais ce dossier.

## Désinstallation

Panneau de configuration → Programmes → **File Explorer Pro** → Désinstaller.

Le dossier `%LOCALAPPDATA%\FileExplorerPro` n'est **pas** supprimé par la désinstallation ; supprimez-le manuellement si vous le souhaitez.

## Installation depuis les sources

Suivre [BUILD.md](BUILD.md) pour compiler, puis lancer `build\Release\FileExplorerPro.exe` (les assets sont copiés à côté de l'exécutable).
