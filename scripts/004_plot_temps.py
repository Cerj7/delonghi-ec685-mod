#!/usr/bin/env python3
"""
Live-графіки з прошивки 013: температури термоблока (Tt) і води в бачку (Tw)
та накопичений об’єм флоуметра flow_ml. Підтримує також діагностичний скетч
004_dual_thermocouple.cpp (там немає flow_ml — нижній графік лишається порожнім).
З --save у CSV пишуться всі поля рядка logSerial() Serial Monitor.

Залежності:
  pip install pyserial matplotlib
  # для вікна графіка потрібен GUI-бекенд (один з):
  pip install PyQt5
  # або системний python з tk: sudo apt install python3-tk

Приклад:
  python3 scripts/004_plot_temps.py --port /dev/ttyUSB0
  python3 scripts/004_plot_temps.py --port COM3 --save
  python3 scripts/004_plot_temps.py --port /dev/ttyUSB0 --save --outdir logs
"""

from __future__ import annotations

import argparse
import csv
import math
import sys
from collections import deque
from datetime import datetime
from pathlib import Path

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    print("Потрібен pyserial: pip install pyserial", file=sys.stderr)
    sys.exit(1)

try:
    import matplotlib
except ImportError:
    print("Потрібен matplotlib: pip install matplotlib", file=sys.stderr)
    sys.exit(1)


def _configure_matplotlib_backend() -> str:
    """Обрати інтерактивний бекенд ДО імпорту pyplot, інакше plt.show() нічого не покаже."""
    preferred = ("QtAgg", "Qt5Agg", "TkAgg", "GTK4Agg", "GTK3Agg")
    errors: list[str] = []
    for name in preferred:
        try:
            matplotlib.use(name, force=True)
            return name
        except Exception as exc:  # noqa: BLE001 — перебираємо бекенди
            errors.append(f"{name}: {exc}")

    current = matplotlib.get_backend()
    print(
        "Немає GUI-бекенду для вікна графіка (зараз: "
        f"{current}).\n"
        "У venv поставте, наприклад:\n"
        "  pip install PyQt5\n"
        "або використовуйте системний Python з tkinter:\n"
        "  sudo apt install python3-tk\n"
        "CSV з --save все одно можна писати, але живе вікно не відкриється.",
        file=sys.stderr,
    )
    for line in errors:
        print(f"  - {line}", file=sys.stderr)
    return current


_BACKEND = _configure_matplotlib_backend()

try:
    import matplotlib.pyplot as plt
    from matplotlib.animation import FuncAnimation
    from matplotlib.ticker import MultipleLocator
except ImportError:
    print("Потрібен matplotlib: pip install matplotlib", file=sys.stderr)
    sys.exit(1)


WINDOW_S = 90.0
BAUD = 115200
# Порядок колонок CSV як у рядку Serial Monitor (013, плюс поля 015).
CSV_FIELD_ORDER = (
    "t_ms",
    "T_now",
    "T_tar",
    "water_C",
    "inlet_C",
    "brew_ml_s",
    "brew_ff_pct",
    "valve",
    "Heat",
    "flow_ml",
    "P_now",
    "P_tar",
)


def list_serial_ports() -> None:
    ports = list(list_ports.comports())
    if not ports:
        print("Серійних портів не знайдено.")
        return
    print("Доступні порти:")
    for p in ports:
        print(f"  {p.device:20s}  {p.description}")


def parse_float(token: str) -> float:
    token = token.strip()
    if token.lower() == "nan" or token == "":
        return float("nan")
    return float(token)


def parse_telemetry_fields(line: str) -> dict[str, str]:
    """Розібрати всі поля рядка logSerial() Serial Monitor (013 / 015)."""
    tokens = line.split()
    fields: dict[str, str] = {}
    i = 0
    while i < len(tokens):
        token = tokens[i]
        if token == "V" and i + 1 < len(tokens) and tokens[i + 1] in ("open", "close"):
            fields["valve"] = tokens[i + 1]
            i += 2
            continue
        if "=" in token:
            key, raw = token.split("=", 1)
            if raw.endswith("%"):
                raw = raw[:-1]
            fields[key] = raw
        i += 1
    return fields


def parse_brew_sample(line: str) -> tuple[int, float, float, dict[str, str]]:
    """Зчитати час, обидві температури й решту полів з рядка logSerial()."""
    fields = parse_telemetry_fields(line)
    return (
        int(fields["t_ms"]),
        parse_float(fields["T_now"]),
        parse_float(fields["water_C"]),
        fields,
    )


def csv_columns_for(fields: dict[str, str]) -> list[str]:
    ordered = [name for name in CSV_FIELD_ORDER if name in fields]
    ordered.extend(name for name in fields if name not in ordered)
    return ordered


def csv_cell(raw: str) -> str:
    if raw.strip().lower() == "nan" or raw == "":
        return ""
    return raw


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Live plot of EC685 thermoblock/tank temperatures and flow_ml",
    )
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0 or COM3")
    parser.add_argument("--baud", type=int, default=BAUD)
    parser.add_argument("--window", type=float, default=WINDOW_S, help="Seconds of history (default %(default)g)")
    parser.add_argument(
        "--save",
        action="store_true",
        help="Append all Serial Monitor telemetry fields to a CSV file",
    )
    parser.add_argument("--outdir", default="logs", help="Directory for CSV when --save")
    parser.add_argument("--list-ports", action="store_true", help="List serial ports and exit")
    args = parser.parse_args()

    if args.list_ports:
        list_serial_ports()
        return 0

    if not args.port:
        list_serial_ports()
        print("\nВкажіть порт: --port /dev/ttyUSB0", file=sys.stderr)
        return 1

    csv_file = None
    csv_writer = None
    csv_columns: list[str] | None = None
    if args.save:
        outdir = Path(args.outdir)
        outdir.mkdir(parents=True, exist_ok=True)
        stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        path = outdir / f"temps_{stamp}.csv"
        csv_file = path.open("w", newline="")
        csv_writer = csv.writer(csv_file)
        print(f"Збереження у {path}")

    ser = serial.Serial(args.port, args.baud, timeout=0.2)
    # Nano після відкриття порту часто ресетиться
    ser.reset_input_buffer()

    t_rel = deque()  # секунди від першої точки Tt
    y_tt = deque()
    y_tw = deque()
    y_flow = deque()
    t0_ms: int | None = None
    legacy_tw = math.nan

    fig, (ax, ax_flow) = plt.subplots(
        2,
        1,
        sharex=True,
        figsize=(10, 7.2),
        gridspec_kw={"height_ratios": (1.7, 1)},
    )
    (line_tt,) = ax.plot([], [], color="#c0392b", lw=1.5, label="Tt · термоблок")
    (line_tw,) = ax.plot([], [], color="#2980b9", lw=1.5, label="Tw · вода в бачку")
    ax.set_ylabel("Температура, °C")
    ax.legend(loc="upper right")
    # Підписи кожні 5 °C (…75, 80, 85…); пунктирна сітка на кожен градус.
    ax.yaxis.set_major_locator(MultipleLocator(5))
    ax.yaxis.set_minor_locator(MultipleLocator(1))
    ax.grid(True, which="major", axis="y", alpha=0.45)
    ax.grid(True, which="minor", axis="y", linestyle="--", alpha=0.35)
    ax.grid(True, which="major", axis="x", alpha=0.3)

    (line_flow,) = ax_flow.plot(
        [],
        [],
        color="#16a085",
        lw=1.5,
        label="flow_ml · об’єм",
    )
    ax_flow.set_ylabel("Об’єм, мл")
    ax_flow.set_xlabel("час, с (вікно {:.0f} с)".format(args.window))
    ax_flow.legend(loc="upper left")
    ax_flow.xaxis.set_major_locator(MultipleLocator(5))
    ax_flow.grid(True, which="major", axis="y", alpha=0.45)
    ax_flow.grid(True, which="major", axis="x", alpha=0.3)
    fig.suptitle(f"EC685 — {args.port}")
    fig.tight_layout()

    def write_csv_row(columns: list[str], values: list[object]) -> None:
        nonlocal csv_columns
        if csv_writer is None or csv_file is None:
            return
        if csv_columns is None:
            csv_columns = columns
            csv_writer.writerow(columns + ["wall_time"])
        csv_writer.writerow(values + [datetime.now().isoformat(timespec="milliseconds")])
        csv_file.flush()

    def ingest() -> None:
        nonlocal t0_ms, legacy_tw
        while ser.in_waiting:
            raw = ser.readline().decode("utf-8", errors="ignore").strip()
            if not raw:
                continue

            telemetry: dict[str, str] | None = None
            try:
                if raw.startswith("t_ms="):
                    t_ms, tt, tw, telemetry = parse_brew_sample(raw)
                elif raw.startswith("# Tw,"):
                    _, _, value = raw.split(",")
                    legacy_tw = parse_float(value)
                    continue
                elif raw[0].isdigit():
                    stamp, value = raw.split(",")
                    t_ms, tt, tw = int(stamp), parse_float(value), legacy_tw
                else:
                    continue
            except (KeyError, ValueError):
                continue

            # Після перезапуску Nano millis() знову відлічується від нуля.
            if t0_ms is None or (t_rel and (t_ms - t0_ms) / 1000.0 < t_rel[-1]):
                t_rel.clear()
                y_tt.clear()
                y_tw.clear()
                y_flow.clear()
                t0_ms = t_ms
            rel = (t_ms - t0_ms) / 1000.0
            flow = math.nan
            if telemetry is not None and "flow_ml" in telemetry:
                try:
                    flow = parse_float(telemetry["flow_ml"])
                except ValueError:
                    flow = math.nan
            t_rel.append(rel)
            y_tt.append(tt)
            y_tw.append(tw)
            y_flow.append(flow)

            cutoff = rel - args.window
            while t_rel and t_rel[0] < cutoff:
                t_rel.popleft()
                y_tt.popleft()
                y_tw.popleft()
                y_flow.popleft()

            if csv_writer is not None:
                if telemetry is not None:
                    columns = csv_columns if csv_columns is not None else csv_columns_for(telemetry)
                    write_csv_row(columns, [csv_cell(telemetry.get(name, "")) for name in columns])
                else:
                    tw_out = "" if math.isnan(tw) else tw
                    tt_out = "" if math.isnan(tt) else tt
                    write_csv_row(["t_ms", "Tt_C", "Tw_C"], [int(t_ms), tt_out, tw_out])

    def on_frame(_frame: int):
        ingest()
        if not t_rel:
            return line_tt, line_tw, line_flow

        xs = list(t_rel)
        line_tt.set_data(xs, list(y_tt))
        line_tw.set_data(xs, list(y_tw))
        line_flow.set_data(xs, list(y_flow))

        xmin = max(0.0, xs[-1] - args.window)
        xmax = max(args.window, xs[-1])
        ax.set_xlim(xmin, xmax)

        vals = [v for series in (y_tt, y_tw) for v in series if math.isfinite(v)]
        if vals:
            pad = max(1.0, (max(vals) - min(vals)) * 0.1)
            # Цілі межі, щоб горизонтальні лінії сітки збігалися з цілими °C.
            y_lo = math.floor(min(vals) - pad)
            y_hi = math.ceil(max(vals) + pad)
            if y_hi <= y_lo:
                y_hi = y_lo + 1
            ax.set_ylim(y_lo, y_hi)

        flow_vals = [v for v in y_flow if math.isfinite(v)]
        if flow_vals:
            lo = min(flow_vals)
            hi = max(flow_vals)
            pad = max(1.0, (hi - lo) * 0.1)
            # Накопичений об’єм зазвичай від нуля; так зручніше читати порцію.
            y_lo = 0.0 if lo >= 0.0 else math.floor(lo - pad)
            y_hi = math.ceil(hi + pad)
            if y_hi <= y_lo:
                y_hi = y_lo + 1
            ax_flow.set_ylim(y_lo, y_hi)

        return line_tt, line_tw, line_flow

    # Тримати посилання на anim до кінця plt.show(), інакше GC знесе анімацію.
    anim = FuncAnimation(fig, on_frame, interval=200, blit=False, cache_frame_data=False)

    backend = matplotlib.get_backend().lower()
    if backend == "agg" or not hasattr(fig.canvas, "manager"):
        print(
            f"Бекенд '{matplotlib.get_backend()}' неінтерактивний — вікно не відкриється.\n"
            "Поставте GUI: pip install PyQt5  (або python3-tk для системного Python).",
            file=sys.stderr,
        )
        ser.close()
        if csv_file is not None:
            csv_file.close()
        return 1

    print(f"Графік: бекенд {_BACKEND}. Закрийте вікно, щоб вийти.")
    try:
        plt.show()
    finally:
        del anim
        ser.close()
        if csv_file is not None:
            csv_file.close()

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
