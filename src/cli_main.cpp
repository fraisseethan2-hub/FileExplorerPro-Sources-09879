#include "fileexplorerpro/database.h"
#include "fileexplorerpro/duplicates.h"
#include "fileexplorerpro/filesystem.h"
#include "fileexplorerpro/search.h"
#include "fileexplorerpro/statistics.h"

#include <iostream>
#include <string>

namespace {

void usage() {
    std::cout << "FileExplorerPro.Core — diagnostic du cœur\n"
              << "Usage:\n"
              << "  FileExplorerPro.Core list <dossier>\n"
              << "  FileExplorerPro.Core search <racine> <texte>\n"
              << "  FileExplorerPro.Core stats <dossier>\n"
              << "  FileExplorerPro.Core duplicates <dossier>\n"
              << "  FileExplorerPro.Core db <fichier.sqlite>\n";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        usage();
        return 2;
    }
    const std::string command = argv[1];
    try {
        if (command == "list" && argc == 3) {
            const auto listing = fep::list_directory(argv[2]);
            for (const auto& entry : listing.entries)
                std::cout << (entry.is_directory ? "D  " : "F  ")
                          << entry.name << (entry.is_directory ? "" : "  " + std::to_string(entry.size)) << '\n';
            return 0;
        }
        if (command == "search" && argc == 4) {
            fep::SearchOptions options;
            options.root = argv[2];
            options.query = argv[3];
            const auto results = fep::SearchEngine{}.search(options);
            for (const auto& entry : results) std::cout << entry.path.string() << '\n';
            std::cout << results.size() << " résultat(s)\n";
            return 0;
        }
        if (command == "stats" && argc == 3) {
            const auto stats = fep::StatisticsAnalyzer{}.analyze(argv[2]);
            std::cout << "Fichiers: " << stats.files << "\nDossiers: " << stats.directories
                      << "\nOctets: " << stats.total_bytes << "\nTerminé: " << (stats.completed ? "oui" : "non") << '\n';
            return stats.completed ? 0 : 1;
        }
        if (command == "duplicates" && argc == 3) {
            std::string error;
            const auto groups = fep::DuplicateFinder{}.find(argv[2], {}, nullptr, &error);
            for (const auto& group : groups) {
                std::cout << group.hash << "  " << group.size << " octet(s)\n";
                for (const auto& file : group.files) std::cout << "  " << file.path.string() << '\n';
            }
            return error.empty() ? 0 : 1;
        }
        if (command == "db" && argc == 3) {
            fep::Database database(argv[2]);
            std::string error;
            if (!database.open(error)) {
                std::cerr << error << '\n';
                return 1;
            }
            std::cout << "Base SQLite initialisée: " << argv[2] << '\n';
            return 0;
        }
        usage();
        return 2;
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
