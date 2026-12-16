#ifndef SEARCH_PROCESS_H
#define SEARCH_PROCESS_H

#include <chrono>
#include <cstdio>
#include <string>
#include <sys/types.h>
#include <vector>

using namespace std;

// Proceso hijo conectado al padre con DOS pipes anonimos:
//
//   padre --toChild-->  [stdin  del hijo]
//   padre <--fromChild-- [stdout del hijo]
//
// El hijo no sabe nada de pipes: lee consultas de stdin y escribe respuestas en stdout.
struct ChildProcess {
    pid_t pid = -1;
    FILE* toChild = nullptr;    // el padre escribe aqui
    FILE* fromChild = nullptr;  // el padre lee de aqui
};

// pipe() x2 -> fork() -> en el hijo dup2() de los extremos sobre stdin/stdout -> execv(path).
// Devuelve false (con mensaje en stderr) si algo falla.
bool spawnWithPipes(const string& path, ChildProcess& child);

// Envia una linea y lee la respuesta (una linea). false si el hijo termino o cerro el pipe.
bool sendLine(ChildProcess& child, const string& line);
bool readLine(FILE* stream, string& line);

// Cierre ordenado: cerrar el pipe de escritura (el hijo recibe EOF) y esperar con waitpid.
// Devuelve el codigo de salida del hijo (-1 si murio por una senal).
int closeAndWait(ChildProcess& child);

// fork() + execv(argv[0], argv) + waitpid(): ejecuta un programa y ESPERA a que termine.
// Con quiet=true el hijo no usa la terminal (stdin y stdout a /dev/null; stderr se mantiene).
// Devuelve el codigo de salida, o -1 si no se pudo ejecutar o murio por una senal.
int runAndWait(const vector<string>& argv, bool quiet = false);

// Fecha y hora local actual "YYYY-MM-DD HH:MM:SS.mmm"
string nowString();

// Milisegundos transcurridos desde 'start' con reloj monotonico (no le afectan cambios de hora).
double elapsedMs(chrono::steady_clock::time_point start);

// Lee una variable de entorno que debe ser un entero > 0. Termina con error si no lo es.
int requirePositiveInt(const string& name);

// Verifica que un archivo exista, sea archivo regular, se pueda leer y no este vacio.
// Devuelve un mensaje de error, o "" si esta bien.
string checkReadableFile(const string& path);

#endif
