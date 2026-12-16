#include "search/Process.h"
#include "config/EnvConfig.h"

#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sys/wait.h>
#include <unistd.h>

using namespace std;
namespace fs = std::filesystem;

bool spawnWithPipes(const string& path, ChildProcess& child) {
    int toChild[2];    // [0] lectura (hijo), [1] escritura (padre)
    int fromChild[2];  // [0] lectura (padre), [1] escritura (hijo)

    if (pipe(toChild) == -1) { perror("pipe"); return false; }
    if (pipe(fromChild) == -1) { perror("pipe"); close(toChild[0]); close(toChild[1]); return false; }

    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        close(toChild[0]); close(toChild[1]); close(fromChild[0]); close(fromChild[1]);
        return false;
    }

    if (pid == 0) {
        // HIJO: el pipe de entrada pasa a ser su stdin y el de salida su stdout
        dup2(toChild[0], STDIN_FILENO);
        dup2(fromChild[1], STDOUT_FILENO);
        // Cerramos todos los descriptores originales: ya estan duplicados en 0 y 1.
        // Si el hijo dejara abierto toChild[1], nunca veria EOF al cerrarlo el padre.
        close(toChild[0]); close(toChild[1]); close(fromChild[0]); close(fromChild[1]);

        char* argv[] = { const_cast<char*>(path.c_str()), nullptr };
        execv(path.c_str(), argv);
        // execv solo vuelve si fallo
        cerr << "Error: no se pudo ejecutar '" << path << "': " << strerror(errno) << endl;
        _exit(127);
    }

    // PADRE: cierra los extremos que usa el hijo
    close(toChild[0]);
    close(fromChild[1]);

    child.pid = pid;
    child.toChild = fdopen(toChild[1], "w");
    child.fromChild = fdopen(fromChild[0], "r");
    return child.toChild != nullptr && child.fromChild != nullptr;
}

bool sendLine(ChildProcess& child, const string& line) {
    if (child.toChild == nullptr) return false;
    if (fputs((line + "\n").c_str(), child.toChild) == EOF) return false;
    return fflush(child.toChild) == 0;  // sin flush el mensaje queda en el buffer y nadie lo recibe
}

bool readLine(FILE* stream, string& line) {
    line.clear();
    if (stream == nullptr) return false;
    int c;
    while ((c = fgetc(stream)) != EOF) {
        if (c == '\n') return true;
        line += (char)c;
    }
    return !line.empty();  // EOF: el otro proceso cerro el pipe
}

int closeAndWait(ChildProcess& child) {
    if (child.toChild) { fclose(child.toChild); child.toChild = nullptr; }   // -> EOF en el hijo
    if (child.fromChild) { fclose(child.fromChild); child.fromChild = nullptr; }
    if (child.pid <= 0) return -1;

    int status = 0;
    waitpid(child.pid, &status, 0);  // evita que el hijo quede zombie
    child.pid = -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

int runAndWait(const vector<string>& argv, bool quiet) {
    if (argv.empty()) return -1;
    pid_t pid = fork();
    if (pid == -1) { perror("fork"); return -1; }

    if (pid == 0) {
        if (quiet) {
            int devnull = open("/dev/null", O_RDWR);
            if (devnull != -1) {
                dup2(devnull, STDIN_FILENO);
                dup2(devnull, STDOUT_FILENO);
                close(devnull);
            }
        }
        vector<char*> args;
        for (const string& a : argv) args.push_back(const_cast<char*>(a.c_str()));
        args.push_back(nullptr);
        execv(args[0], args.data());
        cerr << "Error: no se pudo ejecutar '" << argv[0] << "': " << strerror(errno) << endl;
        _exit(127);
    }

    int status = 0;
    if (waitpid(pid, &status, 0) == -1) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

string nowString() {
    auto now = chrono::system_clock::now();
    time_t t = chrono::system_clock::to_time_t(now);
    int ms = chrono::duration_cast<chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
    char buffer[32];
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", localtime(&t));
    char out[40];
    snprintf(out, sizeof(out), "%s.%03d", buffer, ms);
    return out;
}

double elapsedMs(chrono::steady_clock::time_point start) {
    return chrono::duration<double, milli>(chrono::steady_clock::now() - start).count();
}

int requirePositiveInt(const string& name) {
    string value = getEnvVar(name);
    try {
        size_t pos;
        int n = stoi(value, &pos);
        if (pos == value.size() && n > 0) return n;
    }
    catch (...) {}
    cerr << "Error: " << name << " debe ser un entero positivo (valor actual: '" << value << "')" << endl;
    exit(1);
}

string checkReadableFile(const string& path) {
    error_code ec;
    if (!fs::exists(path, ec)) return "el archivo '" + path + "' no existe";
    if (!fs::is_regular_file(path, ec)) return "'" + path + "' no es un archivo";
    if (!ifstream(path).is_open()) return "no se puede leer '" + path + "' (permisos)";
    if (fs::file_size(path, ec) == 0) return "el archivo '" + path + "' esta vacio";
    return "";
}
