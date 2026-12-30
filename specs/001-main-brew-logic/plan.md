# Implementation Plan: Main Brew Logic (EC685)

**Branch**: `001-main-brew-logic` | **Date**: 2026-12-30 (plan refresh: espresso warmup 110 °C until first pour) | **Spec**: [spec.md](./spec.md)

**Input**: Feature specification from `/specs/001-main-brew-logic/spec.md`

**Note**: This template is filled in by the `/speckit-plan` command; its definition describes the execution workflow.

## Summary

Базова прошивка основної Arduino Nano відтворює штатну поведінку EC685: розігрів еспресо → готовність → **холодний пролив (`B1`)** / **еспресо з преінфузією (`B2`)** → пар → охолодження (`LT1`) → нагадування декальцинації. Поточна робоча основна плата — `scripts/015_feedforward_pid.cpp` (нащадок `013` + feed-forward + програма `002`).

**Clarify/plan 2026-12-30 — розігрів 110 °C до першого проливу**:
- Після power-on ціль еспресо = іменована константа `ESPRESSO_WARMUP_TARGET_C` (дефолт **110 °C**), не pot A1.
- `HE0` рахується від 110 °C (`Tt ≥ 110 − READY_BAND_C` протягом `READY_HOLD_MS`). Pot до кінця першого проливу готовність не визначає і `espressoOff` нагрів не вимикає.
- Перший пролив = перший успішний `B2` або, якщо `B1_COLD_FLUSH_ENABLED`, `B1` з `ESPRESSO_READY`. Під час нього ціль лишається 110 °C. Перший `B1` тримає 110 °C базовим ПІ; наступні `B1` — ТЕН OFF.
- Після `P20`/`P10` першого проливу ціль = pot. Наступний пролив дозволений одразу, без окремого cool-wait.
- Вихід з пару (`B1`/`B2` → `LT1`) першим проливом не є. До першого проливу `coolOrReady()` / `LT0` орієнтуються на 110 °C; після `LT0` ціль знову 110 °C.
- Панель `011` не змінюється. Зміна — основна `015` (+ історичні `013`/`012` за потреби) і docs.
- Користувацька інструкція: [docs/user-guide-015.md](../../docs/user-guide-015.md).

**Clarify/plan 2026-12-30 — «2 еспресо» знову реагує на клік одразу**:
- Підтверджене натискання «2» на панелі `011` одразу шле `B2` (debounce rising-edge). Класифікатор double/long на «2» знімається.
- `D2` і `L2` панель **не** надсилає. Друге натискання «2» у будь-якому інтервалі — ще один `B2` (старт, потім стоп проливу).
- Утримання «2» ≥ 2 с не дає `L2` і не скасовує вже надісланий `B2`.
- «1 еспресо» лишає класифікатор: `B1` після класифікації; `D1`/`L1` окремі події, у цій фічі ignore.
- SLA: старт/стоп `B2` ≤ `BUTTON_REACT_MAX_MS` (300 мс); `B1` як і раніше ≤ `ESPRESSO_BUTTON_REACT_MAX_MS`.
- Поставка — **пара** оновлених прошивок `011` + `015`.

**Clarify/plan 2026-12-27 — жести (чинні лише для «1»)**:
- Плата кнопок `011` класифікує одиночне / подвійне / довге натискання «1».
- Коди: `B1` = одиночне після класифікації; `D1` = подвійне; `L1` = довге; `B3`/`R3` без змін.
- `B1` шлеться лише коли жест уже не може стати double/long.
- Утримання «пар» 1 с / 10 с і далі міряє основна плата.
- Вікно double і поріг long — іменовані константи на початку `011`: `BTN_DOUBLE_CLICK_MS = 600`, `BTN_LONG_PRESS_MS = 2000`. Вони стосуються лише «1».

Попередні рішення 2026-11-15 (dual steam targets, pot ranges, OLED labels FR-008/029/034, стендові ПІ не відкочувати) лишаються чинними. На `015` парові/cutoff/flush значення можуть відрізнятись від історичних дефолтів `013` — source of truth = Tunables у відповідному скетчі.

## Technical Context

**Language/Version**: C++ (Arduino AVR toolchain / Arduino IDE), ATmega328P

**Primary Dependencies**: Adafruit GFX, Adafruit SSD1306, Adafruit MAX6675, AC_dimmer, NeoSWSerial (`015`) / SoftwareSerial (`011`/`013`), avr/wdt, EEPROM

**Storage**: EEPROM uptime/`dcLatched` з `001`; `002` не персистить фазу програми

**Testing**: Ручний стенд двох Nano; USB Serial 115200; [quickstart.md](./quickstart.md); миттєвий `B2` і класифікатор «1» перевіряються на панелі + лог основної; розігрів 110 °C — S1 / S3 / S4 / новий S8

**Target Platform**: Arduino Nano v3 (ATmega328P), DeLonghi EC685 (мод)

**Project Type**: Embedded firmware (пара скетчів + docs)

**Performance Goals**: Старт/стоп `B2` ≤ `BUTTON_REACT_MAX_MS` (300 мс, SC-002/SC-003/SC-007); зупинка повторним одиночним `B1` ≤ `BTN_DOUBLE_CLICK_MS` + debounce + UART (SC-003); `L1` у момент `BTN_LONG_PRESS_MS` ± `BTN_GESTURE_TOL_MS`; `D1` на початку другого press «1» у вікні ± допуск; steam/handle SLA 300 мс без змін; OLED як раніше

**Constraints**: Flash Nano (`015` уже близько ліміту — класифікація «1» на панелі); `LINK_CODE_MAX_LEN=3`; без `delay()` у класифікаторі «1»; `B3`/`R3` і hold 1 с / 10 с не переносити на панель; змішані пари прошивок поза прийманням; літерали `600`/`2000` заборонені в тілі класифікатора `011`; панель MUST NOT слати `D2`/`L2`; літерал `110` лише через `ESPRESSO_WARMUP_TARGET_C`; `SAFETY_CUTOFF_C` лишається вище парових цілей і 110 °C; стендові ПІ не відкочувати

**Scale/Scope**: Дельта 110 °C — лише основна `015` (ціль / `HE0` / перший пролив / `LT0` / OLED `T_tar`) + контракти + `docs/user-guide-015.md`. Панель `011` без змін. Попередня дельта `B2` уже в плані. `013`/`012` — якщо ще збираються. Дії `D1`/`L1` out of scope.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

Конституція: `.specify/memory/constitution.md` **v1.0.0** (ratified 2026-11-11).

| Gate | Status | Notes |
| --- | --- | --- |
| I. Hardware Safety | PASS | 110 °C між pot max 105 і паром 120; cutoff лишається вище; перший пролив гріє, не вимикає захист; `D1`/`L1` не вмикають помпу/ТЕН |
| II. Memory Efficiency | PASS | Один статичний класифікатор лише для «1»; без `malloc`; прапорець першого проливу — один `bool` у RAM, без EEPROM |
| III. Deterministic Real-Time | PASS | `B2` на confirmed press у scan loop; класифікатор «1» на `millis()`; без блокуючого очікування; після першого проливу немає окремого cool-wait |
| IV. Maintainable & Modular | EXCEPTION | Монолітні `011`/`015` зі секціями; див. Complexity Tracking |
| Контракт панелі / Tunables | PASS | Кадри ≤3 символи; `BTN_*_MS` на початку `011` лише для «1» |

**Post-design re-check** (2026-12-30, warmup 110 °C): PASS з винятком IV. Ціль 110 °C — одна константа + прапорець сеансу живлення. Панель не змінюється. Flash `015` росте мінімально (без нових таймерів / буферів). Захист cutoff без змін.

### Implementation delta (2026-12-30, warmup 110 °C)

1. У Tunables `015` додати `ESPRESSO_WARMUP_TARGET_C = 110.0f` з коментарем FR-001 / SC-025.
2. Додати RAM-прапорець сеансу живлення `firstEspressoPourDone` (старт `false`; після power-on знову `false`). Не писати в EEPROM.
3. Хелпер `espressoHoldTargetC()`: `firstEspressoPourDone ? espressoTargetC : ESPRESSO_WARMUP_TARGET_C`. У `refreshActiveTarget()` для `TARGET_ESPRESSO` брати цей хелпер, не сирий pot.
4. `HE0` і `LT0` рахувати від `espressoHoldTargetC()`, не від `espressoTargetC`.
5. `espressoOff` (pot біля мінімуму → ТЕН OFF) застосовувати **лише** після `firstEspressoPourDone`. До першого проливу нагрів до 110 °C лишається увімкненим навіть якщо pot у 85…86 °C.
6. Перший пролив: старт `B2` або ввімкненого `B1` з `ESPRESSO_READY` не змінює прапорець; завершення цього проливу (`P20` / `P10`) ставить `firstEspressoPourDone = true` і перемикає ціль на pot. Наступний пролив з ready дозволений одразу.
7. `COLD_FLUSH`: якщо це перший пролив — ТЕН тримає 110 °C базовим ПІ; інакше ТЕН forced OFF, як зараз.
8. Steam-exit `B1`/`B2` **не** ставить `firstEspressoPourDone`. `coolOrReady()` / `STEAM_COOL` орієнтир = `espressoHoldTargetC()`. Після `LT0` до першого проливу знову тримати 110 °C.
9. OLED `T_tar` уже показує `activeTargetC` — до першого проливу це 110 °C; після — pot. Під час першого `BREW_2` теж 110 °C.
10. Панель `011` не чіпати. Літерал `110` у тілі FSM заборонити.
11. Оновити `docs/user-guide-015.md`: прогрів після увімкнення до 110 °C; `T_tar` до першого проливу = 110; регулятор температури діє після першого проливу; пар до першого проливу 110 °C не скасовує.
12. `tasks.md` потребує delta після цього plan (`/speckit-tasks`).

### Implementation delta (2026-12-30, immediate `B2`; історично чинний для жестів)

1. У `011` прибрати екземпляр класифікатора `espresso2Gesture` і гілки `D2`/`L2`. На confirmed press «2» слати `B2` одразу (`sendButtonEvent`); release «2» не шле кадр.
2. Класифікатор лишити лише для «1»: `B1`/`D1`/`L1` за [panel-gestures.md](./contracts/panel-gestures.md). `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS` стосуються лише «1». `B3`/`R3` не чіпати.
3. У `015` (і `013`/`012` за потреби) матриця `B2` без змін; оновити коментарі SLA: `B2` ≤ `BUTTON_REACT_MAX_MS`, `B1` ≤ `ESPRESSO_BUTTON_REACT_MAX_MS`.
4. Парсер `D1`/`L1` лишається ignore + USB-лог. `D2`/`L2` панель більше не шле; якщо кадр усе ж прийде — ignore, не трактувати як `B2`.
5. Не додавати на основну таймери 600 мс / 2 с для «1»/«2».
6. Синхронізувати `docs/button-panel-protocol.md`, `docs/button-panel-ui.md`, `docs/user-guide-015.md`, `docs/main-brew-logic.md`, `docs/feedforward-pid.md`, контракт `002` щодо миттєвого `B2`. Користувацька інструкція: «2» спрацьовує одразу на клік; «1» — після класифікації (до ≈ вікна double); подвійне/довге «1» у цій фічі нічого не роблять.
7. Заливати **обидві** прошивки; стенд mixed pair не приймати.
8. `tasks.md` потребує delta після цього plan (`/speckit-tasks`).

### Implementation delta (2026-12-27, історично; для «2» superseded 2026-12-30)

Класифікатор на обох кнопках, `D2`/`L2`, затриманий `B2` і спільний SLA 600 мс для `B1`/`B2` більше не є ціллю реалізації. Класифікація «1» і tunables `BTN_*_MS` лишаються.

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
├── 011_button_panel_ui.cpp         # панель: класифікатор лише «1»; «2» → миттєвий B2
├── 012_main_panel_link.cpp         # стенд лінка (оновити очікування B2/D2/L2)
├── 013_main_brew_logic.cpp         # історична база 001
└── 015_feedforward_pid.cpp         # поточна робоча основна; ціль 110 °C до першого проливу

docs/
├── button-panel-protocol.md
├── main-brew-logic.md
└── user-guide-015.md
```

**Structure Decision**: Класифікатор «1» живе в моноліті `011`; «2» шле `B2` на confirmed press. Основна `015` лишається споживачем готових кодів. Окремі бібліотеки не виділяємо — ліміт Flash/RAM і стиль репо.

## Complexity Tracking

| Violation | Why Needed | Simpler Alternative Rejected Because |
| --- | --- | --- |
| Constitution IV: монолітні `011` / `015` замість окремих класів | Узгодженість зі стендами, ліміт Flash/RAM Nano | Окремі `.h`/класи збільшують обв’язку без виграшу для двох Nano |
