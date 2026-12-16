// CACHE (proceso 2).
// Lo lanza el BUSCADOR: stdin y stdout son pipes conectados al buscador.
// A su vez lanza al MOTOR DE BUSQUEDA con otros dos pipes.
//
//   BUSCADOR <==pipes==> CACHE <==pipes==> MOTOR
//
// CACHE HIT : la respuesta ya esta guardada -> se devuelve sin consultar al motor (tiempo_motor_ms = 0).
// CACHE MISS: se consulta al motor, se guarda la respuesta (reemplazo FIFO) y se devuelve.
// Termina cuando el buscador cierra el pipe (EOF); antes cierra el pipe del motor y lo espera.

#include "config/EnvConfig.h"
#include "index/Tokenizer.h"
#include "search/FifoCache.h"
#include "search/Json.h"
#include "search/Process.h"

#include <chrono>
#include <csignal>
#include <iostream>
#include <string>

using namespace std;

// Clave de la cache: palabras normalizadas, asi "Anillo  ROJO" y "anillo rojo" son la misma consulta
static string normalizeQuery(const string& query) {
    string key;
    for (const string& word : splitWords(query)) key += (key.empty() ? "" : " ") + word;
    return key;
}

int main() {
    // Si el motor muere, escribir en su pipe daria SIGPIPE y mataria a la cache: preferimos ver el error
    signal(SIGPIPE, SIG_IGN);

    int cacheSize = requirePositiveInt("CACHE_SIZE");
    int topk = requirePositiveInt("TOPK");
    string motorPath = getEnvVar("PATH_MOTOR_BUSQUEDA");

    ChildProcess motor;
    if (!spawnWithPipes(motorPath, motor)) {
        cout << "{\"estado\":\"ERROR\",\"mensaje\":\"no se pudo iniciar el motor\"}" << endl;
        return 1;
    }

    // El primer mensaje del motor dice si pudo cargar el indice; se lo reenviamos al buscador
    string status;
    if (!readLine(motor.fromChild, status)) status = "{\"estado\":\"ERROR\",\"mensaje\":\"el motor termino sin responder\"}";
    cout << status << endl;
    if (jsonGetString(status, "estado") != "LISTO") {
        closeAndWait(motor);
        return 1;
    }

    FifoCache cache(cacheSize);
    string line;
    while (readLine(stdin, line)) {
        auto start = chrono::steady_clock::now();
        string query = normalizeQuery(jsonGetString(line, "query"));

        CachedAnswer answer;
        string origen;
        double cacheMs = 0, motorMs = 0;

        if (cache.get(query, answer)) {
            // HIT: el tiempo de cache es solo la busqueda en memoria
            origen = "CACHE";
            cacheMs = elapsedMs(start);
            cerr << "[CACHE] HIT  '" << query << "' (" << cache.size() << "/" << cacheSize << ")" << endl;
        }
        else {
            // MISS: tiempo de cache = buscar + guardar, SIN contar la espera al motor
            origen = "MOTOR_BUSQUEDA";
            double lookupMs = elapsedMs(start);

            string reply;
            if (!sendLine(motor, "{\"query\":\"" + jsonEscape(query) + "\"}") || !readLine(motor.fromChild, reply)) {
                cerr << "[CACHE] Error: el motor de busqueda dejo de responder" << endl;
                break;  // cerramos todo; el buscador vera EOF e informara el error
            }
            motorMs = jsonGetNumber(reply, "tiempo_motor_ms");
            answer.respuesta = jsonGetArray(reply, "respuesta");
            answer.resultados = (int)jsonGetNumber(reply, "resultados");

            auto storeStart = chrono::steady_clock::now();
            string evicted = cache.put(query, answer);
            cacheMs = lookupMs + elapsedMs(storeStart);

            cerr << "[CACHE] MISS '" << query << "' -> guardada (" << cache.size() << "/" << cacheSize << ")";
            if (!evicted.empty()) cerr << ", FIFO expulsa '" << evicted << "'";
            cerr << endl;
        }

        cout << "{\"query\":\"" << jsonEscape(query) << "\",\"origen_respuesta\":\"" << origen
             << "\",\"tiempo_cache_ms\":" << jsonNumber(cacheMs) << ",\"tiempo_motor_ms\":" << jsonNumber(motorMs)
             << ",\"topk\":" << topk << ",\"resultados\":" << answer.resultados
             << ",\"respuesta\":" << answer.respuesta << "}" << endl;
    }

    // EOF del buscador (o error): cerramos el pipe del motor -> el motor ve EOF y termina -> waitpid
    closeAndWait(motor);
    return 0;
}
