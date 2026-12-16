#include "search/Json.h"

#include <cstdio>
#include <cstdlib>

using namespace std;

string jsonEscape(const string& text) {
    string out;
    for (char c : text) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (c == '\n') out += "\\n";
        else if (c == '\t') out += "\\t";
        else if ((unsigned char)c < 0x20) out += ' ';
        else out += c;
    }
    return out;
}

string jsonNumber(double value) {
    char buffer[64];
    snprintf(buffer, sizeof(buffer), "%.3f", value);
    return buffer;
}

// Posicion donde empieza el valor de "clave": (saltando espacios), o npos.
static size_t valueStart(const string& json, const string& key) {
    size_t pos = json.find("\"" + key + "\"");
    if (pos == string::npos) return string::npos;
    pos = json.find(':', pos);
    if (pos == string::npos) return string::npos;
    pos++;
    while (pos < json.size() && json[pos] == ' ') pos++;
    return pos;
}

string jsonGetString(const string& json, const string& key) {
    size_t pos = valueStart(json, key);
    if (pos == string::npos || pos >= json.size() || json[pos] != '"') return "";

    string out;
    for (size_t i = pos + 1; i < json.size(); i++) {
        if (json[i] == '\\' && i + 1 < json.size()) { out += json[++i]; continue; }
        if (json[i] == '"') break;
        out += json[i];
    }
    return out;
}

double jsonGetNumber(const string& json, const string& key, double fallback) {
    size_t pos = valueStart(json, key);
    if (pos == string::npos) return fallback;
    const char* start = json.c_str() + pos;
    char* end;
    double value = strtod(start, &end);
    return end == start ? fallback : value;
}

string jsonGetArray(const string& json, const string& key) {
    size_t pos = valueStart(json, key);
    if (pos == string::npos || pos >= json.size() || json[pos] != '[') return "[]";

    // Contamos corchetes, ignorando los que esten dentro de strings (un titulo podria tener '[')
    int depth = 0;
    bool inString = false;
    for (size_t i = pos; i < json.size(); i++) {
        char c = json[i];
        if (inString) {
            if (c == '\\') i++;
            else if (c == '"') inString = false;
        }
        else if (c == '"') inString = true;
        else if (c == '[') depth++;
        else if (c == ']' && --depth == 0) return json.substr(pos, i - pos + 1);
    }
    return "[]";
}

string jsonPretty(const string& json) {
    string out;
    int indent = 0;
    bool inString = false;
    auto newline = [&]() { out += '\n'; out += string(indent * 2, ' '); };

    for (size_t i = 0; i < json.size(); i++) {
        char c = json[i];
        if (inString) {
            out += c;
            if (c == '\\' && i + 1 < json.size()) out += json[++i];
            else if (c == '"') inString = false;
            continue;
        }
        if (c == ' ') continue;
        if (c == '"') { inString = true; out += c; }
        else if (c == '{' || c == '[') {
            // Arreglo vacio: se muestra como [] en la misma linea
            if (c == '[' && i + 1 < json.size() && json[i + 1] == ']') { out += "[]"; i++; continue; }
            out += c; indent++; newline();
        }
        else if (c == '}' || c == ']') { indent--; newline(); out += c; }
        else if (c == ',') { out += c; newline(); }
        else if (c == ':') out += ": ";
        else out += c;
    }
    return out;
}
