#ifndef FIFO_CACHE_H
#define FIFO_CACHE_H

#include <deque>
#include <string>
#include <unordered_map>

using namespace std;

// Lo que se guarda por cada consulta: la respuesta del motor (arreglo JSON) y cuantos libros trae.
struct CachedAnswer {
    string respuesta;    // ej: [{"libro":"El hobbit","score":12}, ...]
    int resultados = 0;
};

// Cache con capacidad fija y reemplazo FIFO (First In, First Out):
// cuando esta llena, se elimina la consulta que ENTRO primero, aunque se haya usado recien.
//   - 'entries' (tabla hash) responde en O(1) si una consulta esta guardada.
//   - 'order'   (cola) recuerda el orden de llegada para saber a quien sacar.
class FifoCache {
public:
    explicit FifoCache(size_t capacity) : capacity(capacity) {}

    // HIT: copia la respuesta en 'out' y devuelve true. MISS: false.
    // En FIFO un HIT NO cambia el orden (en LRU si lo cambiaria).
    bool get(const string& query, CachedAnswer& out) const;

    // Guarda una respuesta nueva. Si la cache esta llena, primero expulsa la mas antigua.
    // Devuelve la consulta expulsada, o "" si no hubo que expulsar.
    string put(const string& query, const CachedAnswer& answer);

    size_t size() const { return entries.size(); }

private:
    size_t capacity;
    unordered_map<string, CachedAnswer> entries;
    deque<string> order;  // front = la mas antigua
};

#endif
