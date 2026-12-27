# Implementation Plan: Main Brew Logic (EC685)

**Branch**: `predict-pid-control` (артефакти фічі: `specs/001-main-brew-logic`) | **Date**: 2026-12-27 (plan refresh: espresso gestures on panel) | **Spec**: [spec.md](./spec.md)

**Input**: Feature specification from `/specs/001-main-brew-logic/spec.md`

**Note**: This template is filled in by the `/speckit-plan` command; its definition describes the execution workflow.

## Summary

Базова прошивка основної Arduino Nano відтворює штатну поведінку EC685: розігрів еспресо → готовність → **холодний пролив (`B1`)** / **еспресо з преінфузією (`B2`)** → пар → охолодження (`LT1`) → нагадування декальцинації. Поточна робоча основна плата — `scripts/015_feedforward_pid.cpp` (нащадок `013` + feed-forward + програма `002`).

**Clarify/plan 2026-12-27 — жести еспресо-кнопок**:
- Плата кнопок `011` класифікує одиночне / подвійне / довге натискання «1» і «2».
- Коди: `B1`/`B2` = одиночне після класифікації; `D1`/`D2` = подвійне; `L1`/`L2` = довге; `B3`/`R3` без змін.
- `B*` шлеться лише коли жест уже не може стати double/long.
- `D*`/`L*` у цій фічі основна **ігнорує**; дії жестів — окрема майбутня специфікація.
- Утримання «пар» 1 с / 10 с і далі міряє основна плата.
- Поставка — **пара** оновлених прошивок `011` + `015`.
- Вікно double і поріг long — іменовані константи на початку `011`: `BTN_DOUBLE_CLICK_MS = 600`, `BTN_LONG_PRESS_MS = 2000`.

Попередні рішення 2026-11-15 (dual steam targets, pot ranges, OLED labels FR-008/029/034, стендові ПІ не відкочувати) лишаються чинними. На `015` парові/cutoff/flush значення можуть відрізнятись від історичних дефолтів `013` — source of truth = Tunables у відповідному скетчі.

## Technical Context

**Language/Version**: C++ (Arduino AVR toolchain / Arduino IDE), ATmega328P

**Primary Dependencies**: Adafruit GFX, Adafruit SSD1306, Adafruit MAX6675, AC_dimmer, NeoSWSerial (`015`) / SoftwareSerial (`011`/`013`), avr/wdt, EEPROM

**Storage**: EEPROM uptime/`dcLatched` з `001`; `002` не персистить фазу програми

**Testing**: Ручний стенд двох Nano; USB Serial 115200; [quickstart.md](./quickstart.md); класифікатор жестів перевіряється на панелі + лог основної

**Target Platform**: Arduino Nano v3 (ATmega328P), DeLonghi EC685 (мод)

**Project Type**: Embedded firmware (пара скетчів + docs)

**Performance Goals**: Зупинка/старт повторним одиночним `B1`/`B2` ≤ `BTN_DOUBLE_CLICK_MS` + debounce + UART (SC-003); `L*` у момент `BTN_LONG_PRESS_MS` ± `BTN_GESTURE_TOL_MS`; `D*` на початку другого press у вікні ± допуск; steam/handle SLA 300 мс без змін; OLED як раніше

**Constraints**: Flash Nano (`015` уже близько ліміту — класифікація на панелі); `LINK_CODE_MAX_LEN=3`; без `delay()` у класифікаторі; `B3`/`R3` і hold 1 с / 10 с не переносити на панель; змішані пари прошивок поза прийманням; літерали `600`/`2000` заборонені в тілі `011`

**Scale/Scope**: Оновлення `011` (класифікатор + 2 tunables) + `015` (парсер/ignore `D*`/`L*`) + docs/contracts; `013`/`012` — якщо ще збираються; дії `D*`/`L*` out of scope

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

Конституція: `.specify/memory/constitution.md` **v1.0.0** (ratified 2026-11-11).

| Gate | Status | Notes |
| --- | --- | --- |
| I. Hardware Safety | PASS | Жести не змінюють GPIO-матрицю панелі; `D*`/`L*` не вмикають помпу/ТЕН |
| II. Memory Efficiency | PASS | Статичний стан класифікатора на 2 кнопки; без `malloc`; основна не додає таймери жестів |
| III. Deterministic Real-Time | PASS | `millis()` на панелі; без блокуючого очікування вікна; scan loop лишається неблокуючим |
| IV. Maintainable & Modular | EXCEPTION | Монолітні `011`/`015` зі секціями; див. Complexity Tracking |
| Контракт панелі / Tunables | PASS | Нові коди ≤3 символи; `BTN_*_MS` на початку `011` |

**Post-design re-check** (2026-12-27): PASS з винятком IV. Класифікатор — секція в `011`, не окрема бібліотека. Flash основної майже не росте (парсер ignore). Панель і основна оновлюються разом.

### Implementation delta (2026-12-27)

1. У `011` на початку секції налаштувань додати `BTN_DOUBLE_CLICK_MS = 600` і `BTN_LONG_PRESS_MS = 2000`.
2. У `011` додати незалежний класифікатор для кнопок 1 і 2 за [panel-gestures.md](./contracts/panel-gestures.md); `B3`/`R3` не чіпати.
3. `B1`/`B2` більше не слати на rising edge; слати після класифікації.
4. У `015` (і `013`/`012` за потреби) парсити `D1`/`D2`/`L1`/`L2`; у цій фічі ignore + USB-лог.
5. Не додавати на основну таймери 600 мс / 2 с для «1»/«2».
6. Оновити SLA зупинки `B1`/`B2` до `ESPRESSO_BUTTON_REACT_MAX_MS`.
7. Синхронізувати `docs/button-panel-protocol.md`, `docs/button-panel-ui.md`, `docs/user-guide-015.md`, `docs/main-brew-logic.md`, контракт `002` щодо `B1`/`B2`. Користувацька інструкція має попередити: одиночне «1»/«2» спрацьовує після класифікації (до ≈ вікна double); подвійне/довге в цій фічі нічого не роблять.
8. Заливати **обидві** прошивки; стенд mixed pair не приймати.

## Project Structure

### Documentation (this feature)

```text
specs/001-main-brew-logic/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/
│   ├── panel-uart.md
│   ├── panel-gestures.md
│   ├── main-fsm.md
│   └── tunable-constants.md
└── tasks.md             # потребує delta після цього plan
```

### Source Code (repository root)

```text
scripts/
├── 011_button_panel_ui.cpp         # панель: класифікатор жестів + BTN_*_MS
├── 012_main_panel_link.cpp         # стенд лінка (оновити парсер)
├── 013_main_brew_logic.cpp         # історична база 001
└── 015_feedforward_pid.cpp         # поточна робоча основна прошивка

docs/
├── button-panel-protocol.md
├── main-brew-logic.md
└── user-guide-015.md
```

**Structure Decision**: Класифікатор живе в моноліті `011`; основна `015` лишається споживачем готових кодів. Окремі бібліотеки не виділяємо — ліміт Flash/RAM і стиль репо.

## Complexity Tracking

| Violation | Why Needed | Simpler Alternative Rejected Because |
| --- | --- | --- |
| Constitution IV: монолітні `011` / `015` замість окремих класів | Узгодженість зі стендами, ліміт Flash/RAM Nano | Окремі `.h`/класи збільшують обв’язку без виграшу для двох Nano |
