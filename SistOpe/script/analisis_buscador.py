#!/usr/bin/env python3
"""Analisis de rendimiento de la cache del buscador (Entrega 4, 1.17).

Lee el log JSONL de consultas (PATH_LOG_BUSCADOR) y genera en PATH_GRAFICOS_BUSCADOR:
  01_tiempos_por_consulta.png : tiempo total de cada consulta, coloreado por origen (MOTOR o CACHE)
  02_promedio_por_origen.png  : tiempo total promedio MOTOR vs CACHE (desglosado en cache y motor)
Lo invoca automaticamente el BUSCADOR al terminar; no muestra ventanas.
"""
import json
import os
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")  # sin ventana: solo guarda PNG
import matplotlib.pyplot as plt
from matplotlib.patches import Patch

COLORS = {"MOTOR_BUSQUEDA": "#d9534f", "CACHE": "#2b8cbe"}
LABELS = {"MOTOR_BUSQUEDA": "Motor (MISS)", "CACHE": "Caché (HIT)"}


def read_log(path: Path):
    rows, skipped = [], 0
    with path.open(encoding="utf-8") as stream:
        for line in stream:
            line = line.strip()
            if not line:
                continue
            try:
                row = json.loads(line)
                row["tiempo_total_ms"] = float(row["tiempo_total_ms"])
                row["tiempo_cache_ms"] = float(row["tiempo_cache_ms"])
                row["tiempo_motor_ms"] = float(row["tiempo_motor_ms"])
                if row["origen_respuesta"] in COLORS:
                    rows.append(row)
                else:
                    skipped += 1
            except (ValueError, KeyError):
                skipped += 1
    return rows, skipped


def main() -> int:
    log_value = os.environ.get("PATH_LOG_BUSCADOR")
    out_value = os.environ.get("PATH_GRAFICOS_BUSCADOR")
    if not log_value or not out_value:
        print("Error: defina PATH_LOG_BUSCADOR y PATH_GRAFICOS_BUSCADOR.", file=sys.stderr)
        return 1
    log_path, out = Path(log_value), Path(out_value)
    if not log_path.is_file():
        print(f"Error: el log no existe: {log_path}", file=sys.stderr)
        return 1

    rows, skipped = read_log(log_path)
    if skipped:
        print(f"Aviso: {skipped} líneas inválidas del log fueron omitidas")
    if not rows:
        print("Error: el log no tiene consultas válidas.", file=sys.stderr)
        return 1
    out.mkdir(parents=True, exist_ok=True)

    # Solo las ultimas 30 consultas, para que el grafico se pueda leer
    recent = rows[-30:]
    fig, ax = plt.subplots(figsize=(max(8, len(recent) * 0.45), 5))
    x = range(1, len(recent) + 1)
    bars = ax.bar(x, [r["tiempo_total_ms"] for r in recent],
                  color=[COLORS[r["origen_respuesta"]] for r in recent])
    ax.bar_label(bars, fmt="%.3f", fontsize=7, rotation=90, padding=2)
    ax.set_xticks(list(x))
    ax.set_xticklabels([r["query"] or "(vacía)" for r in recent], rotation=60, ha="right", fontsize=8)
    ax.set(title=f"Tiempo total por consulta (últimas {len(recent)})",
           xlabel="Consulta (en orden de ejecución)", ylabel="Tiempo total (ms)")
    ax.margins(y=0.25)
    ax.legend(handles=[Patch(color=COLORS[o], label=LABELS[o]) for o in COLORS])
    fig.tight_layout()
    fig.savefig(out / "01_tiempos_por_consulta.png", dpi=150)
    plt.close(fig)

    # Promedios por origen, desglosados en tiempo de cache, de motor y el resto (comunicacion por pipes)
    stats = {}
    for origin in COLORS:
        group = [r for r in rows if r["origen_respuesta"] == origin]
        if group:
            n = len(group)
            cache = sum(r["tiempo_cache_ms"] for r in group) / n
            motor = sum(r["tiempo_motor_ms"] for r in group) / n
            total = sum(r["tiempo_total_ms"] for r in group) / n
            stats[origin] = (n, cache, motor, max(total - cache - motor, 0), total)

    fig, ax = plt.subplots(figsize=(7, 5))
    names = [f"{LABELS[o]}\n(n={stats[o][0]})" for o in stats]
    cache_v = [stats[o][1] for o in stats]
    motor_v = [stats[o][2] for o in stats]
    ipc_v = [stats[o][3] for o in stats]
    ax.bar(names, cache_v, color="#74c476", label="Búsqueda en caché")
    ax.bar(names, motor_v, bottom=cache_v, color="#d9534f", label="Procesamiento del motor")
    bottom = [c + m for c, m in zip(cache_v, motor_v)]
    ax.bar(names, ipc_v, bottom=bottom, color="#bdbdbd", label="Comunicación entre procesos (pipes)")
    for i, o in enumerate(stats):
        ax.text(i, stats[o][4], f"{stats[o][4]:.3f} ms", ha="center", va="bottom")
    ax.set(title="Tiempo total promedio según origen de la respuesta", ylabel="Tiempo promedio (ms)")
    ax.margins(y=0.15)
    ax.legend()
    fig.tight_layout()
    fig.savefig(out / "02_promedio_por_origen.png", dpi=150)
    plt.close(fig)

    hits = stats.get("CACHE", (0,))[0]
    print(f"Análisis del buscador: {len(rows)} consultas en el log ({hits} HIT, {len(rows) - hits} MISS)")
    for o, (n, c, m, i, t) in stats.items():
        print(f"  {LABELS[o]}: promedio total {t:.3f} ms (caché {c:.3f}, motor {m:.3f}, pipes {i:.3f})")
    print(f"Gráficos guardados en: {out.resolve()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
