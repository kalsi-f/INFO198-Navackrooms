// MOTOR DE BUSQUEDA (proceso 3).
// Lo lanza el proceso CACHE: stdin y stdout son pipes conectados a la cache.
// Carga el indice invertido UNA vez y lo mantiene en memoria mientras dure el buscador.
//
// Protocolo (una linea JSON por mensaje):
//   al iniciar  -> {"estado":"LISTO","palabras":N,"libros":M}   o   {"estado":"ERROR","mensaje":"..."}
//   recibe      <- {"query":"anillo rojo"}
//   responde    -> {"query":"anillo rojo","tiempo_motor_ms":1.234,"resultados":3,"respuesta":[{"libro":"...","score":20},...]}
// Termina cuando la cache cierra el pipe (EOF en stdin).

#include "config/EnvConfig.h"
#include "index/Tokenizer.h"
#include "search/Json.h"
#include "search/Process.h"
#include "search/SearchEngine.h"

#include <chrono>
#include <iostream>
#include <string>

using namespace std;

int main() {
    // stdout es el pipe hacia la cache: los mensajes para la persona van a stderr
    string indexPath = getEnvVar("INDEX_FILE");
    string mapPath = getEnvVar("BOOK_MAP_FILE");
    int topk = requirePositiveInt("TOPK");

    SearchEngine engine;
    string error;
    if (!engine.load(indexPath, mapPath, error)) {
        cout << "{\"estado\":\"ERROR\",\"mensaje\":\"" << jsonEscape(error) << "\"}" << endl;
        return 1;
    }
    cout << "{\"estado\":\"LISTO\",\"palabras\":" << engine.wordCount()
         << ",\"libros\":" << engine.bookCount() << "}" << endl;  // endl hace flush: la cache lo recibe ya

    string line;
    while (readLine(stdin, line)) {
        auto start = chrono::steady_clock::now();

        string query = jsonGetString(line, "query");
        vector<SearchResult> results = engine.search(splitWords(query), topk);

        string respuesta = "[";
        for (size_t i = 0; i < results.size(); i++) {
            if (i > 0) respuesta += ",";
            respuesta += "{\"libro\":\"" + jsonEscape(results[i].bookName) + "\",\"score\":" + to_string(results[i].score) + "}";
        }
        respuesta += "]";

        double motorMs = elapsedMs(start);
        cout << "{\"query\":\"" << jsonEscape(query) << "\",\"tiempo_motor_ms\":" << jsonNumber(motorMs)
             << ",\"resultados\":" << results.size() << ",\"respuesta\":" << respuesta << "}" << endl;
    }

    // EOF: la cache cerro el pipe. Al salir el SO libera la memoria del indice y cierra los descriptores.
    return 0;
}
