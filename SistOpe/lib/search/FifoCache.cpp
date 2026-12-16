#include "search/FifoCache.h"

using namespace std;

bool FifoCache::get(const string& query, CachedAnswer& out) const {
    auto it = entries.find(query);
    if (it == entries.end()) return false;
    out = it->second;
    return true;
}

string FifoCache::put(const string& query, const CachedAnswer& answer) {
    // Ya estaba (no deberia pasar: solo se guarda tras un MISS). Se actualiza sin cambiar el orden.
    auto it = entries.find(query);
    if (it != entries.end()) {
        it->second = answer;
        return "";
    }

    string evicted;
    // Nunca superar la capacidad: si esta llena, sale la primera que entro
    if (entries.size() >= capacity) {
        evicted = order.front();
        order.pop_front();
        entries.erase(evicted);
    }

    entries[query] = answer;
    order.push_back(query);
    return evicted;
}
