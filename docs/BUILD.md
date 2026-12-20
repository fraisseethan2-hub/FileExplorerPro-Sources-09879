# Compilation de File Explorer Pro

## Prérequis

| Outil | Version | Rôle |
|---|---|---|
| Windows | 10/11 x64 | Système cible |
| Visual Studio 2022 (MSVC) | 17.x | Compilateur C++20 |
| Windows 10/11 SDK | récent | Direct2D, DirectWrite, WIC |
| CMake | ≥ 3.21 | Génération du projet |
| Git | toute | Récupération du code |
| WiX Toolset v3 | 3.x | Packaging MSI |

SQLite 3.45.1 et nlohmann/json 3.11.3 sont fournis dans `third_party/`.

## Compilation MSVC

Depuis un **Developer Command Prompt for VS 2022**, à la racine du dépôt :

```bat
cmake -S . -B build -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

- L’exécutable graphique est `build/Release/FileExplorerPro.exe` avec le générateur Visual Studio.
- Sans MSVC sous Windows, la cible `FileExplorerPro.Core` est un diagnostic du cœur, pas l’interface graphique.
- Les runtimes MinGW sont liés statiquement pour les exécutables de diagnostic.

## MSI manuel

```powershell
powershell -ExecutionPolicy Bypass -File scripts/build-and-package.ps1
```

Ou manuellement :

```bat
mkdir installer\files
copy build\Release\FileExplorerPro.exe installer\files\
mkdir build\wix
candle installer\Product.wxs -out build\wix\
light build\wix\Product.wixobj -out FileExplorerPro-Setup-x64.msi
```

Le source de l’exécutable peut être surchargé avec `-dExeSource="C:\chemin\vers\FileExplorerPro.exe"`. Le WXS intègre également `config/settings.json`, `database/schema.sql` et les thèmes.

## Intégration continue

[.github/workflows/build-msi.yml](../.github/workflows/build-msi.yml) utilise `windows-latest`, MSVC, CMake, CTest et WiX Toolset v3. Il publie `FileExplorerPro-Setup-x64.msi` comme artefact. Le workflow doit aboutir avant de considérer le livrable MSI comme validé.
