# SistOpe

Proyecto del curso **INFO198 - Sistemas Operativos** (UACh, 2026). Versión final (Entrega 4).

## 1. Descripción general

SistOpe es un sistema de consola en C++ que, tras autenticar al usuario, presenta un **menú principal** cuyas opciones dependen del **perfil** (ADMIN o GENERAL). Cada opción ejecuta un **programa externo** cuya ruta está en una variable de entorno. Durante el semestre se fueron agregando:

| Entrega | Funcionalidades |
|---|---|
| 1 | Administración de usuarios y perfiles |
| 2 | Persistencia binaria, login por argumentos, menú por perfil, matrices, palíndromo, f(x), conteo |
| 3 | Índice invertido paralelo (threads + semáforos), juego multiplayer por sockets TCP con log |
| 4 | Buscador con caché (3 procesos + pipes), análisis de rendimiento del índice, estadísticas del juego (Python) |

### Menú principal

| # | Opción | Programa (variable) | Perfiles |
|---|---|---|---|
| 1 | Administración de usuarios y perfiles | `ADMIN_PROGRAM` | ADMIN |
| 2 | Multiplicar matrices n*m | `MATRIX_MULTIPLICATION_PROGRAM` | ADMIN, GENERAL |
| 3 | Juego | `GAME_PROGRAM` | ADMIN, GENERAL |
| 4 | ¿Es palíndromo? | `PALINDROME_PROGRAM` | ADMIN, GENERAL |
| 5 | Calcular f(x) = x² + 2x + 8 | `FX_PROGRAM` | ADMIN, GENERAL |
| 6 | Conteo sobre texto (archivo `-f`) | `COUNT_PROGRAM` | ADMIN, GENERAL |
| 7 | Conteo sobre archivo | `COUNT_PROGRAM` | ADMIN, GENERAL |
| 8 | Crear índice invertido | `INDEX_PROGRAM` | ADMIN |
| 9 | Estadísticas del juego multiplayer | `PATH_PYTHON_ESTADISTICAS` | ADMIN |
| 10 | Buscador SistOpe | `PATH_BUSCADOR` | ADMIN, GENERAL |
| 11 | Análisis de rendimiento del índice invertido | `PATH_ANALISIS_RENDIMIENTO` | ADMIN |

La opción `0` sale. Los permisos están en `db/PERFILES.TXT` (binario, `struct Profile` con `MAX_OPTIONS = 11`).

### Funcionalidades de entregas anteriores

- **Administración de usuarios y perfiles:** crear, eliminar y listar usuarios y perfiles (solo ADMIN).
- **Multiplicación de matrices NxM:** lee A y B desde archivos, valida dimensiones y muestra el resultado.
- **¿Es palíndromo?:** valida si un texto es palíndromo.
- **f(x):** calcula f(x) = x² + 2x + 8 para un X real.
- **Conteo sobre texto / archivo:** vocales, consonantes, caracteres especiales y palabras del archivo `-f` o de una ruta ingresada.
- **Juego multiplayer:** carrera por equipos con sockets TCP. Un servidor acepta clientes, los asigna a equipos y por turnos cada jugador lanza un dado; el equipo que llega a `GAME_BOARD_GOAL` gana. Todo evento queda en el log del juego (`GAME_LOG_FILE`).
- **Índice invertido paralelo:** ver sección 3.

## 2. Arquitectura

```
                         ./target/sistope  (menú C++, login, perfiles)
                                   │ system()
     ┌──────────────┬──────────────┼──────────────────────┬───────────────────────────┐
     ▼              ▼              ▼                      ▼                           ▼
 opciones 1-7   indexer (8)    BUSCADOR (10)        rendimiento (11)          estadisticas_juego.py (9)
                 │ threads        │ pipes               │ fork/exec x5              │
                 │ + sem_t        ▼                     ▼                           │
 LIBROS/*.txt ──►│            CACHE ──pipes──► MOTOR   indexer (N_THREADS=1..16)   │
                 ▼              │                ▲      │                           │
       indice_invertido.idx ────┼────────────────┘      ▼                           │
       libros.map ──────────────┘ (carga)        rendimiento.csv                    │
                                │                       │ fork/exec                 │
                                ▼                       ▼                           │
                        buscador.jsonl         rendimiento_indice.py          game.log ◄── game_server
                                │ fork/exec             │                           │      (sockets TCP)
                                ▼                       ▼                           ▼
                     analisis_buscador.py    resultados/rendimiento/*.png   resultados/estadisticas_juego/*.png
                                │
                                ▼
                     resultados/buscador/*.png
```

| Tipo | Archivos |
|---|---|
| Programas C++ | `target/sistope`, `target/util/{admin, matrix_multiplication, game, game_server, game_client, palindrome, fx, count, indexer, buscador, cache, motor, rendimiento}` |
| Programas Python | `script/analisis_buscador.py`, `script/rendimiento_indice.py`, `script/estadisticas_juego.py` |
| Datos de entrada | `db/USUARIOS.TXT`, `db/PERFILES.TXT`, `db/LIBROS/*.txt` |
| Generados | `db/indice_invertido.idx`, `db/libros.map`, `db/game.log`, `db/logs/buscador.jsonl`, `db/logs/rendimiento.csv`, `db/resultados/**.png` |

## 3. Índice invertido paralelo (Entrega 3)

Un índice invertido guarda, para cada palabra, en qué libros aparece y cuántas veces. Se genera con la opción 8 o con `./target/util/indexer`.

`INDEX_FILE`: una palabra por línea, con `(id_libro,veces)` por cada libro donde aparece:
```
quijote;(8,2241);(20,1)
```
`BOOK_MAP_FILE`: asociación id ↔ libro (ids por orden alfabético, estables entre ejecuciones):
```
8;DonQuijote.txt
```

**Flujo: cola → threads → semáforos → resultados → índice**

1. **Validación** de `BOOKS_DIR`, `INDEX_FILE`, `BOOK_MAP_FILE` y `N_THREADS` (entero > 0).
2. **Cola de trabajo** con todos los libros, de mayor a menor tamaño (los grandes no quedan para el final).
3. **`N_THREADS` hilos**: cada uno saca un libro, cuenta sus palabras en un mapa **local** y lo incorpora al índice global, hasta vaciar la cola.
4. **Semáforos** (`sem_t` binarios): sacar de la cola (`WorkQueue::tryPop`), agregar al índice (`InvertedIndex::merge`) y escribir en consola. El conteo (la parte pesada) se hace fuera de las secciones críticas.
5. **`join()`** de todos los hilos (que la cola esté vacía no basta: puede haber hilos contando su último libro).
6. **Escritura** del índice, ya sin concurrencia.

Palabras: todo a minúsculas; letras con tilde y `ñ` (UTF-8) son letras; cualquier otro carácter separa palabras. El índice resultante es idéntico (byte a byte) con 1, 2, 4, 8 y 100 hilos.

## 4. Buscador SistOpe con memoria caché (Entrega 4, Problema 1)

### 4.1 Tres procesos independientes y comunicación (IPC)

```
  ┌────────────┐  pipe {"query":...}  ┌────────────┐  pipe {"query":...}  ┌─────────────────────┐
  │  BUSCADOR  │ ───────────────────► │   CACHE    │ ───── (solo MISS) ──►│  MOTOR DE BÚSQUEDA  │
  │ (proceso 1)│ ◄─────────────────── │ (proceso 2)│ ◄─────────────────── │     (proceso 3)     │
  └────────────┘  pipe respuesta JSON └────────────┘  pipe respuesta JSON └─────────────────────┘
   interfaz, log,                       FIFO, CACHE_SIZE                   índice en memoria,
   tiempo total                                                            score, TOPK, nombres
```

- **Mecanismo:** **pipes anónimos** (`pipe()`), dos por cada par de procesos, uno por dirección (un pipe es unidireccional).
- **Creación:** el BUSCADOR hace `fork()` y en el hijo `dup2()` deja los pipes como `stdin`/`stdout` y luego `execv(PATH_CACHE)`. La CACHE hace lo mismo para lanzar `PATH_MOTOR_BUSQUEDA`. Cada programa hijo solo lee de `stdin` y escribe en `stdout`, sin saber que son pipes (`lib/search/Process.cpp`, `spawnWithPipes`).
- **Protocolo:** una línea JSON por mensaje, terminada en `\n`, enviada con `fflush` (si no, el mensaje queda en el buffer). Al iniciar, el MOTOR carga el índice y responde `{"estado":"LISTO",...}`; ese mensaje recorre la cadena y recién entonces el BUSCADOR pide consultas.
- **Sincronización:** `read` sobre un pipe vacío **bloquea**, así que cada proceso espera naturalmente la respuesta del siguiente. No se necesitan semáforos.
- **Por qué pipes:** los tres procesos son padre e hijo (comparten ancestro), la comunicación es punto a punto y en orden, y el cierre se propaga con EOF.

### 4.2 Validaciones previas (1.2)

Antes de crear cualquier proceso, el BUSCADOR verifica que `INDEX_FILE` y `BOOK_MAP_FILE` existan, sean archivos legibles, no estén vacíos y tengan el formato esperado; que `CACHE_SIZE` y `TOPK` sean enteros positivos; que `PATH_CACHE` y `PATH_MOTOR_BUSQUEDA` sean ejecutables; y que el log se pueda abrir. Si algo falla, informa el error y vuelve al menú. Si el índice no existe, indica usar la opción 8.

### 4.3 Caché y política de reemplazo FIFO

- `CACHE_SIZE` = máximo de consultas distintas guardadas. **Nunca se supera:** antes de insertar, si está llena, se expulsa una.
- **FIFO (First In, First Out):** se expulsa la consulta que **entró primero**, aunque se haya usado recientemente. Un HIT no cambia el orden (en LRU sí lo cambiaría).
- Implementación (`lib/search/FifoCache.cpp`): `unordered_map<consulta, respuesta>` para buscar en O(1) + `deque<consulta>` con el orden de llegada (el frente es la más antigua).
- **Clave normalizada:** la consulta se separa en palabras con el mismo tokenizador del índice (minúsculas, tildes), así `Amor  CORAZÓN` y `amor corazón` son la misma entrada.
- **HIT:** la CACHE responde sin consultar al motor (`tiempo_motor_ms = 0`). **MISS:** consulta al motor, guarda la respuesta y la devuelve. La CACHE informa por `stderr` cada HIT/MISS y cada expulsión.

Ejecución real con `CACHE_SIZE=3` (misma secuencia que la tabla 1.7 del enunciado):
```
[CACHE] MISS 'computer' -> guardada (1/3)
[CACHE] MISS 'system operating' -> guardada (2/3)
[CACHE] MISS 'memory' -> guardada (3/3)
[CACHE] HIT  'computer' (3/3)
[CACHE] MISS 'process' -> guardada (3/3), FIFO expulsa 'computer'
[CACHE] MISS 'computer' -> guardada (3/3), FIFO expulsa 'system operating'
```

### 4.4 Motor: score y TOPK

- Al iniciar carga el índice en un `unordered_map<palabra, vector<(id, veces)>>` y el mapa de libros, y los mantiene en memoria mientras dure el buscador.
- **Score** (algoritmo base): para cada libro, la **suma de las apariciones** de las palabras consultadas. Una palabra que no está en el índice aporta 0. Las palabras repetidas en la consulta se cuentan una vez.
- **TOPK:** `partial_sort` ordena solo los K mejores (score descendente; en empate, menor id). Si hay menos de K libros con score > 0, se devuelven solo esos; si no hay ninguno, `respuesta: []` sin error.
- **Nombre real:** cada id se traduce con `BOOK_MAP_FILE` (se muestra el nombre del archivo sin `.txt`).

### 4.5 Mensaje JSON y tiempos

Campos: `query`, `origen_respuesta` (`CACHE` o `MOTOR_BUSQUEDA`), `tiempo_cache_ms`, `tiempo_motor_ms`, `tiempo_total_ms`, `topk` y `respuesta[]` con `libro` y `score`. Los tiempos se miden con `std::chrono::steady_clock` (reloj **monotónico**, no le afectan los cambios de hora) y se miden de nuevo en cada consulta, también en los HIT.

| Tiempo | Quién lo mide | Qué incluye |
|---|---|---|
| `tiempo_cache_ms` | CACHE | búsqueda en la tabla (+ inserción si fue MISS), **sin** la espera al motor |
| `tiempo_motor_ms` | MOTOR | cálculo de score + TOPK + armado de la respuesta (0 en un HIT) |
| `tiempo_total_ms` | BUSCADOR | desde que envía la consulta hasta que recibe la respuesta (incluye pipes y cambios de contexto) |

### 4.6 Log de consultas (JSONL) y cierre

Cada consulta agrega una línea a `PATH_LOG_BUSCADOR` con fecha y hora, PID, consulta, origen, los tres tiempos y la cantidad de resultados.

**Cierre controlado:** con `salir` (o Ctrl+D) el BUSCADOR cierra su pipe de escritura → la CACHE recibe EOF, cierra el pipe hacia el MOTOR → el MOTOR recibe EOF y termina → la CACHE hace `waitpid` del MOTOR y termina → el BUSCADOR hace `waitpid` de la CACHE. No quedan procesos zombie ni descriptores abiertos. `SIGPIPE` se ignora para informar el error si un proceso muere inesperadamente.

### 4.7 Análisis de rendimiento de la caché (1.17)

Al terminar, el BUSCADOR invoca `PATH_ANALISIS_BUSCADOR` (Python), que lee el log y guarda en `PATH_GRAFICOS_BUSCADOR`:
- `01_tiempos_por_consulta.png`: tiempo total de cada consulta, coloreado según MOTOR o CACHE.
- `02_promedio_por_origen.png`: promedio por origen, desglosado en caché, motor y comunicación por pipes.

**Interpretación:** con este índice el cálculo del motor es muy rápido (< 0,1 ms), así que la mayor parte del tiempo total es **comunicación entre procesos**. Un HIT ahorra un salto completo CACHE↔MOTOR (dos escrituras, dos lecturas y dos cambios de contexto), por lo que tarda en promedio menos de la mitad que un MISS.

## 5. Análisis de rendimiento del índice invertido (Entrega 4, Problema 2 A)

```
Menú (11) → rendimiento (C++) → indexer con N_THREADS=1, 2, 4, 8, 16 (uno tras otro)
                     │
                     ▼
         rendimiento.csv → rendimiento_indice.py → 3 PNG
```

- **Configuraciones:** `CANT_THREADS` (por defecto `{1, 2, 4, 8, 16}` en el código, se puede cambiar en `.env`).
- **Ejecución:** por cada valor, el coordinador hace `setenv("N_THREADS", n)`, `fork()` + `execv(INDEX_PROGRAM)` y **espera con `waitpid`** antes de lanzar la siguiente. La salida del indexador se redirige a `/dev/null`.
- **Mismas condiciones:** mismos libros (`BOOKS_DIR`), mismo computador, mismo binario y mismo `.env`; solo cambia `N_THREADS`.
- **Medición:** `T = término − inicio` con `steady_clock`, desde antes del `fork` hasta que vuelve `waitpid`, en **segundos**. Incluye leer los libros, contar y escribir el índice.
- **Log** (`PATH_LOG_RENDIMIENTO`, CSV `;`): `id;inicio;termino;threads;libros;tiempo_s`. Se reescribe en cada análisis, así los gráficos corresponden a una misma corrida.
- **Python** (invocado automáticamente): tiempo vs threads (obligatorio), speedup `T1/Tp` vs ideal, y productividad `libros/s`. Guarda los PNG en `PATH_GRAFICOS_RENDIMIENTO` sin mostrarlos.

Resultados reales (46 libros, ~50 MB, CPU de 22 hilos lógicos, WSL2):

| Threads | Tiempo (s) | Speedup | Libros/s |
|---|---|---|---|
| 1 | 1.914 | 1.00 | 24.0 |
| 2 | 1.098 | 1.74 | 41.9 |
| 4 | 0.904 | 2.12 | 50.9 |
| 8 | 0.981 | 1.95 | 46.9 |
| 16 | 0.984 | 1.95 | 46.7 |

**Interpretación:** el tiempo baja fuerte de 1 a 2 hilos y alcanza el mínimo con 4. Desde ahí no mejora porque: (1) la **escritura del índice** (~167 mil palabras) es secuencial y queda fija (ley de Amdahl); (2) el **merge** al índice global está protegido por un semáforo, así que los hilos se ponen en fila; (3) la lectura de disco y la memoria se comparten; (4) con 46 libros de tamaños desiguales, el libro más grande limita el tiempo mínimo; y (5) crear más hilos tiene un costo propio.

![Tiempo vs threads](db/resultados/rendimiento/01_tiempo_vs_threads.png)
![Speedup](db/resultados/rendimiento/02_speedup.png)
![Productividad](db/resultados/rendimiento/03_productividad.png)

## 6. Estadísticas del juego multiplayer (Entrega 4, Problema 2 B)

La opción 9 ejecuta `PATH_PYTHON_ESTADISTICAS`, que lee el log real del juego (`PATH_LOG_JUEGO`) y genera los 7 gráficos en una sola ejecución, en `PATH_GRAFICOS_JUEGO`.

**Log del juego:** `id_partida;fecha_hora;jugador;equipo;accion;valor`. Se agregó `id_partida` (0 = eventos fuera de una partida, como conexiones) y eventos como `INICIO_PARTIDA`, `TURNO`, `RESULTADO_ACCION` (valor del dado), `AVANCE`, `RESULTADO_FINAL` (equipo ganador) y `CIERRE`. El script valida cada línea (cantidad de campos, fecha) e informa si faltan datos para alguna estadística (partidas sin cierre, sin ganador, sin dados).

Datos actuales: **10 partidas finalizadas, 4 jugadores, 2 equipos, 822 eventos**.

| # | Estadística | Objetivo | Datos | Cálculo | Gráfico | Interpretación (datos actuales) |
|---|---|---|---|---|---|---|
| 1 | Distribución del dado por jugador | Ver si algún jugador tuvo más suerte | `jugador`, `RESULTADO_ACCION` | Lista de valores por jugador; mediana, cuartiles y media | Cajas y bigotes | Promedios entre 3,0 (fabian) y 3,7 (javier), compatibles con un dado justo (3,5) |
| 2 | Partidas ganadas por equipo | Comparar el desempeño de los equipos | `id_partida`, `RESULTADO_FINAL` | Conteo de victorias y % sobre partidas finalizadas | Torta | Equipo 1 ganó 7 de 10 (70 %) |
| 3 | Duración de partidas | Ver cuánto dura una partida y su variación | `INICIO_PARTIDA` y `CIERRE` | `cierre − inicio` en minutos; línea de promedio | Líneas | Entre ~1,7 y ~2,7 min, promedio ~2,3 min |
| 4 | Frecuencia de resultados del dado | Verificar la distribución del dado | `RESULTADO_ACCION` | Conteo por cara (1 a `GAME_DICE_FACES`) | Barras | 153 lanzamientos; el 1 sale menos (16) y el 2 y 3 más (33). Con pocos datos es esperable que no sea uniforme |
| 5 | Avance aportado por jugador | Medir la contribución de cada jugador a su equipo | `jugador`, `RESULTADO_ACCION` | Suma de los valores del dado por jugador (casillas avanzadas) | Barras | jorge (157) y javier (139), ambos del Equipo 1, son los que más aportan, lo que explica las victorias de su equipo |
| 6 | Tiempo de respuesta de jugadores | Medir cuánto tarda cada jugador en actuar en su turno | `TURNO` y `ACCION` del mismo jugador | `hora ACCION − hora TURNO` en segundos, por jugador | Cajas y bigotes (rombo = promedio) | 153 turnos; los 4 jugadores promedian entre 6,9 y 7,2 s (rango 4 a 11 s): ninguno retrasa el juego más que otro |
| 7 | Evolución de la carrera | Ver cómo se desarrolla cada partida y si hay remontadas | `AVANCE` (`antes -> después`), equipo, `RESULTADO_FINAL` | Posición de cada equipo después de cada lanzamiento, una partida por panel, con la meta | Líneas escalonadas | El Equipo 1 lanza primero en las 10 partidas y suele ir adelante desde el inicio (ventaja del primer turno, coherente con sus 7 victorias); en las partidas 5, 7 y 10 el Equipo 2 remonta al final |

![Dado por jugador](db/resultados/estadisticas_juego/01_distribucion_dado_por_jugador.png)
![Partidas ganadas](db/resultados/estadisticas_juego/02_partidas_ganadas.png)
![Duración](db/resultados/estadisticas_juego/03_duracion_partidas.png)
![Resultados del dado](db/resultados/estadisticas_juego/04_resultados_dado.png)
![Avance por jugador](db/resultados/estadisticas_juego/05_avance_aportado_por_jugador.png)
![Tiempo de respuesta](db/resultados/estadisticas_juego/06_tiempo_respuesta.png)
![Evolución de la carrera](db/resultados/estadisticas_juego/07_evolucion_carrera.png)

## 7. Variables de entorno

Se leen desde `.env` (sin sobrescribir las que ya existan en el entorno, así `N_THREADS=8 ./target/util/indexer` funciona). Los programas hijos las heredan. Cada programa valida las que usa e informa el error si faltan o son inválidas.

| Variable | Descripción | Valor por defecto en `.env` |
|---|---|---|
| `USER_FILE` / `PERFIL_FILE` | Usuarios y perfiles (binario) | `db/USUARIOS.TXT`, `db/PERFILES.TXT` |
| `ADMIN_PROGRAM`, `MATRIX_MULTIPLICATION_PROGRAM`, `PALINDROME_PROGRAM`, `FX_PROGRAM`, `COUNT_PROGRAM` | Programas de las opciones 1, 2, 4-7 | `target/util/...` |
| `GAME_PROGRAM`, `GAME_SERVER_PROGRAM`, `GAME_CLIENT_PROGRAM` | Menú, servidor y cliente del juego | `target/util/...` |
| `GAME_PORT` | Puerto TCP | `5000` |
| `GAME_MIN_TEAMS` / `GAME_MAX_TEAMS` | Equipos (2 a 16) | `2` / `4` |
| `GAME_MIN_PER_TEAM` / `GAME_MAX_PER_TEAM` | Jugadores por equipo (1 a 32) | `2` / `4` |
| `GAME_BOARD_GOAL` | Meta de la carrera | `30` |
| `GAME_DICE_FACES` | Caras del dado | `6` |
| `GAME_LOG_FILE` / `PATH_LOG_JUEGO` | Log del juego (escritura / lectura de estadísticas) | `db/game.log` |
| `INDEX_PROGRAM` | Generador del índice invertido | `target/util/indexer` |
| `BOOKS_DIR` | Carpeta de libros | `db/LIBROS` |
| `INDEX_FILE` | Índice invertido (cumple la función de `PATH_INDICE_INVERTIDO`) | `db/indice_invertido.idx` |
| `BOOK_MAP_FILE` | Mapa id;libro (cumple la función de `PATH_MAPA_LIBROS`) | `db/libros.map` |
| **`N_THREADS`** | Threads del índice (entero > 0) | `4` |
| **`CACHE_SIZE`** | Máximo de consultas en caché (entero > 0) | `3` |
| **`TOPK`** | Máximo de resultados (entero > 0) | `3` |
| `PATH_BUSCADOR` / `PATH_CACHE` / `PATH_MOTOR_BUSQUEDA` | Los 3 procesos del buscador | `target/util/buscador`, `cache`, `motor` |
| `PATH_LOG_BUSCADOR` | Log JSONL de consultas | `db/logs/buscador.jsonl` |
| `PATH_ANALISIS_BUSCADOR` / `PATH_GRAFICOS_BUSCADOR` | Python del buscador y carpeta de gráficos | `script/analisis_buscador.py`, `db/resultados/buscador` |
| `PATH_ANALISIS_RENDIMIENTO` | Coordinador de rendimiento | `target/util/rendimiento` |
| `CANT_THREADS` | Configuraciones a medir | `1,2,4,8,16` |
| `PATH_LOG_RENDIMIENTO` | Log CSV de ejecuciones | `db/logs/rendimiento.csv` |
| `PATH_PYTHON_RENDIMIENTO` / `PATH_GRAFICOS_RENDIMIENTO` | Python de rendimiento y carpeta de gráficos | `script/rendimiento_indice.py`, `db/resultados/rendimiento` |
| `PATH_PYTHON_ESTADISTICAS` / `PATH_GRAFICOS_JUEGO` | Python de estadísticas y carpeta de gráficos | `script/estadisticas_juego.py`, `db/resultados/estadisticas_juego` |

## 8. Instalación

Probado en Ubuntu 24.04 (WSL2).

| Requisito | Versión |
|---|---|
| g++ con C++17 y `-pthread` | 13.3 |
| make | GNU make |
| Python | 3.12 |
| matplotlib | ≥ 3.6 (ver `requirements.txt`) |

```bash
sudo apt install g++ make python3 python3-matplotlib
# o bien, en un entorno virtual: pip install -r requirements.txt
```
Los scripts Python se ejecutan directamente (tienen `#!/usr/bin/env python3` y permiso de ejecución), por lo que usan el `python3` del `PATH`.

## 9. Configuración, compilación y ejecución

**Configuración:** el archivo `.env` ya viene listo para probar el sistema (con rutas relativas a `SistOpe`), por lo que no es necesario editarlo.

Desde la carpeta `SistOpe` (donde están el `Makefile` y el `.env`):

```bash
make clean && make
./target/sistope -u lvc -p 1001 -f db/entrada.txt
```

| Argumento | Descripción |
|---|---|
| `-u` | Nombre de usuario |
| `-p` | Contraseña |
| `-f` | Archivo de trabajo (para "Conteo sobre texto") |

**Cambiar un valor:** se puede editar el `.env` o definir la variable al momento de ejecutar. Lo segundo tiene prioridad, ya que el `.env` no sobrescribe las variables que ya existen en el entorno (ver sección 7), y los programas hijos también heredan ese valor. Por ejemplo, para usar el buscador con una caché de 5 consultas y un máximo de 5 resultados (solo en esa ejecución):

```bash
CACHE_SIZE=5 TOPK=5 ./target/sistope -u lvc -p 1001 -f db/entrada.txt
```

**Primer uso del buscador:** el índice no se versiona; generarlo con la opción 8 (o `./target/util/indexer`). Luego, en la opción 10, escribir consultas y `salir` para terminar.

Juego: opción 3 → iniciar servidor en una terminal y clientes en otras. Comandos del cliente:

| Comando | Uso |
|---|---|
| `/iniciar` | Comenzar si se cumplen los límites de equipos y jugadores |
| `/lanzar` | Tirar el dado, únicamente durante el turno propio |
| `/estado` | Consultar equipos, posiciones, meta y turno |
| `/ayuda` | Mostrar comandos |
| `/salir` | Desconectarse |

## 10. Evidencias (ejecuciones reales)

Respuesta desde el motor (MISS):
```json
{
  "query": "amor corazón",
  "origen_respuesta": "MOTOR_BUSQUEDA",
  "tiempo_cache_ms": 0.017,
  "tiempo_motor_ms": 0.022,
  "tiempo_total_ms": 0.195,
  "topk": 3,
  "respuesta": [
    { "libro": "LosmiserablesTOMO2", "score": 276 },
    { "libro": "DonQuijote", "score": 266 },
    { "libro": "LaDivinaComedia", "score": 229 }
  ]
}
```
La misma consulta desde la caché (HIT), con los tiempos medidos de nuevo y el motor en 0:
```json
{
  "query": "amor corazón",
  "origen_respuesta": "CACHE",
  "tiempo_cache_ms": 0.004,
  "tiempo_motor_ms": 0.000,
  "tiempo_total_ms": 0.093,
  "topk": 3,
  "respuesta": [
    { "libro": "LosmiserablesTOMO2", "score": 276 },
    { "libro": "DonQuijote", "score": 266 },
    { "libro": "LaDivinaComedia", "score": 229 }
  ]
}
```
Consulta sin resultados:
```json
{ "query": "xyz123", "origen_respuesta": "MOTOR_BUSQUEDA", "tiempo_cache_ms": 0.007,
  "tiempo_motor_ms": 0.006, "tiempo_total_ms": 0.120, "topk": 3, "respuesta": [] }
```

Log de consultas (`db/logs/buscador.jsonl`):
```
{"fecha_hora":"2026-12-16 17:23:06.174","pid":9190,"query":"anillo rojo","origen_respuesta":"MOTOR_BUSQUEDA","tiempo_cache_ms":0.065,"tiempo_motor_ms":0.059,"tiempo_total_ms":0.873,"cantidad_resultados":3}
{"fecha_hora":"2026-12-16 17:23:07.378","pid":9190,"query":"anillo rojo","origen_respuesta":"CACHE","tiempo_cache_ms":0.021,"tiempo_motor_ms":0.000,"tiempo_total_ms":0.218,"cantidad_resultados":3}
```

Log de rendimiento (`db/logs/rendimiento.csv`):
```
id;inicio;termino;threads;libros;tiempo_s
1;2026-12-16 17:22:34.269;2026-12-16 17:22:36.184;1;46;1.9142
2;2026-12-16 17:22:36.184;2026-12-16 17:22:37.281;2;46;1.0977
3;2026-12-16 17:22:37.282;2026-12-16 17:22:38.186;4;46;0.9043
4;2026-12-16 17:22:38.186;2026-12-16 17:22:39.167;8;46;0.9808
5;2026-12-16 17:22:39.167;2026-12-16 17:22:40.151;16;46;0.9841
```

Gráficos del buscador:

![Tiempos por consulta](db/resultados/buscador/01_tiempos_por_consulta.png)
![Promedio por origen](db/resultados/buscador/02_promedio_por_origen.png)

## 11. Organización del código

| Archivo | Responsabilidad |
|---|---|
| `src/main.cpp`, `lib/Menu.cpp`, `lib/Auth.cpp` | Login, perfiles y menú principal |
| `src/util/indexer.cpp`, `lib/index/*` | Índice invertido paralelo (cola, workers, semáforos, tokenizador) |
| `src/util/buscador.cpp` | Proceso 1: validaciones, interfaz, tiempo total, log, cierre |
| `src/util/cache.cpp`, `lib/search/FifoCache.cpp` | Proceso 2: caché FIFO, HIT/MISS |
| `src/util/motor.cpp`, `lib/search/SearchEngine.cpp` | Proceso 3: carga del índice, score, TOPK, nombres |
| `lib/search/Process.cpp` | `pipe`/`fork`/`dup2`/`execv`/`waitpid`, reloj monotónico |
| `lib/search/Json.cpp` | Lectura/escritura mínima de JSON de una línea |
| `src/util/rendimiento.cpp` | Coordinador del análisis de rendimiento |
| `src/util/game*.cpp`, `lib/util/Game.cpp` | Juego multiplayer (sockets TCP) |
| `script/*.py` | Observabilidad: gráficos del buscador, rendimiento y juego |

## Libros

Los libros se obtuvieron de https://www.gutenberg.org/ (~50 MB en `db/LIBROS`).
