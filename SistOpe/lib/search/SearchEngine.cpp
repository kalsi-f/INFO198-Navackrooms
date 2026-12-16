#include "search/SearchEngine.h"

#include <algorithm>
#include <cstdio>
#include <fstream>

using namespace std;

bool SearchEngine::load(const string& indexPath, const string& mapPath, string& error) {
    index.clear();
    bookNames.clear();

    // 1. Mapa de libros: "1;ARoomWithAView.txt"
    ifstream mapFile(mapPath);
    if (!mapFile.is_open()) { error = "no se pudo abrir el mapa de libros '" + mapPath + "'"; return false; }

    string line;
    int lineNo = 0;
    while (getline(mapFile, line)) {
        lineNo++;
        if (line.empty()) continue;
        size_t sep = line.find(';');
        try {
            if (sep == string::npos) throw 0;
            // Nombre real: el nombre del archivo sin ".txt" (ni espacios sobrantes)
            string name = line.substr(sep + 1);
            while (!name.empty() && name.back() == ' ') name.pop_back();
            if (name.size() > 4 && name.compare(name.size() - 4, 4, ".txt") == 0) name.resize(name.size() - 4);
            bookNames[stoi(line.substr(0, sep))] = name;
        }
        catch (...) {
            error = "linea " + to_string(lineNo) + " invalida en '" + mapPath + "' (se espera id;nombre)";
            return false;
        }
    }

    // 2. Indice: "anillo;(1,15);(2,8);(3,2)"
    ifstream indexFile(indexPath);
    if (!indexFile.is_open()) { error = "no se pudo abrir el indice '" + indexPath + "'"; return false; }

    lineNo = 0;
    while (getline(indexFile, line)) {
        lineNo++;
        if (line.empty()) continue;
        size_t sep = line.find(';');
        if (sep == string::npos || sep == 0) {
            error = "linea " + to_string(lineNo) + " invalida en '" + indexPath + "'";
            return false;
        }

        vector<pair<int, int>>& postings = index[line.substr(0, sep)];
        size_t pos = sep;
        while ((pos = line.find('(', pos)) != string::npos) {
            int id, count;
            if (sscanf(line.c_str() + pos, "(%d,%d)", &id, &count) != 2) {
                error = "linea " + to_string(lineNo) + " invalida en '" + indexPath + "'";
                return false;
            }
            postings.push_back({id, count});
            pos++;
        }
    }

    if (index.empty()) { error = "el indice '" + indexPath + "' no tiene palabras"; return false; }
    return true;
}

vector<SearchResult> SearchEngine::search(const vector<string>& words, int topk) const {
    // Acumulamos el score de cada libro que contenga al menos una palabra
    unordered_map<int, long> scores;
    for (const string& word : words) {
        auto it = index.find(word);
        if (it == index.end()) continue;  // palabra que no esta en ningun libro: aporta 0
        for (const auto& [bookId, count] : it->second) scores[bookId] += count;
    }

    vector<SearchResult> results;
    for (const auto& [bookId, score] : scores) {
        auto name = bookNames.find(bookId);
        results.push_back({bookId, name != bookNames.end() ? name->second : "libro " + to_string(bookId), score});
    }

    auto better = [](const SearchResult& a, const SearchResult& b) {
        return a.score != b.score ? a.score > b.score : a.bookId < b.bookId;
    };

    // TOPK: partial_sort deja ordenados solo los K primeros (no hace falta ordenar todo)
    size_t k = min(results.size(), (size_t)topk);
    partial_sort(results.begin(), results.begin() + k, results.end(), better);
    results.resize(k);
    return results;
}
