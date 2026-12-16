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
                           "actions": [], "dice": [], "dice_by_player": defaultdict(list)}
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

    player_count = len({p for m in matches for group in m["players"].values() for p in group})
    team_count = len({team for m in matches for team in m["players"]})
    event_count = sum(1 for line in path.open(encoding="utf-8") if line.strip())
    print(f"Archivo procesado: {path}")
    print(f"Partidas identificadas: {len(matches)} ({len(finished)} finalizadas); jugadores: {player_count}; equipos: {team_count}; eventos: {event_count}")
    print("Estadísticas generadas: distribución de dados por jugador, victorias, duración, frecuencia de dados y avance aportado por jugador.")
    print(f"Gráficos generados: 5; ubicación: {out.resolve()}")
    return 0


if __name__ == "__main__":
    code = main()
    # El menu C++ limpia la pantalla al volver: pausa para que se alcance a leer el resumen (2.B.10)
    if sys.stdin.isatty():
        input("Presione ENTER para continuar...")
    raise SystemExit(code)
