# File Explorer Pro

File Explorer Pro est un explorateur de fichiers Windows natif écrit en **C++20**. L’application utilise l’API Win32, Direct2D, DirectWrite et WIC ; elle ne dépend ni d’Electron, ni de WinUI, ni d’UWP.

> **État de validation :** le cœur C++20 et ses tests sont compilés avec MinGW dans l’environnement de développement. L’interface MSVC et le MSI ne peuvent pas être produits ici, car Visual Studio/MSVC et WiX ne sont pas installés. Le workflow GitHub Actions est fourni pour effectuer cette validation sur `windows-latest`. Aucun MSI n’est annoncé comme généré tant que ce build n’a pas abouti.

## Fonctionnalités implémentées

- Navigation multi-onglets, historique arrière/avant, duplication, renommage et restauration des onglets.
- Listage Unicode des dossiers, métadonnées, création, renommage, copie, déplacement, suppression et ouverture via le système Windows.
- Vue détails, liste, compacte et grilles d’icônes, tri et sélection multiple dans l’interface native.
- Favoris persistants, catégories, historique de navigation/recherches/opérations et espaces de travail dans le schéma SQLite.
- Recherche récursive par nom ou contenu, filtres de type/extension/taille et annulation.
- Aperçu texte, dimensions d’images via WIC, métadonnées et vignettes ; les formats non pris en charge reçoivent une fiche descriptive.
- Statistiques réelles du stockage, lecture des lecteurs Windows et détection de doublons par taille puis SHA-256.
- Classement par règles avec **simulation sans modification**, confirmation et absence de suppression automatique.
- Gestionnaire d’opérations avec progression, annulation et politiques de conflits.
- Paramètres JSON persistants et base SQLite locale dans `%LOCALAPPDATA%\FileExplorerPro`.

## Arborescence

```text
FileExplorerPro/
├── CMakeLists.txt
├── include/fileexplorerpro/   # interfaces des modules
├── src/                       # core, UI Win32 et modules fonctionnels
├── tests/core_tests.cpp
├── third_party/               # SQLite amalgamation et nlohmann/json
├── config/settings.json
├── database/schema.sql
├── installer/Product.wxs
├── .github/workflows/build-msi.yml
├── colab/FileExplorerPro.ipynb
├── scripts/build-and-package.ps1
└── docs/
```

## Compilation Windows avec MSVC

Ouvrir un **Developer Command Prompt for VS 2022**, puis depuis la racine :

```bat
cmake -S . -B build -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

La cible `FileExplorerPro` produit `FileExplorerPro.exe`. Sans MSVC sous Windows, CMake produit plutôt `FileExplorerPro.Core`, un diagnostic en ligne de commande du cœur ; ce n’est pas l’application graphique.

## MSI WiX

Avec WiX Toolset v3 (`candle` et `light`) sur le `PATH` :

```powershell
powershell -ExecutionPolicy Bypass -File scripts/build-and-package.ps1
```

Le paquet installiert dans `C:\Program Files\File Explorer Pro`, crée le raccourci du menu Démarrer et propose un raccourci Bureau optionnel. Les données utilisateur ne sont pas placées dans Program Files et sont préservées lors d’une désinstallation standard.

Le workflow [.github/workflows/build-msi.yml](.github/workflows/build-msi.yml) compile, teste et publie `FileExplorerPro-Setup-x64.msi` comme artefact GitHub Actions.

## Notebook Google Colab

`colab/FileExplorerPro.ipynb` génère l’arborescence et les sources du projet, récupère les dépendances SQLite/JSON, vérifie les fichiers indispensables et crée une archive ZIP téléchargeable. Colab ne compile pas Win32 sous Linux ; la compilation et le MSI sont réservés à Windows.

## Documentation

- [Compilation](docs/BUILD.md)
- [Installation](docs/INSTALL.md)
- [Fonctionnalités et limites](docs/FEATURES.md)
