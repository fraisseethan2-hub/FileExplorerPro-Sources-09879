# Fonctionnalités de File Explorer Pro

> Cette page décrit les modules présents dans le code. La validation graphique MSVC et la génération du MSI restent à effectuer sur un runner Windows.

## Navigation et fichiers

- Onglets avec chemin, titre, mode d’affichage et historique propres.
- Ouverture, création de dossier/fichier, renommage, copie, déplacement, suppression et propriétés.
- Listage Unicode et métadonnées issues du système de fichiers.
- Vues details, liste, compacte, galerie et grilles d’icônes dans le panneau Win32/Direct2D.

## Données locales

La base SQLite est initialisée depuis `database/schema.sql` et par le code de migration `Database::initialize`. Elle contient notamment `Favorites`, `FavoriteGroups`, `SearchHistory`, `NavigationHistory`, `Workspace`, `WorkspaceTabs`, `ClassificationRules`, `ClassificationHistory`, `IndexedLocations`, `FileMetadataCache`, `UserSettings` et `OperationHistory`.

Les paramètres JSON sont sauvegardés dans le répertoire LocalAppData de l’utilisateur. Les favoris, recherches, navigations et opérations sont persistés avec des requêtes SQLite paramétrées et des transactions lorsque nécessaire.

## Recherche et analyse

- Recherche recursive par nom ou contenu texte, avec filtres et limite de résultats.
- Statistiques : fichiers, dossiers, octets, extensions, types, dossiers, plus gros fichiers et fichiers récents.
- Lecteurs Windows : type, capacité, espace libre et système de fichiers.
- Doublons : regroupement par taille puis empreinte SHA-256 complète ; aucune suppression automatique.

## Aperçu et organisation

- Texte, JSON/XML/CSV et formats texte courants ; images via WIC ; métadonnées générales.
- Les formats non pris en charge reçoivent une fiche descriptive, pas un aperçu fictif.
- Règles de classement par extension avec priorité et simulation. Le mode simulation ne crée ni dossier ni fichier.
- Opérations avec progression, annulation, historique et politiques `Ask`, `Replace`, `Ignore`, `Rename`.

## Interface et personnalisation

- Fenêtre Win32 Unicode, menu, barre d’outils, onglets, adresse, recherche, favoris/lecteurs, aperçu et statut.
- Rendu Direct2D et typographie DirectWrite, icônes Shell et vignettes WIC.
- Thèmes clair, sombre et système ; paramètres JSON persistants.

## Limites connues

- Les analyses volumineuses sont actuellement synchrones dans l’interface ; un worker en arrière-plan reste à optimiser.
- Le presse-papiers interne transporte les chemins pendant l’utilisation de l’application ; il ne remplace pas encore un `CF_HDROP` Windows global.
- Le rendu PDF et les métadonnées audio/vidéo avancées dépendent de composants Windows additionnels ; une fiche descriptive est affichée si l’aperçu n’est pas disponible.
- Le MSI n’est pas généré dans l’environnement de développement actuel.
