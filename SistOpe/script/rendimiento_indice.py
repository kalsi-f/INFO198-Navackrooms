#!/usr/bin/env python3
"""Rendimiento del indice invertido paralelo (Entrega 4, Problema 2 parte A).

Lee el log CSV del coordinador (PATH_LOG_RENDIMIENTO), calcula indicadores y guarda en
PATH_GRAFICOS_RENDIMIENTO:
  01_tiempo_vs_threads.png  (obligatorio) tiempo total vs cantidad de threads
  02_speedup.png            speedup = T1 / Tp, comparado con el ideal (= p)
  03_productividad.png      productividad = libros / tiempo
Lo invoca automaticamente el coordinador (target/util/rendimiento); no muestra ventanas.
"""
import csv
import os
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")  # sin ventana: solo guarda PNG
import matplotlib.pyplot as plt


def read_log(path: Path):
    rows = []
    with path.open(encoding="utf-8") as stream:
        for row in csv.DictReader(stream, delimiter=";"):
            try:
                rows.append({"threads": int(row["threads"]), "libros": int(row["libros"]),
                             "tiempo": float(row["tiempo_s"])})
            except (ValueError, KeyError, TypeError):
                print(f"Aviso: fila inválida omitida: {row}")
    return sorted(rows, key=lambda r: r["threads"])


def main() -> int:
    log_value = os.environ.get("PATH_LOG_RENDIMIENTO")
    out_value = os.environ.get("PATH_GRAFICOS_RENDIMIENTO")
    if not log_value or not out_value:
        print("Error: defina PATH_LOG_RENDIMIENTO y PATH_GRAFICOS_RENDIMIENTO.", file=sys.stderr)
        return 1
    log_path, out = Path(log_value), Path(out_value)
    if not log_path.is_file():
        print(f"Error: el log no existe: {log_path}", file=sys.stderr)
        return 1

    rows = read_log(log_path)
    if not rows:
        print("Error: el log no tiene ejecuciones válidas.", file=sys.stderr)
        return 1
    out.mkdir(parents=True, exist_ok=True)

    threads = [r["threads"] for r in rows]
    times = [r["tiempo"] for r in rows]
    books = rows[0]["libros"]
    labels = [str(t) for t in threads]  # eje categorico: 1, 2, 4, 8, 16 quedan equiespaciados

    # Speedup respecto de la ejecucion con 1 thread (o la de menos threads si no hay 1)
    base = rows[0]
    speedup = [base["tiempo"] / t for t in times]
    productivity = [r["libros"] / r["tiempo"] for r in rows]

    # 1. Tiempo vs threads (obligatorio)
    fig, ax = plt.subplots(figsize=(7, 5))
    ax.plot(labels, times, marker="o", color="#2b8cbe")
    for x, y in zip(labels, times):
        ax.annotate(f"{y:.3f} s", (x, y), textcoords="offset points", xytext=(0, 8), ha="center")
    best = min(rows, key=lambda r: r["tiempo"])
    ax.set(title=f"Tiempo de procesamiento · {books} libros", xlabel="Threads (N_THREADS)", ylabel="Tiempo total (s)")
    ax.margins(y=0.2)
    ax.grid(alpha=0.3)
    fig.tight_layout()
    fig.savefig(out / "01_tiempo_vs_threads.png", dpi=150)
    plt.close(fig)

    # 2. Speedup obtenido vs ideal
    fig, ax = plt.subplots(figsize=(7, 5))
    ax.plot(threads, [t / base["threads"] for t in threads], "--", color="gray", label="Ideal (lineal)")
    ax.plot(threads, speedup, marker="o", color="#e6550d", label="Obtenido")
    for x, y in zip(threads, speedup):
        ax.annotate(f"{y:.2f}", (x, y), textcoords="offset points", xytext=(0, 8), ha="center")
    ax.set(title=f"Factor de aceleración (speedup = T{base['threads']} / Tp)", xlabel="Threads", ylabel="Speedup")
    ax.set_xticks(threads)
    ax.grid(alpha=0.3)
    ax.legend()
    fig.tight_layout()
    fig.savefig(out / "02_speedup.png", dpi=150)
    plt.close(fig)

    # 3. Productividad
    fig, ax = plt.subplots(figsize=(7, 5))
    bars = ax.bar(labels, productivity, color="#31a354")
    ax.bar_label(bars, fmt="%.1f")
    ax.set(title="Productividad", xlabel="Threads", ylabel="Libros / s")
    ax.margins(y=0.15)
    fig.tight_layout()
    fig.savefig(out / "03_productividad.png", dpi=150)
    plt.close(fig)

    print("Indicadores:")
    print(f"  {'Threads':>7} {'Tiempo (s)':>11} {'Speedup':>8} {'Libros/s':>9}")
    for r, s, p in zip(rows, speedup, productivity):
        print(f"  {r['threads']:>7} {r['tiempo']:>11.4f} {s:>8.2f} {p:>9.1f}")
    print(f"  Menor tiempo: {best['tiempo']:.4f} s con {best['threads']} threads")
    print(f"Gráficos guardados en: {out.resolve()} (3 PNG)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
