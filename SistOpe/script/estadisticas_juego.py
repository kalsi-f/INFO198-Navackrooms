#!/usr/bin/env python3
# permisos de ejecuciòn
from __future__ import annotations
import os
import sys
from collections import Counter, defaultdict
from datetime import datetime
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import MaxNLocator


FMT = "%Y-%m-%d %H:%M:%S"


def parse_log(path: Path):
    matches = []
    current = None
    issues = []
    with path.open(encoding="utf-8") as stream:
        for line_no, raw in enumerate(stream, 1):
            raw = raw.rstrip("\n")
            if not raw.strip():
                continue
            fields = raw.split(";", 5)
            if len(fields) == 6:
                match_id, stamp, player, team, action, value = fields
            elif len(fields) == 5:
                stamp, player, team, action, value = fields
                match_id = ""
            else:
                issues.append(f"línea {line_no}: se esperaban 5 o 6 campos separados por ';'")
                continue
            try:
                when = datetime.strptime(stamp, FMT)
            except ValueError:
                issues.append(f"línea {line_no}: fecha/hora inválida")
                continue
            if action == "INICIO_PARTIDA":
                if current and current.get("end") is None:
                    issues.append(f"línea {line_no}: partida anterior sin CIERRE; se cierra al iniciar otra")
                try:
                    parsed_id = int(match_id) if match_id else len(matches) + 1
                except ValueError:
                    parsed_id = len(matches) + 1
                current = {"id": parsed_id, "start": when, "end": None,
                           "players": defaultdict(set), "winner": None, "turns": [],
                           "actions": [], "dice": [], "dice_by_player": defaultdict(list),
                           "advances": []}
                matches.append(current)
            if current is None:
                continue
            if player != "SERVIDOR" and team != "-" and action not in {"APERTURA", "CIERRE"}:
                current["players"][team].add(player)
            if action == "TURNO" and player != "SERVIDOR":
                current["turns"].append((when, player))
            elif action == "ACCION":
                current["actions"].append((when, player))
            elif action == "RESULTADO_ACCION":
                try:
                    roll = int(value)
                    current["dice"].append(roll)
                    current["dice_by_player"][player].append(roll)
                except ValueError:
                    issues.append(f"línea {line_no}: resultado de dado no numérico")
            elif action == "RESULTADO_FINAL":
                if value.startswith("Gana equipo "):
                    current["winner"] = value[len("Gana equipo "):].strip()
                elif team != "-":
                    current["winner"] = team
            elif action == "AVANCE":
                # valor "0 -> 3": posicion del equipo antes y despues del lanzamiento
                try:
                    before, after = (int(x) for x in value.split("->"))
                    current["advances"].append((when, team, before, after))
                except ValueError:
                    issues.append(f"línea {line_no}: AVANCE con formato inválido (se espera 'a -> b')")
            elif action == "CIERRE":
                current["end"] = when
    return matches, issues


def main() -> int:
    log_value = os.environ.get("PATH_LOG_JUEGO") or os.environ.get("GAME_LOG_FILE")
    out_value = os.environ.get("PATH_GRAFICOS_JUEGO", "db/resultados/estadisticas_juego")
    if not log_value:
        print("Error: defina PATH_LOG_JUEGO o GAME_LOG_FILE.", file=sys.stderr)
        return 2
    path = Path(log_value).expanduser()
    if not path.is_file() or not os.access(path, os.R_OK):
        print(f"Error: el log no existe o no se puede leer: {path}", file=sys.stderr)
        return 2
    matches, issues = parse_log(path)
    for issue in issues:
        print(f"Aviso: {issue}")
    finished = [m for m in matches if m["end"]]
    if not matches:
        print("Error: no se identificaron partidas; se requiere el evento INICIO_PARTIDA.", file=sys.stderr)
        return 2
    if not finished:
        print("Error: no hay partidas finalizadas; duración y victorias no se pueden calcular.", file=sys.stderr)
        return 2
    if not any(m["winner"] for m in finished):
        print("Aviso: faltan ganadores en el log; la estadística de victorias quedará vacía.")
    if not any(m["dice"] for m in matches):
        print("Aviso: faltan resultados de dado; las estadísticas de dados quedarán vacías.")

    out = Path(out_value).expanduser()
    out.mkdir(parents=True, exist_ok=True)
    plt.rcParams.update({"figure.figsize": (10, 5.5), "axes.grid": True, "grid.alpha": .25})
    
    # GRAFICO 1 : Distribución de resultados de dado por jugador 
    rolls_by_player = defaultdict(list)
    for match in matches:
        for player, rolls in match["dice_by_player"].items():
            rolls_by_player[player].extend(rolls)
    players_with_rolls = sorted(rolls_by_player)
    fig, ax = plt.subplots()
    if players_with_rolls:
        ax.boxplot([rolls_by_player[p] for p in players_with_rolls],
                   showmeans=True, patch_artist=True,
                   boxprops={"facecolor": "#d9e9f7"}, medianprops={"color": "#e07b24", "linewidth": 2})
        # Etiquetas aparte: boxplot(labels=...) cambio de nombre entre versiones de matplotlib
        ax.set_xticks(range(1, len(players_with_rolls) + 1), players_with_rolls)
    else:
        ax.text(.5, .5, "No hay resultados de dado asociados a jugadores", ha="center", va="center")
        ax.set_axis_off()
    ax.set(title="Distribución de resultados del dado por jugador", xlabel="Jugador",
           ylabel="Resultado del dado (caras)")
    fig.tight_layout(); fig.savefig(out / "01_distribucion_dado_por_jugador.png", dpi=150); plt.close(fig)

    # GRAFICO 2: Victorias y porcentaje por equipo
    wins = Counter(m["winner"] for m in finished if m["winner"])
    fig, ax = plt.subplots()
    if wins:
        labels, counts = zip(*sorted(wins.items()))
        ax.pie(counts, labels=[f"{t}: {n} ({n / len(finished) * 100:.1f}%)" for t, n in zip(labels, counts)],
               autopct="%1.1f%%", startangle=90)
        ax.set_title(f"Partidas ganadas por equipo (n={len(finished)} finalizadas)")
    else:
        ax.text(.5, .5, "El log no registra ganadores", ha="center", va="center"); ax.set_axis_off()
    fig.tight_layout(); fig.savefig(out / "02_partidas_ganadas.png", dpi=150); plt.close(fig)

    # GRAFICO 3: Duración desde INICIO_PARTIDA hasta CIERRE
    durations = [(m["id"], (m["end"] - m["start"]).total_seconds() / 60) for m in finished]
    fig, ax = plt.subplots()
    match_ids = [x[0] for x in durations]
    duration_values = [x[1] for x in durations]
    average_duration = sum(duration_values) / len(duration_values)
    ax.plot(match_ids, duration_values, marker="o", linestyle="-", color="#3478c8", label="Duración")
    ax.axhline(average_duration, color="#ed8b32", linestyle="--",
               label=f"Promedio ({average_duration:.1f} min)")
    ax.set(title="Duración de partidas (inicio a cierre)", xlabel="Partida", ylabel="Duración (minutos)")
    ax.legend()
    fig.tight_layout(); fig.savefig(out / "03_duracion_partidas.png", dpi=150); plt.close(fig)

    # GRAFICO 4: Frecuencia de resultados del dado
    dice = Counter(v for m in matches for v in m["dice"])
    fig, ax = plt.subplots()
    if dice:
        ax.bar([str(k) for k in sorted(dice)], [dice[k] for k in sorted(dice)])
    else:
        ax.text(.5, .5, "No hay eventos RESULTADO_ACCION", ha="center", va="center"); ax.set_axis_off()
    ax.set(title="Frecuencia de resultados de lanzamientos", xlabel="Resultado del dado (caras)", ylabel="Frecuencia (lanzamientos)")
    fig.tight_layout(); fig.savefig(out / "04_resultados_dado.png", dpi=150); plt.close(fig)

    # GRAFICO 5: Avance aportado: suma de los resultados de dado por jugador
    contribution = Counter()
    for match in matches:
        for player, rolls in match["dice_by_player"].items():
            contribution[player] += sum(rolls)
    fig, ax = plt.subplots()
    if contribution:
        names, totals = zip(*sorted(contribution.items()))
        ax.bar(names, totals, color="#3478c8")
    else:
        ax.text(.5, .5, "No hay lanzamientos para calcular el aporte", ha="center", va="center")
        ax.set_axis_off()
    ax.set(title="Avance aportado por jugador", xlabel="Jugador", ylabel="Avance acumulado (casillas)")
    fig.tight_layout(); fig.savefig(out / "05_avance_aportado_por_jugador.png", dpi=150); plt.close(fig)

    # GRAFICO 6: Tiempo de respuesta = hora de la ACCION - hora del TURNO del mismo jugador
    response_by_player = defaultdict(list)
    for match in matches:
        events = sorted([(t, "TURNO", p) for t, p in match["turns"]] +
                        [(t, "ACCION", p) for t, p in match["actions"]])
        turn_start = {}
        for when, kind, player in events:
            if kind == "TURNO":
                turn_start[player] = when
            elif player in turn_start:
                response_by_player[player].append((when - turn_start.pop(player)).total_seconds())
    players_rt = sorted(response_by_player)
    fig, ax = plt.subplots()
    if players_rt:
        data = [response_by_player[p] for p in players_rt]
        ax.boxplot(data, showmeans=True, patch_artist=True,
                   boxprops={"facecolor": "#e3f1e4"}, medianprops={"color": "#c0392b", "linewidth": 2},
                   meanprops={"marker": "D", "markerfacecolor": "#1d2bd8", "markeredgecolor": "#1d2bd8"})
        ax.set_xticks(range(1, len(players_rt) + 1),
                      [f"{p}\n(n={len(response_by_player[p])}, prom. {sum(response_by_player[p]) / len(response_by_player[p]):.1f} s)"
                       for p in players_rt])
    else:
        ax.text(.5, .5, "Faltan eventos TURNO/ACCION para calcular tiempos", ha="center", va="center")
        ax.set_axis_off()
    ax.set(title="Tiempo de respuesta de jugadores (inicio del turno a lanzamiento)",
           xlabel="Jugador", ylabel="Tiempo de respuesta (segundos)")
    fig.tight_layout(); fig.savefig(out / "06_tiempo_respuesta.png", dpi=150); plt.close(fig)

    # GRAFICO 7: Evolucion de la carrera: posicion de cada equipo despues de cada lanzamiento, una partida por panel
    with_advances = [m for m in finished if m["advances"]]
    goal = int(os.environ.get("GAME_BOARD_GOAL", "0") or 0)
    if with_advances:
        cols = min(5, len(with_advances))
        rows = (len(with_advances) + cols - 1) // cols
        fig, axes = plt.subplots(rows, cols, figsize=(3.2 * cols, 2.9 * rows + 0.8), sharey=True, squeeze=False)
        teams_all = sorted({team for m in with_advances for _, team, _, _ in m["advances"]})
        colors = dict(zip(teams_all, ["#1d2bd8", "#e07b24", "#2e9e5b", "#c0392b"] * 4))
        for ax, match in zip(axes.flat, with_advances):
            for team in teams_all:
                points = [(0, 0)]
                for i, (_, t, _, after) in enumerate(match["advances"], 1):
                    if t == team:
                        points.append((i, after))
                if len(points) > 1:
                    xs, ys = zip(*points)
                    ax.step(xs, ys, where="post", color=colors[team], linewidth=2, label=team)
            if goal:
                ax.axhline(goal, color="gray", linestyle="--", linewidth=1)
            ax.set_title(f"Partida {match['id']} · gana {match['winner'] or '?'}", fontsize=10)
            ax.set_xlabel("Lanzamiento", fontsize=9)
            ax.xaxis.set_major_locator(MaxNLocator(integer=True))
        for ax in axes.flat[len(with_advances):]:
            ax.set_axis_off()
        for ax in axes[:, 0]:
            ax.set_ylabel("Casilla")
        handles, labels = axes.flat[0].get_legend_handles_labels()
        if goal:
            handles.append(plt.Line2D([], [], color="gray", linestyle="--")); labels.append(f"Meta ({goal})")
        fig.legend(handles, labels, loc="upper right", ncol=len(labels))
        fig.suptitle("Evolución de la carrera por partida", x=0.01, ha="left", fontsize=13)
        fig.tight_layout(rect=(0, 0, 1, 0.95))
    else:
        fig, ax = plt.subplots()
        ax.text(.5, .5, "No hay eventos AVANCE para reconstruir la carrera", ha="center", va="center")
        ax.set_axis_off()
    fig.savefig(out / "07_evolucion_carrera.png", dpi=150); plt.close(fig)

    player_count = len({p for m in matches for group in m["players"].values() for p in group})
    team_count = len({team for m in matches for team in m["players"]})
    event_count = sum(1 for line in path.open(encoding="utf-8") if line.strip())
    print(f"Archivo procesado: {path}")
    print(f"Partidas identificadas: {len(matches)} ({len(finished)} finalizadas); jugadores: {player_count}; equipos: {team_count}; eventos: {event_count}")
    print("Estadísticas generadas: distribución de dados por jugador, victorias, duración, frecuencia de dados y avance aportado por jugador, tiempo de respuesta y evolución de la carrera.")
    print(f"Gráficos generados: 7; ubicación: {out.resolve()}")
    return 0


if __name__ == "__main__":
    code = main()
    # El menu C++ limpia la pantalla al volver: pausa para que se alcance a leer el resumen (2.B.10)
    if sys.stdin.isatty():
        input("Presione ENTER para continuar...")
    raise SystemExit(code)
