# Contract: Panel UART (Main Brew Logic consumer)

Джерело істини протоколу: [`docs/button-panel-protocol.md`](../../../docs/button-panel-protocol.md).

Класифікатор жестів еспресо-кнопок: [`panel-gestures.md`](./panel-gestures.md).

Цей файл фіксує **поведінку основної плати** як споживача/виробника кадрів у фічі `001-main-brew-logic`.

**Прошивка панелі `011` змінюється разом з основною** (clarify 2026-12-27 / 2026-12-30, FR-038). Поточна робоча основна прошивка — `scripts/015_feedforward_pid.cpp` (нащадок `013` + feed-forward + `002`).

## Link

| Param | Value |
| --- | --- |
| UART | 8N1, 19200 |
| Main RX | D9 ← Panel D6 |
| Main TX | D8 → Panel D5 |
| Frame | ASCII code ≤3 chars + `\n` |
| USB debug | 115200 (не частина міжплатного контракту) |

## Ingress (panel → main)

| Code | Meaning | Main action (by state) |
| --- | --- | --- |
| `B1` | Одиночне «1 еспресо» **після** класифікації на панелі | З `ESPRESSO_READY` → cold flush (`P11`); у `COLD_FLUSH` → stop (`P10`); у `HS1`/`HS0`/`SS*` → `coolOrReady()`/`LT1`; у `BREW_2`/`STEAM_COOL`/`ESPRESSO_HEAT` → ignore |
| `B2` | Confirmed press «2 еспресо» **одразу** (без класифікації double/long) | З `ESPRESSO_READY` → brew 2 (`P21`); у `BREW_2` → stop (`P20`); у `HS1`/`HS0`/`SS*` → `coolOrReady()`/`LT1`; інакше ignore за матрицею FSM |
| `D1` | Подвійне «1» | **Ignore** у цій фічі (без помпи / режиму / індикації) |
| `L1` | Довге «1» | **Ignore** у цій фічі |
| `D2`/`L2` | Панель **не** шле | Якщо кадр усе ж прийде — ignore, не як `B2` |
| `B3` | Press «пар» | З ready/heat → arm hold (`002` на `015`); short vs hold вирішує основна за `R3`. У `001`-only/`013` без hold: ready/cool → `enterSteam()`. У `HS*`/`SS*` → **ignore** |
| `R3` | Release «пар» | Hold-логіка основної (`002`/`015`); без активного hold — no-op |

Основна плата MUST NOT повторно вимірювати `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS`.

`B1` більше **не** є rising-edge: кадр приходить лише коли панель підтвердила одиночний жест «1». `B2` знову є confirmed press «2» після debounce.

## Egress (main → panel)

| Code | When main MUST send |
| --- | --- |
| `HE1` | Enter espresso heat (power-on and re-heat if still cold) |
| `HE0` | Ready criterion met after espresso heat |
| `P11`/`P10` | Start/stop **cold flush** (не еспресо з преінфузією) |
| `P21`/`P20` | Start/stop 2 espresso |
| `HS1`/`HS0` | Steam heat start / steam ready at target |
| `SS1`/`SS0` | Steam flow start/stop **from handle only** |
| `LT1`/`LT0` | Cool path after steam exit via `B1`/`B2` (protocol: LED3 double-blink / off) |
| `DC1`/`DC0`/`DC2`/`DCX` | Decalc reminder / program / clear (як у чинному протоколі; `DC2`/`DCX` — `002`) |

LED як і раніше керує **лише** основна плата.

## Feature-specific overrides vs protocol examples

1. У прикладі протоколу повторне `B3` у «пар готовий» може вести до `SS1`.  
   **У цій фічі**: `SS1` лише від відкриття ручки пари; `B3` у `HS0`/`HS1`/`SS*` **ігнорується**.
2. `P11`/`P10` у цій фічі означають **холодний пролив**, не порцію еспресо з преінфузією.
3. `LT1` індикація — **лише** чинний протокол (LED3); одночасне мигання LED1+LED2 **не** вимагається.
4. `D1`/`L1` не змінюють LED самі по собі: панель лише шле подію; основна в цій фічі ігнорує. `D2`/`L2` панель не шле.

## Service Serial (USB → main)

| Command | Effect |
| --- | --- |
| `DC0` | Clear decalc: send `DC0` to panel, reset EEPROM interval |
| `DC1` (optional test) | Force send `DC1` / latch (стенд) |

Невідомі коди — ігнор (лог у USB).

## Pairing (FR-038)

| Панель | Основна | Приймання |
| --- | --- | --- |
| Оновлена (`B1` classified + `D1`/`L1`; `B2` immediate; без `D2`/`L2`) | Оновлена (парсер `D1`/`L1`; `B2` одразу) | Так |
| Стара (`B*` rising edge, без класифікатора) | Нова | Ні |
| Панель 2026-12-27 (`B2` після класифікації + `D2`/`L2`) | Нова | Ні |
| Нова | Стара | Ні |
