// BUSCADOR SistOpe (proceso 1): la interfaz con la persona.
//
//   menu C++ --system()--> BUSCADOR --pipes--> CACHE --pipes--> MOTOR DE BUSQUEDA
//
// 1. Valida variables de entorno, el indice invertido y el mapa de libros ANTES de lanzar nada.
// 2. Lanza el proceso CACHE (que lanza al MOTOR) conectado con dos pipes anonimos.
// 3. Por cada consulta: envia {"query":...}, recibe la respuesta, mide el tiempo total,
//    muestra el JSON completo y escribe una linea en el log (JSONL).
// 4. Con "salir" (o Ctrl+D): cierra el pipe -> la cache y el motor terminan en cadena -> waitpid.
// 5. Invoca el analisis Python que grafica los tiempos del log.

#include "config/EnvConfig.h"
#include "index/Tokenizer.h"
#include "search/Json.h"
#include "search/Process.h"

#include <chrono>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>

using namespace std;
namespace fs = std::filesystem;

static void fail(const string& message) {
    cerr << "Error: " << message << endl;
    if (isatty(STDIN_FILENO)) {
        cout << "Presione ENTER para continuar...";
        cin.get();
    }
    exit(1);
}

// La primera linea con datos debe tener el formato esperado: si no, el archivo no es lo que creemos
static void checkFirstLine(const string& path, bool isIndex) {
    ifstream file(path);
    string line;
    while (getline(file, line) && line.empty()) {}
    size_t sep = line.find(';');
    bool ok = sep != string::npos && sep > 0 && (!isIndex || line.find('(', sep) != string::npos);
    if (!ok) fail("el formato de '" + path + "' no es valido (" +
                  (isIndex ? "se espera palabra;(id,veces);..." : "se espera id;nombre") + ")");
}

static void checkExecutable(const string& var) {
    string path = getEnvVar(var);
    if (access(path.c_str(), X_OK) != 0)
        fail(var + "='" + path + "' no existe o no es ejecutable (compile con make)");
}

static string trim(const string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

int main() {
    loadEnv();                    // si viene del menu, las variables ya estan heredadas
    signal(SIGPIPE, SIG_IGN);     // si la cache muere, write() devuelve error en vez de matarnos

    // ---------- 1. Validaciones (antes de crear procesos) ----------
    string indexPath = getEnvVar("INDEX_FILE");
    string mapPath = getEnvVar("BOOK_MAP_FILE");
    for (const string& path : {indexPath, mapPath}) {
        string error = checkReadableFile(path);
        if (!error.empty()) fail(error + ". Genere el indice con la opcion 'Crear indice invertido'.");
    }
    checkFirstLine(indexPath, true);
    checkFirstLine(mapPath, false);

    int cacheSize = requirePositiveInt("CACHE_SIZE");
    int topk = requirePositiveInt("TOPK");
    checkExecutable("PATH_CACHE");
    checkExecutable("PATH_MOTOR_BUSQUEDA");

    string logPath = getEnvVar("PATH_LOG_BUSCADOR");
    error_code ec;
    if (fs::path(logPath).has_parent_path()) fs::create_directories(fs::path(logPath).parent_path(), ec);
    ofstream log(logPath, ios::app);
    if (!log.is_open()) fail("no se pudo abrir el log de consultas '" + logPath + "'");

    // ---------- 2. Lanzar CACHE (y esta al MOTOR) ----------
    cout << "BUSCADOR SistOpe" << endl;
    cout << "PID: " << getpid() << endl;
    cout << "CACHE_SIZE=" << cacheSize << "  TOPK=" << topk << "  (escriba 'salir' para terminar)" << endl;
    cout << "Cargando indice invertido..." << endl;

    ChildProcess cache;
    if (!spawnWithPipes(getEnvVar("PATH_CACHE"), cache)) fail("no se pudo iniciar el proceso CACHE");

    string status;
    if (!readLine(cache.fromChild, status) || jsonGetString(status, "estado") != "LISTO") {
        string reason = jsonGetString(status, "mensaje");
        closeAndWait(cache);
        fail("el motor de busqueda no pudo iniciar" + (reason.empty() ? string("") : ": " + reason));
    }
    cout << "Motor listo: " << (long)jsonGetNumber(status, "palabras") << " palabras, "
         << (long)jsonGetNumber(status, "libros") << " libros." << endl << endl;

    // ---------- 3. Consultas ----------
    int queries = 0;
    bool brokenPipe = false;
    string input;
    while (true) {
        cout << (queries == 0 ? "Ingrese consulta: " : "\nIngrese nueva consulta: ") << flush;
        if (!getline(cin, input)) break;   // Ctrl+D
        input = trim(input);
        if (input.empty()) continue;
        if (input == "salir") break;
        if (splitWords(input).empty()) {   // ej: "!!!" -> no hay ninguna palabra que buscar
            cout << "La consulta no contiene palabras validas." << endl;
            continue;
        }

        auto start = chrono::steady_clock::now();
        string reply;
        if (!sendLine(cache, "{\"query\":\"" + jsonEscape(input) + "\"}") || !readLine(cache.fromChild, reply)) {
            brokenPipe = true;
            break;
        }
        double totalMs = elapsedMs(start);
        queries++;

        string query = jsonGetString(reply, "query");
        string origen = jsonGetString(reply, "origen_respuesta");
        double cacheMs = jsonGetNumber(reply, "tiempo_cache_ms");
        double motorMs = jsonGetNumber(reply, "tiempo_motor_ms");
        int results = (int)jsonGetNumber(reply, "resultados");

        // Mensaje final: los campos minimos del enunciado, en su orden, + tiempo_total_ms medido aqui
        string json = "{\"query\":\"" + jsonEscape(query) + "\",\"origen_respuesta\":\"" + origen +
                      "\",\"tiempo_cache_ms\":" + jsonNumber(cacheMs) + ",\"tiempo_motor_ms\":" + jsonNumber(motorMs) +
                      ",\"tiempo_total_ms\":" + jsonNumber(totalMs) + ",\"topk\":" + to_string(topk) +
                      ",\"respuesta\":" + jsonGetArray(reply, "respuesta") + "}";
        cout << jsonPretty(json) << endl;

        log << "{\"fecha_hora\":\"" << nowString() << "\",\"pid\":" << getpid()
            << ",\"query\":\"" << jsonEscape(query) << "\",\"origen_respuesta\":\"" << origen
            << "\",\"tiempo_cache_ms\":" << jsonNumber(cacheMs) << ",\"tiempo_motor_ms\":" << jsonNumber(motorMs)
            << ",\"tiempo_total_ms\":" << jsonNumber(totalMs) << ",\"cantidad_resultados\":" << results << "}" << endl;
    }

    // ---------- 4. Cierre ordenado ----------
    log.close();
    closeAndWait(cache);
    if (brokenPipe) cerr << "Error: el proceso CACHE termino inesperadamente." << endl;
    cout << endl << "Procesos CACHE y MOTOR finalizados. Consultas realizadas: " << queries << endl;
    cout << "Log de consultas: " << logPath << endl;

    // ---------- 5. Analisis Python del log ----------
    const char* analysis = getenv("PATH_ANALISIS_BUSCADOR");
    if (analysis != nullptr && queries > 0) {
        if (runAndWait({analysis}) != 0) cerr << "Aviso: el analisis del buscador termino con errores." << endl;
    }

    if (isatty(STDIN_FILENO) && cin) {
        cout << "Presione ENTER para continuar...";
        cin.get();
    }
    return brokenPipe ? 1 : 0;
}
