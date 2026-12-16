#ifndef SEARCH_JSON_H
#define SEARCH_JSON_H

#include <string>

using namespace std;

// Utilidades minimas de JSON para los mensajes entre BUSCADOR, CACHE y MOTOR.
// Cada mensaje es UNA linea de texto JSON terminada en '\n' (asi se leen con getline desde el pipe).

// Escapa comillas, backslash y caracteres de control para poner un texto dentro de "..."
string jsonEscape(const string& text);

// Formatea un numero con 3 decimales (los tiempos en ms)
string jsonNumber(double value);

// Busca "clave": "valor" y devuelve el valor (sin comillas). Vacio si no existe.
string jsonGetString(const string& json, const string& key);

// Busca "clave": numero. Devuelve 'fallback' si no existe.
double jsonGetNumber(const string& json, const string& key, double fallback = 0);

// Devuelve el valor crudo de "clave": [ ... ] (con los corchetes). "[]" si no existe.
string jsonGetArray(const string& json, const string& key);

// Indenta un JSON de una linea para mostrarlo por pantalla.
string jsonPretty(const string& json);

#endif
