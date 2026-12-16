#ifndef SEARCH_ENGINE_H
#define SEARCH_ENGINE_H

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace std;

struct SearchResult {
    int bookId;
    string bookName;
    long score;
};

// Indice invertido cargado en memoria + mapa id -> nombre real del libro.
class SearchEngine {
public:
    // Carga el .idx (palabra;(id,veces);(id,veces)...) y el .map (id;nombre).
    // Devuelve false y deja el motivo en 'error' si algun archivo no se puede usar.
    bool load(const string& indexPath, const string& mapPath, string& error);

    // Score = suma de apariciones de las palabras consultadas en cada libro.
    // Devuelve los 'topk' libros de mayor score, de mayor a menor (empate: menor id primero).
    vector<SearchResult> search(const vector<string>& words, int topk) const;

    size_t wordCount() const { return index.size(); }
    size_t bookCount() const { return bookNames.size(); }

private:
    unordered_map<string, vector<pair<int, int>>> index;  // palabra -> [(id libro, veces)]
    unordered_map<int, string> bookNames;                  // id libro -> nombre
};

#endif
