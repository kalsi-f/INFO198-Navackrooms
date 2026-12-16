// Coordinador del ANALISIS DE RENDIMIENTO del indice invertido (Entrega 4, Problema 2 parte A).
//
//   menu C++ -> rendimiento -> (por cada N en CANT_THREADS) fork/exec indexer con N_THREADS=N, waitpid
//                           -> log CSV -> fork/exec Python -> graficos PNG
//
// Todas las ejecuciones usan los mismos libros, el mismo programa y la misma configuracion: solo cambia N_THREADS.
// El tiempo se mide desde fuera (antes del fork hasta que waitpid vuelve) con reloj monotonico.

#include "config/EnvConfig.h"
#include "index/BookScanner.h"
#include "search/Process.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

using namespace std;
namespace fs = std::filesystem;

// Valores por defecto (enunciado 2.A.2). Se pueden cambiar con la variable CANT_THREADS="1,2,4,8,16".
static const int CANT_THREADS_DEFAULT[] = {1, 2, 4, 8, 16};

static void pauseIfTerminal() {
    if (isatty(STDIN_FILENO)) {
        cout << "Presione ENTER para continuar...";
        cin.get();
    }
}

static void fail(const string& message) {
    cerr << "Error: " << message << endl;
    pauseIfTerminal();
    exit(1);
}

static vector<int> loadThreadCounts() {
    const char* value = getenv("CANT_THREADS");
    if (value == nullptr || string(value).empty())
        return vector<int>(begin(CANT_THREADS_DEFAULT), end(CANT_THREADS_DEFAULT));

    vector<int> counts;
    stringstream ss(value);
    string item;
    while (getline(ss, item, ',')) {
        try {
            size_t pos;
            int n = stoi(item, &pos);
            if (pos != item.size() || n <= 0) throw 0;
            counts.push_back(n);
        }
        catch (...) {
            fail("CANT_THREADS debe ser una lista de enteros positivos separados por coma (valor: '" + string(value) + "')");
        }
    }
    if (counts.empty()) fail("CANT_THREADS esta vacia");
    return counts;
}

static string ensureParentDir(const string& path) {
    error_code ec;
    fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    return path;
}

int main() {
    loadEnv();

    // ---------- Configuracion y validaciones ----------
    string indexer = getEnvVar("INDEX_PROGRAM");
    string booksDir = getEnvVar("BOOKS_DIR");
    string logPath = ensureParentDir(getEnvVar("PATH_LOG_RENDIMIENTO"));
    string python = getEnvVar("PATH_PYTHON_RENDIMIENTO");
    string chartsDir = getEnvVar("PATH_GRAFICOS_RENDIMIENTO");
    vector<int> threadCounts = loadThreadCounts();

    if (access(indexer.c_str(), X_OK) != 0) fail("INDEX_PROGRAM='" + indexer + "' no existe o no es ejecutable");
    if (access(python.c_str(), X_OK) != 0) fail("PATH_PYTHON_RENDIMIENTO='" + python + "' no existe o no es ejecutable");
    size_t books = scanBooks(booksDir).size();  // termina con error si la carpeta no sirve

    ofstream log(logPath, ios::trunc);  // cada analisis parte con un log nuevo: los graficos son de esta corrida
    if (!log.is_open()) fail("no se pudo crear el log de rendimiento '" + logPath + "'");
    log << "id;inicio;termino;threads;libros;tiempo_s" << endl;

    cout << "ANALISIS DE RENDIMIENTO DEL INDICE INVERTIDO" << endl;
    cout << "Libros: " << books << " (" << booksDir << ")   Configuraciones:";
    for (int n : threadCounts) cout << " " << n;
    cout << endl << endl;

    // ---------- Ejecuciones sucesivas ----------
    int done = 0;
    for (size_t i = 0; i < threadCounts.size(); i++) {
        int n = threadCounts[i];
        setenv("N_THREADS", to_string(n).c_str(), 1);  // el hijo hereda el entorno: unica diferencia entre corridas

        cout << "Ejecucion " << i + 1 << "/" << threadCounts.size() << ": N_THREADS=" << n << " ... " << flush;
        string start = nowString();
        auto t0 = chrono::steady_clock::now();
        int code = runAndWait({indexer}, true);  // espera a que termine antes de lanzar la siguiente
        double seconds = elapsedMs(t0) / 1000.0;
        string end = nowString();

        if (code != 0) {
            cout << "ERROR (codigo " << code << "), no se registra" << endl;
            continue;
        }
        char secs[32];
        snprintf(secs, sizeof(secs), "%.4f", seconds);
        log << i + 1 << ";" << start << ";" << end << ";" << n << ";" << books << ";" << secs << endl;
        cout << secs << " s" << endl;
        done++;
    }
    log.close();

    if (done == 0) fail("ninguna ejecucion del indexador termino correctamente");

    // ---------- Analisis Python (automatico) ----------
    cout << endl << "Generando graficos con Python..." << endl;
    int pyCode = runAndWait({python});

    cout << endl << "Resumen" << endl;
    cout << "  Ejecuciones exitosas: " << done << "/" << threadCounts.size() << endl;
    cout << "  Libros procesados por ejecucion: " << books << endl;
    cout << "  Configuraciones de threads:";
    for (int n : threadCounts) cout << " " << n;
    cout << endl;
    cout << "  Log: " << logPath << endl;
    cout << "  Graficos: " << chartsDir << (pyCode == 0 ? "" : "  (Python termino con errores)") << endl;

    pauseIfTerminal();
    return pyCode == 0 ? 0 : 1;
}
