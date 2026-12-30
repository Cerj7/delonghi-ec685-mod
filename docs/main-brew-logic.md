# Main Brew Logic (`scripts/013_main_brew_logic.cpp`)

**Поточна робоча пара (2026-12-30):** оновлені прошивки [`scripts/011_button_panel_ui.cpp`](../scripts/011_button_panel_ui.cpp) + [`scripts/015_feedforward_pid.cpp`](../scripts/015_feedforward_pid.cpp). Заливати **разом**. Змішані пари (стара панель + нова основна або навпаки) і панель 2026-12-27, що ще класифікує `B2` і шле `D2`/`L2`, у приймання цієї фічі не входять (FR-038 / SC-022). `scripts/013_main_brew_logic.cpp` — **історична база** FSM еспресо / пару / декальцинації; поточна робоча основна плата — `015`.

Панель `011` **входить у scope** цієї фічі: класифікація жестів **лише «1»**; «2» шле `B2` **одразу** на confirmed press. `B1` = одиночне **після класифікації**. `D1`/`L1` на `015` ігноруються (USB-лог OK); стан машини, помпа й LED від них не змінюються. Панель **не** шле `D2`/`L2`; якщо кадр усе ж прийде — ignore, **не** як `B2`. `B3`/`R3` і hold «пар» 1 с / 10 с лишаються на основній. Не заливати стару `011` разом із `015`.

Далі в цьому файлі компактна збірка, OLED і історичні PI-таблиці описують `013`. Матриця `B1` (після класифікації) і `B2` (миттєвий press) лишається чинною для увімкнених дій на `015`. Числові дефолти робочої машини — Tunables у `015`. Ціль еспресо на `015` після увімкнення — `ESPRESSO_WARMUP_TARGET_C` (110 °C) до кінця першого проливу; pot A1 діє після нього.

Прошивка основної Arduino Nano: відтворення штатної поведінки DeLonghi EC685 (розігрів → холодний пролив `B1` → еспресо `B2` з преінфузією → пар → охолодження → нагадування декальцинації). На робочій `015` після увімкнення розігрів іде до **110 °C**, не до уставки pot. База — ПІ/диммер/OLED з [`006_thermoblock_pi_heater.cpp`](../scripts/006_thermoblock_pi_heater.cpp); події кнопок і LED — через UART-панель за [`button-panel-protocol.md`](button-panel-protocol.md). Поточна робоча пара для декальцинації, жестів і розігріву 110 °C — оновлені `011` + `015`.

Специфікація фічі: [`specs/001-main-brew-logic/`](../specs/001-main-brew-logic/) (`spec.md`, `plan.md`, `contracts/`, `quickstart.md`).

Дельта програми декальцинації: [`specs/002-descaling-program/`](../specs/002-descaling-program/) (секція нижче).

**Історично, Clarify 2026-11-15 (Phase 13):** dual steam targets (`STEAM_READY_TARGET_C=120` / `STEAM_FLOW_TARGET_C=128`), діапазони pot (A1 85…105 °C, A0 50…100 %), OLED **field sets** (brew metrics / cold-flush countdown / steam+cool). Session 4 без змін: cold flush, вихід з пару лише `B1`/`B2`, idle/`B3`-cancel вимкнено, `STEAM_COOL`+ручка → імпульси / ТЕН OFF, чотири ПІ-профілі.

**Історично, Clarify 2026-11-15 (Phase 14):** OLED `ESPRESSO_HEAT`/`ESPRESSO_READY` (`HE1`/`HE0`) — **FR-034** (5 полів / 4 рядки, у т.ч. `Pump_target`); спільний словник labels для brew/steam (короткі aliases на 128×32). Phase 13 field sets **лишаються**, лише з новими іменами labels. **Стендові ПІ** (`HEATER_KP_*` / `HEATER_KI_*` / `HEATER_FF_*`) у Phase 13/14 **без змін**. Тоді панель `011` лишалась без змін; з **2026-12-27** це історичний scope: панель `011` входить у поставку пари.

**Історично, Clarify 2026-12-27 (Phase 15):** тодішня поставка — оновлені `011`+`015`; `B1`/`B2` після класифікації; `D*`/`L*` ігнор на `015`. З **2026-12-30** класифікація `B2` і коди `D2`/`L2` більше не є поточною поведінкою.

**Clarify 2026-12-30 (Phase 16):** робоча пара — оновлені `011`+`015`; `B2` = immediate press; `B1` = одиночне після класифікації; `D1`/`L1` ігнор на `015`; панель **не** шле `D2`/`L2`. Стендові ПІ Phase 13/14 **не** переналаштовуються.

**Clarify/plan 2026-12-30 (Phase 17):** після power-on ціль еспресо на робочій `015` = `ESPRESSO_WARMUP_TARGET_C` (дефолт **110 °C**) до кінця першого проливу, **не** pot A1. Початковий `HE0` рахується від 110 °C. Перший пролив = перший успішний `B2` або, якщо `B1_COLD_FLUSH_ENABLED`, `B1` з готовності; під час нього ціль лишається 110 °C. Перший `COLD_FLUSH` (якщо увімкнено) тримає 110 °C базовим ПІ; наступні — ТЕН OFF. Вихід з пару (`B1`/`B2` → `LT1`) першим проливом **не** є і 110 °C **не** скасовує: до першого проливу `LT0` і `T_tar` після повернення знову орієнтуються на 110 °C. Панель `011` для цієї дельти **без змін**. `TARGET_MAX_C` лишається 105 °C; 110 — фіксована константа прогріву. Стендові ПІ **не** переналаштовуються. Нижче FSM описує робочу `015`. Історична `013` поки гріє до pot A1 і цього прапорця не має (порт — окрема задача T159).

| Пункт | Реалізація |
| --- | --- |
| Призначення | FSM режимів на основній платі + лінк до панелі `011` |
| База апаратки | як `006` (ТЕН `D4`, диммер, MAX6675, OLED, потенціометри) |
| Панель | UART `D8`/`D9` @ `19200`; робоча `011` класифікує лише «1» (`B1`/`D1`/`L1`), шле `B2` на confirmed press «2» і `R3`; `015` споживає `B1`/`B2` і `R3`/`DC*` |
| Параметри | секція **Tunables** на початку скетчу |
| Watchdog | 2 с (як у `006`) |
| USB | `115200` — показники з підписами та сервісні команди `DC0`/`DC1` |
| FAULT | ТЕН OFF, помпа 0; вихід лише power cycle |

У `013` помпою керує бібліотека `AC_Dimmer` з [архіву в репозиторії](../AC_Dimmer.zip). Після переходу через нуль на D2 бібліотека відраховує фазову затримку через Timer1 і формує на D3 імпульс тривалістю близько 30 мкс.

Для перевірки зупинки відкрийте USB Serial основної плати на 115200. Після увімкнення `T_tar` на робочій `015` показує **110**, навіть якщо pot A1 нижче. Готовність (`HE0`) з’являється від **110 °C**, не від уставки pot. Після готовності (`HE0`) два окремі натискання «2 еспресо» (кадр `B2` **одразу** на confirmed press) мають дати `← panel B2` / `→ panel P21`, а потім `← panel B2` / `→ panel P20`. Під час цього першого `BREW_2` `T_tar` лишається **110**; після `P20` `T_tar` стає уставкою pot, і наступний `B2` можна стартувати одразу. Два швидкі кліки «2» у будь-якому інтервалі — це два `B2` (старт, потім стоп). Панель **не** шле `D2`/`L2`; якщо такий кадр усе ж прийде — лише USB-лог, пролив не змінюється і кадр **не** трактується як `B2`. Якщо після `P20` прийде зайвий `← panel B1`, помпа має залишитися на `P_now=0%`. На робочій `015` (і в історичній `013`) холодний пролив зараз вимкнено: `B1_COLD_FLUSH_ENABLED = false`. Щоб повернути промив на робочій машині, встановіть `true` у Tunables `015` і перепрошийте основну; панель `011` заливати разом із нею. Якщо flush увімкнено і цей `B1` є першим проливом, ТЕН під час `COLD_FLUSH` тримає **110 °C**; пізніший flush — ТЕН OFF.

---

## Події UART панелі (поточна пара)

Панель класифікує лише «1»; «2» шле `B2` одразу на confirmed press. Основна `015` застосовує матрицю дій до класифікованого `B1` і до миттєвого `B2`. Контракт: [`button-panel-protocol.md`](button-panel-protocol.md), [`contracts/panel-uart.md`](../specs/001-main-brew-logic/contracts/panel-uart.md), [`contracts/panel-gestures.md`](../specs/001-main-brew-logic/contracts/panel-gestures.md).

| Код з панелі | На `015` у цій фічі |
| --- | --- |
| `B1` | Одиночне «1» **після класифікації**: чинна матриця (flush якщо увімкнено, вихід з пару) |
| `B2` | Confirmed press «2» **одразу** (без класифікації double/long): старт/стоп `BREW_2`, вихід з пару |
| `D1` / `L1` | USB-лог; помпа, режим і LED **без** змін |
| `D2` / `L2` | Панель **не** шле; якщо кадр усе ж прийде — USB-лог, ignore, **не** як `B2` |
| `B3` / `R3` | Як раніше: коротке «пар» і hold 1 с / 10 с рахує **основна** |

Вікно double і поріг long — `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS` на початку `011`; вони стосуються **лише «1»**. Основна **не** міряє ці інтервали для «1»/«2». Старт/стоп `B2` має SLA `BUTTON_REACT_MAX_MS` (300 мс). Зупинка повторним класифікованим `B1` має SLA `ESPRESSO_BUTTON_REACT_MAX_MS`. Два confirmed press «2» у вікні 600 мс дають два `B2`, без `D2`. Утримання «2» ≥ 2 с не дає `L2` і не скасовує вже надісланий `B2`.

---

## Компактна збірка для Nano

З кореня репозиторію, з установленими бібліотеками скетчу та Arduino AVR Boards, можна зібрати той самий `013` з оптимізацією розміру. Для NeoSWSerial потрібен увімкнений `NEOSWSERIAL_EXTERNAL_PCINT` (див. заголовок скетчу).

```bash
sketch_dir=$(mktemp -d)
mkdir "$sketch_dir/main"
cp scripts/013_main_brew_logic.cpp "$sketch_dir/main/main.ino"
arduino-cli compile --fqbn arduino:avr:nano:cpu=atmega328 \
  --build-property 'compiler.c.elf.extra_flags=-mcall-prologues -Wl,--relax' \
  --output-dir "$sketch_dir/output" "$sketch_dir/main"
```

На Arduino AVR Boards 1.8.8 стандартна збірка займає 30 468 байтів flash, компактна — 29 576 із 30 720. Обидві використовують 953 байти статичної SRAM. Прапорці дозволяють AVR GCC повторно використовувати код входу й виходу з функцій і компонувальнику скорочувати переходи. Коментарі у flash не потрапляють.

## Піни: відмінності від `006`

Порівняння зі [схемою підключення для `006`](thermoblock-pi-heater.md).

| Пін | У `006` | У `013` |
| --- | --- | --- |
| `D8` | кнопка (не використовується, `INPUT_PULLUP`) | `PANEL_TX` → `D5` панелі |
| `D9` | кнопка (не використовується) | `PANEL_RX` ← `D6` панелі |
| `D5` | флоуметр — заглушка | флоуметр (лічильник імпульсів; див. Tunables) |
| `D10` | ручка пари — заглушка | ручка пари (вхід для `STEAM_FLOW` / cool-імпульсів) |
| `D11` | CS термопари бачка утримується в HIGH | CS термопари термоблоку (керування ТЕНом) |
| `A2` | CS термопари термоблоку | CS термопари бачка (температура води в USB-лозі) |
| решта (`D2`/`D3`/`D4`, `A0`/`A1`, OLED) | без змін щодо `006` | без змін |

> Спільний `GND` лише між двома Nano; шлейф панелі від’єднати від штатного `J8` — як у [`button-panel-ui.md`](button-panel-ui.md).

---

## FSM (коротко)

Стани `MachineState` (без `COLD_START`; `BREW_1` замінено на `COLD_FLUSH`). Повна матриця кнопок і `coolOrReady()` — [`contracts/main-fsm.md`](../specs/001-main-brew-logic/contracts/main-fsm.md).

```
POWER_ON → HE1 → ESPRESSO_HEAT  // firstEspressoPourDone=false
                 │ PI: heat-up; target = ESPRESSO_WARMUP_TARGET_C (110), not pot A1
                 │ pot A1 is read (espressoTargetC 85…105) but does not set target / HE0 / espressoOff
                 │ OLED FR-034 @ BREW_DISPLAY_INTERVAL_MS (T_now / T_tar=110 / Heat / P_now+P_tar)
                 │ ready(Tt ≥ 110−READY_BAND_C, READY_HOLD_MS; no upper) → HE0
                 │ pot reaching its setpoint MUST NOT send HE0 before the 110 °C criterion
                 ▼
            ESPRESSO_READY (HE0)  // PI: base; OLED same FR-034 (incl. after P10/P20/LT0)
                 │ T_tar = 110 until first pour completes, then pot
                 │ after first pour, next B1/B2 allowed immediately even if Tt still ≈110
                 ├─ B1 (якщо B1_COLD_FLUSH_ENABLED) → COLD_FLUSH (P11): COLD_FLUSH_MS @ COLD_FLUSH_PCT
                 │     first pour after power-on: ТЕН тримає 110 °C базовим ПІ
                 │     later flush: ТЕН OFF
                 │     OLED: "Cold flush N s" (countdown; FR-033)
                 │     stop: timeout або B1 → P10 → ESPRESSO_READY; ignore B2/B3
                 │     if this flush was the first pour → firstEspressoPourDone=true, target = pot
                 ├─ B2 → BREW_2 (P21): PREINFUSE → PAUSE → FLOW; stop B2 → P20
                 │     target: 110 if this is the first pour; else pot
                 │     if this brew was the first pour → firstEspressoPourDone=true, target = pot after P20
                 │     pump FLOW: pot A0 → PUMP_MIN_PCT…PUMP_MAX_PCT (50…100)
                 │     OLED: T_now / T_tar / Heat / P_now (FR-008; no P_tar; first pour T_tar=110)
                 │     PI: PREINFUSE/PAUSE = base; FLOW = brew-flow (~5× + FF)
                 └─ B3 → enterSteam()  // Tt ≥ STEAM_READY_TARGET_C (120) → HS0, інакше HS1
                            ├─ STEAM_HEAT: target 120; Tt ≥ 120 → HS0 (без hold / без ± band)
                            │     if handle open → SS1 @ 128; B1/B2 → coolOrReady(); B3 → ignore
                            │     PI: heat-up; OLED: T_now / Heat / V open|V close
                            ├─ STEAM_READY (HS0): maintain STEAM_READY_TARGET_C (120); PI = base
                            │     Tt < 120 (ручка closed) → HS1 (авто); handle open → SS1 @ 128
                            │     idle вимкнено (STEAM_IDLE_EXIT_MS=0) — НЕМАЄ auto-LT1
                            │     B1/B2 → coolOrReady(); B3 → ignore  // НЕ SS1, НЕ cancel
                            │     OLED: T_now / Heat / V open|V close
                            ├─ STEAM_FLOW: activeTargetC = STEAM_FLOW_TARGET_C (128)
                            │     close → SS0, target→120 → STEAM_READY (не coolOrReady)
                            │     Tt < 128 (або навіть < 120) → лишатись у flow (без HS1 / без паузи)
                            │     B1/B2 → coolOrReady(); B3 → ignore
                            │     PI = steam-flow (~3× + FF); OLED: T_now / Heat / V open|V close
                            └─ STEAM_COOL (LT1): ТЕН OFF; handle open → STEAM_PULSE_*
                                  orient = espressoHoldTargetC()  // 110 if first pour not done; else pot
                                  cool-ready(Tt ≤ espressoHoldTargetC()+READY_BAND_C, hold) → pump 0 → LT0
                                  steam-exit MUST NOT set firstEspressoPourDone; after LT0 T_tar again 110 if needed
                                  B3 → enterSteam(); B1/B2 → ignore
                                  OLED: T_now / Heat(=0) / V open|V close (FR-029)

FAULT ← невалідна Tt / SAFETY_CUTOFF_C  (лише power cycle)
```

Ключові правила:

- **Розігрів 110 °C (Phase 17 / FR-001 / SC-025):** після power-on на робочій `015` ціль еспресо = `ESPRESSO_WARMUP_TARGET_C` (дефолт **110 °C**), не pot A1. RAM-прапорець `firstEspressoPourDone` стартує `false` і в EEPROM **не** пишеться. Power cycle / USB-reset знову дає 110 °C. Історична `013` гріла до pot одразу.
- **`HE0` до першого проливу (FR-002 / SC-001):** `Tt ≥ espressoHoldTargetC() − READY_BAND_C` протягом `READY_HOLD_MS` (без верхньої межі). До першого проливу `espressoHoldTargetC()` = 110 °C. Досягнення уставки pot само по собі `HE0` **не** дає. OLED `T_tar` до кінця першого проливу = 110.
- Перший пролив = перший успішний `B2` або, якщо `B1_COLD_FLUSH_ENABLED`, `B1` з `ESPRESSO_READY`. Старт проливу прапорець **не** ставить; завершення (`P20` / `P10`) ставить `firstEspressoPourDone = true` і перемикає ціль на pot. Наступний пролив з ready дозволений **одразу**, навіть якщо `Tt` ще ≈110 °C; окремого cool-wait немає. На робочій `015` flush зараз вимкнено, тож практичний перший пролив — `B2`.
- `espressoOff` (pot біля `TARGET_MIN_C` → ТЕН OFF у 85…86 °C) діє **лише після** першого проливу. До того нагрів до 110 °C лишається, навіть якщо pot у 85…86 °C.
- При `B1_COLD_FLUSH_ENABLED=true` класифікований `B1` з `ESPRESSO_READY` запускає **холодний пролив** (`COLD_FLUSH`); єдине еспресо — миттєвий `B2` / `BREW_2`. `D1`/`L1` flush не стартують і не зупиняють. Flush не стартує з `BREW_2` / `STEAM_HEAT` / `STEAM_FLOW` / `STEAM_COOL`; у `HS0`/`SS*` класифікований `B1` або миттєвий `B2` = steam-exit. Якщо цей flush є першим проливом — ТЕН тримає 110 °C базовим ПІ; інакше ТЕН OFF (FR-004 / SC-010).
- Під час `COLD_FLUSH` чужі кнопки (`B2`/`B3`) ігнор; під час `BREW_2` — `B1`/`B3`. `D1`/`L1` матрицю не змінюють; `D2`/`L2` панель не шле (якщо прийдуть — ігнор, не як `B2`).
- Вихід з пару **лише** класифікований `B1` або миттєвий `B2` у `STEAM_HEAT` / `STEAM_READY` / `STEAM_FLOW` → `coolOrReady()` → `LT1`. `D1`/`L1` пару не вимикають. `B3` у цих станах **ігнор** (не cancel, не `SS1`). У `STEAM_COOL` `B3` = `enterSteam()`; `B1`/`B2` ігнор. Steam-exit **не** ставить `firstEspressoPourDone` і **не** скасовує 110 °C: до першого проливу `LT0` і `T_tar` після повернення знову орієнтуються на 110 °C (FR-014 / FR-028 / SC-011).
- Idle-автовихід вимкнено: `STEAM_IDLE_EXIT_MS=0` — закрита ручка без кнопок **не** дає `LT1`.
- **Dual steam targets (FR-032):** `STEAM_READY_TARGET_C=120` для `STEAM_HEAT` / `STEAM_READY` / `HS0` / auto-`HS1`; `STEAM_FLOW_TARGET_C=128` увесь час відкритої ручки / `STEAM_FLOW`. Legacy `STEAM_TARGET_C` = alias ready (120); **не** ціль у flow. `SAFETY_CUTOFF_C` MUST бути строго вище 128. Phase 17 парові цілі й cutoff **не** переналаштовує; 110 °C нижче пару і нижче cutoff.
- Потенціометри: A1 → `TARGET_MIN_C`…`TARGET_MAX_C` (**85…105 °C**); A0 → `PUMP_MIN_PCT`…`PUMP_MAX_PCT` (**50…100 %**) live у `BREW_2` FLOW. До кінця першого проливу pot A1 пишеться в `espressoTargetC`, але **не** керує ціллю еспресо, `HE0` і OLED `T_tar`. `TARGET_MAX_C` лишається 105; 110 не розширює діапазон регулятора.
- Помпа: flush `COLD_FLUSH_PCT`; преінфузія `PREINFUSION_PCT`; FLOW — живий потенціометр `A0` (50…100); пар / cool з відкритою ручкою — імпульси `STEAM_PULSE_*` (навіть якщо Tt < 128 у flow); на espresso-ready у cool — помпа 0 навіть з відкритою ручкою; інакше `PUMP_OFF_PCT`.
- ПІ-профілі (FR-027 / SC-010/012) — **чотири** tunable набори Kp/Ki + FF під час flow, без target-offset. **Phase 13/14/15/16/17 стендові значення не змінювали** — лишилися як у `013` / після T041:
  - **heat-up** (`HEATER_KP_HEAT`/`HEATER_KI_HEAT` = 12.0/0.12, ~2.4× base, FF=0) — `ESPRESSO_HEAT` / `STEAM_HEAT`; короткочасний overshoot ~+3…5 °C OK (`HEAT_UP_OVERSHOOT_OK_C`);
  - **base** (`HEATER_KP`/`HEATER_KI` = 5.0/0.05, FF=0) — idle / ready / brew `PREINFUSE`/`PAUSE` / `STEAM_READY` / **перший** `COLD_FLUSH` (hold 110 °C);
  - **brew-flow** (`HEATER_KP_BREW`/`HEATER_KI_BREW` = 25.0/0.25, **~5×** stand + `HEATER_FF_BREW_PCT=25`) — лише `BREW_2` phase `FLOW`;
  - **steam-flow** (`HEATER_KP_STEAM`/`HEATER_KI_STEAM` = 15.0/0.15, **~3×** stand + `HEATER_FF_STEAM_PCT=15`) — увесь `STEAM_FLOW`;
  - **forced OFF** — **пізніший** `COLD_FLUSH` / `STEAM_COOL` / `FAULT`. Перший `COLD_FLUSH` після power-on forced OFF **не** застосовує.
  - *(Option C стартувало 4×/2.5×+FF; T041 stand-tune → дефолти як вище / `contracts/tunable-constants.md`. Phase 13 = dual targets / pot / OLED fields; Phase 14 = FR-034 + shared labels.)*
- `coolOrReady()`: лише steam-exit через класифікований `B1` або миттєвий `B2` → зупинка імпульсів → орієнтир `espressoHoldTargetC()` (110 °C, якщо перший пролив ще не було; інакше pot) → `LT1`/`STEAM_COOL` з ТЕН OFF. `D1`/`L1` цей шлях не запускають. Шлях не йде з `SS0`, з idle, з `B3` і з падіння Tt у `STEAM_FLOW`. Прапорець першого проливу цей шлях **не** ставить.
- Готовність пару: `Tt ≥ STEAM_READY_TARGET_C` (120; overshoot OK; без `READY_HOLD_MS`, без ±`STEAM_READY_BAND_C`). У `STEAM_FLOW` ціль 128; падіння Tt **не** дає `HS1`/`SS0` і **не** паузить помпу (FR-026); авто-`HS1` лише з `STEAM_READY` при закритій ручці.
- Панель `011` для Phase 17 **без змін**: кадри UART і матриця `B1`/`B2` ті самі.

---

## OLED layouts (FR-034 / FR-008 / FR-029 / FR-033)

Оновлення heat/ready/brew/flush — `BREW_DISPLAY_INTERVAL_MS`; пар/cool — `OLED_INTERVAL_MS`. Деталі — [`contracts/main-fsm.md`](../specs/001-main-brew-logic/contracts/main-fsm.md) § OLED authority; словник — [`contracts/tunable-constants.md`](../specs/001-main-brew-logic/contracts/tunable-constants.md) § OLED labels.

**Phase 13 field sets лишаються** (які значення показувати); Phase 14 лише замінює імена labels і додає FR-034 для `HE1`/`HE0`. У `013` на 128×32 використовуються **short** aliases.

| Стан | Поля (full \| short у коді) | Примітки |
| --- | --- | --- |
| `ESPRESSO_HEAT` / `ESPRESSO_READY` | 5 полів / **4 рядки**: `T_current`\|`T_now` → `T_target`\|`T_tar` → `Heat_power`\|`Heat` → (`Pump_current`\|`P_now` + `Pump_target`\|`P_tar`) | FR-034 / SC-017; `showEspressoHeatReadyOled()`; `P_tar` з pot A0; `T_tar` = активна ціль (`activeTargetC`): **110** до кінця першого проливу, далі pot; **не** legacy `006` idle |
| `BREW_2` | 4 поля: `T_current`\|`T_now` / `T_target`\|`T_tar` / `Heat_power`\|`Heat` / `Pump_current`\|`P_now` | FR-008 / SC-004; **без** `Pump_target`; під час першого проливу `T_tar` = 110; лічильник води на OLED **не** обов’язковий |
| `COLD_FLUSH` | `Cold flush N s` | FR-033 / SC-016; `N = ceil(remainingMs/1000)`; **не** brew/heat layout |
| `STEAM_HEAT` / `STEAM_READY` / `STEAM_FLOW` / `STEAM_COOL` | `T_current`\|`T_now` / `Heat_power`\|`Heat` / `Valve open`\|`Valve close` (short `V open`\|`V close`) | FR-029 / SC-013; у `STEAM_COOL` `Heat` MUST = 0 |
| `FAULT` | fault | ТЕН OFF, помпа 0 |

**Спільний словник** (заборонені сирі `Tt`/`S`/`H`/`Pp`/`Ps` і голі `open`/`close` на espresso/steam екранах):

| Full | Short | Де |
| --- | --- | --- |
| `T_current` | `T_now` | FR-008, FR-029, FR-034 |
| `T_target` | `T_tar` | FR-008, FR-034; активна ціль: 110 до кінця першого проливу, далі pot |
| `Heat_power` | `Heat` | FR-008, FR-029, FR-034 |
| `Pump_current` | `P_now` | FR-008, FR-034 |
| `Pump_target` | `P_tar` | **лише FR-034** |
| `Valve open` / `Valve close` | `V open` / `V close` | FR-029 |

---

## Tunables

Для робочої машини джерело чисел — секція Tunables на початку [`scripts/015_feedforward_pid.cpp`](../scripts/015_feedforward_pid.cpp). На `015` є `ESPRESSO_WARMUP_TARGET_C` (дефолт **110.0** °C): ціль еспресо після power-on до кінця першого проливу; вище `TARGET_MAX_C` (105) і нижче пару. Таблиці нижче фіксують історичні дефолти `013` і **не** містять цієї константи. Вікно й поріг жестів `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS` живуть **лише** на початку `011` і стосуються **лише «1»**. Історичний каталог `013`: [`scripts/013_main_brew_logic.cpp`](../scripts/013_main_brew_logic.cpp).

Каталог констант і дефолти (таблиці Temperatures / Timing / Powers / PI / Decalc / Link):  
[`specs/001-main-brew-logic/contracts/tunable-constants.md`](../specs/001-main-brew-logic/contracts/tunable-constants.md).

Орієнтири 2026-11-15:

| Група | Константи |
| --- | --- |
| Espresso pot A1 | `TARGET_MIN_C=85`, `TARGET_MAX_C=105` |
| Pump pot A0 | `PUMP_MIN_PCT=50`, `PUMP_MAX_PCT=100` |
| Steam dual | `STEAM_READY_TARGET_C=120`, `STEAM_FLOW_TARGET_C=128` (`STEAM_TARGET_C` = alias ready) |
| Safety | `SAFETY_CUTOFF_C=145` (> 128) |
| Cold flush | `COLD_FLUSH_MS` (стенд), `COLD_FLUSH_PCT=100`, `STEAM_IDLE_EXIT_MS=0` |
| PI (unchanged у Phase 13/14) | `HEATER_KP_*` / `HEATER_KI_*` / `HEATER_FF_*` — стенд у `013` |

Тюнінг стенду = правка Tunables (+ за потреби синхрон контракту), без «магічних» літералів у тілі FSM. **Не відкочувати** ПІ під старі табличні 4×/2.5× у цій фазі; Phase 14 не чіпає Kp/Ki/FF.

---

## Serial service (USB → main)

USB Serial основної: **115200**, кадр = код ≤3 символи + `\n` (як panel UART). Контракт: [`contracts/panel-uart.md`](../specs/001-main-brew-logic/contracts/panel-uart.md) § Service Serial.

| Команда | Дія |
| --- | --- |
| `DC0` | Поза програмою надіслати панелі `DC0`, зняти `dcLatched`, обнулити `accumulatedOnSeconds`, зберегти EEPROM |
| `DC1` | (стенд) Поза програмою надіслати `DC1`, встановити latch і persist |
| інше | Ігнор + лог `# service (unknown) …` |

### Перегляд показників на ПК

Підключіть основну Nano до ПК через USB. В Arduino IDE виберіть її порт і відкрийте **Serial Monitor** на **115200 бод**. Кожні 500 мс з’являється новий рядок із підписами, наприклад

```text
t_ms=12500 T_now=94.25 C T_tar=95.0 C water_C=21.50 V close Heat=18% flow_pulses=11 flow_ml=5.71 P_now=0% P_tar=75%
```

| Підпис | Значення |
| --- | --- |
| `T_now` | Поточна температура термоблоку, °C |
| `T_tar` | Активна ціль термоблоку, °C. На робочій `015` до кінця першого проливу = **110**; після нього в еспресо = уставка pot A1. Приклад вище з `T_tar=95.0` — уже після першого проливу |
| `water_C` | Температура води в бачку, °C. При обриві термопари виводиться `nan` |
| `V open` / `V close` | Ручка пари відкрита / закрита |
| `Heat` | Потужність ТЕНу у відсотках за вікно ШІМ |
| `flow_pulses` | Кількість імпульсів флоуметра від останнього обнулення. Холодний пролив і еспресо починають відлік з нуля. Під час декальцинації прошивка переносить нові імпульси в окрему суму фази й обнуляє цей лічильник на кожному циклі активної фази |
| `flow_ml` | Об’єм у мл з двома знаками після крапки. Для еспресо та холодного проливу це `flow_pulses / 1,925`. Під час очистки та промивання розрахунок використовує суму імпульсів відповідної фази й продовжується після доливу |
| `P_tar` | Задана потенціометром A0 потужність помпи, % |
| `P_now` | Поточна команда помпі, %. Наприклад, під час паузи це 0, навіть якщо уставка A0 вища |

Автоматичний `DC1` з FSM: коли накопичений **uptime** ≥ `DECALC_INTERVAL_S` і ще не latched — зафіксувати нагадування. Під час програми таймер і USB-сервіс оновлюють нагадування в EEPROM, а LED4 продовжує світитися постійно.

Після повного утримання «Пар» основна плата надсилає `DC2` при вході в підготовку. LED4 світиться постійно протягом обох фаз і всіх пауз. Після успішного промивання `DC0` гасить LED4. Після переривання програми або перезапуску основна плата відновлює індикацію за збереженим нагадуванням: `DC1` для активного, `DCX` для неактивного. `DCX` лише гасить LED4; лічильник у EEPROM зберігається.

---

## Стенд: wiring

Дві Arduino Nano: панель [`011_button_panel_ui.cpp`](../scripts/011_button_panel_ui.cpp) + основна [`015_feedforward_pid.cpp`](../scripts/015_feedforward_pid.cpp). Заливати **оновлені** `011` і `015` разом. Змішані пари й панель 2026-12-27 з класифікованим `B2` поза прийманням (FR-038).

**Історично (session 4 / 2026-11-15):** тодішня поставка була панель `011` + `013`, і прошивка панелі тоді лишалась як була. Поточна машина використовує оновлену пару `011`+`015`.

| Зв’язок | Основна (`015`, розпіновка як у `013`) | Панель (`011`) |
| --- | --- | --- |
| UART TX | `D8` | → `D5` (RX) |
| UART RX | `D9` | ← `D6` (TX) |
| GND | спільний | спільний |

Підключення основної плати `015` / історичної `013`:

- ТЕН SSR `D4`, диммер ZC `D2` / GATE `D3`, потенціометри `A0` (помпа **50…100 %**) / `A1` (уставка еспресо **85…105 °C** після першого проливу; до того на `015` ціль = **110 °C** і від A1 не залежить)
- MAX6675 термоблок `CS=D11`, бачок `CS=A2`, спільні `SO=D12` і `SCK=D13`
- OLED I2C `A4`/`A5`
- Флоуметр `D5`, ручка пари `D10`

Порядок заливки пари й сценарії S1–S8 / G1–G6: [`quickstart.md`](../specs/001-main-brew-logic/quickstart.md). S1 `HE0` — від 110 °C; S8 — пар до першого проливу не скасовує 110. Деталі збірки `015`: [`feedforward-pid.md`](feedforward-pid.md).

> ⚠️ Шлейф панелі **не** підключати до штатного `J8`. GND лише між двома Nano, не зі штатною платою кавоварки.

---

## Відмінність від прикладу протоколу: `B3` @ `HS*` / `SS*`

У [`button-panel-protocol.md`](button-panel-protocol.md) ілюстративний сценарій показує: у стані «пар готовий» (`HS0`, LED3 постійно) повторне натискання «Пар» (`B3`) → основна шле `SS1` (старт подачі).

**На робочій `015` / історичній `013` це інакше:**

| Джерело | `B3` у `HS0` / `HS1` / `SS*` | Старт `SS1` | Вихід з пару (`LT1`) |
| --- | --- | --- | --- |
| Приклад у protocol | → `SS1` | від кнопки «Пар» | (залежить від прикладу) |
| `015` / `013` (FR-021/022) | → **ignore** | відкриття **ручки пари** (або одразу після `HS0`, якщо ручка вже відкрита) → ціль **128** | лише класифікований `B1` або миттєвий `B2` → `coolOrReady()` |

Тобто коди кадрів ті самі (`B1`/`B2`/`B3`, `HS*`, `SS*`, `LT*`, `P11`/`P10` для flush), але семантика основної: `B3`@пар = ігнор; `SS1` лише від ручки (з ціллю 128); cancel = класифікований `B1` або миттєвий `B2`. `D1`/`L1` пару не скасовують; `D2`/`L2` панель не шле. Фіксація override: [`contracts/panel-uart.md`](../specs/001-main-brew-logic/contracts/panel-uart.md) § Feature-specific overrides.

> **`002` delta:** коротке «пар» лишається `B3`→steam; **hold-enter** декальцинації потребує press `B3` + release `R3` і **пари** оновлених прошивок `011`+`015` (FR-018a; історично `011`+`013`). Hold 1 с / 10 с міряє основна. Деталі панелі: [`button-panel-protocol.md`](button-panel-protocol.md) § Hold «пар» / `R3`.

---

## Програма декальцинації (`002`)

Поточна реалізація на робочій машині — `scripts/015_feedforward_pid.cpp` поверх brew/steam FSM з `001`. Історична база цього розділу — `scripts/013_main_brew_logic.cpp`. Спека / контракти / стенд: [`specs/002-descaling-program/`](../specs/002-descaling-program/). Layout EEPROM DecalcTimer **без змін** (лише `magic` / `accumulatedOnSeconds` / `dcLatched`); фаза програми в EEPROM **не** зберігається. `D1`/`L1` не входять у програму і не скасовують її.

### Hold-enter

| Параметр | Значення (Tunables) | Поведінка |
| --- | --- | --- |
| Вхід | утримання «пар» ≥ `DESCALE_HOLD_ENTER_MS` (10 с ± `DESCALE_HOLD_ENTER_TOL_MS`) | з `ESPRESSO_HEAT` / `ESPRESSO_READY` → `DESCALE_PREP`; **незалежно** від `DC1` / `dcLatched` |
| Підказка | після `DESCALE_HOLD_PROMPT_MS` (1 с) | OLED «Режим декальцинації через N сек»; ТЕН ще за штатним еспресо-ПІ |
| Short / cancel | `R3` до enter | < prompt → short steam (`001`); prompt…enter → cancel countdown, без пари |
| Пара прошивок | оновлені `011` + `015` (`R3` на панелі) | без `R3` hold-enter недоступний (FR-018a); змішана пара поза прийманням |

Контракт жестів / UART: [`contracts/panel-hold-uart.md`](../specs/002-descaling-program/contracts/panel-hold-uart.md).

### FSM overview

```text
ESPRESSO_READY/HEAT --[B3]--> DESCALE_HOLD
DESCALE_HOLD --[hold ≥ enter]--> DESCALE_PREP
DESCALE_PREP --[B3 + handle open]--> DESCALE_PHASE1
DESCALE_PHASE1 ⇄ DESCALE_REFILL          // early no-flow, volume kept
DESCALE_PHASE1 --[vol ≥ target]--> DESCALE_WAIT_RINSE   // DC2 stays
DESCALE_WAIT_RINSE --[B3 + handle open]--> DESCALE_PHASE2
DESCALE_PHASE2 ⇄ DESCALE_REFILL_WATER    // early no-flow, volume kept; no DC0
DESCALE_PHASE2 --[vol ≥ target]--> DC0 + coolOrReady()  // espresso path
Any DESCALE_* --[FAULT / invalid TC / cutoff]--> FAULT   // no DC0
```

| Стан | Коротко | ТЕН | Помпа |
| --- | --- | --- | --- |
| `DESCALE_HOLD` | Утримання «пар»; countdown після prompt | еспресо-ПІ | 0 % |
| `DESCALE_PREP` | Залити очисник, відкрити ручку, новий `B3` | 0 % | 0 % |
| `DESCALE_PHASE1` | Очистка: імпульси + об’єм до `DESCALE_PHASE_VOLUME_ML` | ПІ → **53 °C** | pulse ON @ `DESCALE_PUMP_PCT` |
| `DESCALE_REFILL` | Долив очисника (`phasePulses` kept) | 0 % | 0 % |
| `DESCALE_WAIT_RINSE` | Залити чисту воду; `DC1` ще не скидати | 0 % | 0 % |
| `DESCALE_PHASE2` | Промивання: імпульси; success → `DC0` | 0 % | pulse ON @ `DESCALE_PUMP_PCT` |
| `DESCALE_REFILL_WATER` | Долив води (`phasePulses` kept; **без** `DC0`) | 0 % | 0 % |

Повна таблиця переходів / кнопок / success exit: [`contracts/descale-fsm.md`](../specs/002-descaling-program/contracts/descale-fsm.md). Сутності сесії: [`data-model.md`](../specs/002-descaling-program/data-model.md).

### Матриця кнопок `DESCALE_*`

| Стан | класифікований `B1` / миттєвий `B2` (`D1`/`L1` ігнор; `D2`/`L2` не шлються) | `B3` | `R3` |
| --- | --- | --- | --- |
| `DESCALE_HOLD` | ігнор | уже held — ігнор | short steam / cancel countdown (за elapsed) |
| `DESCALE_PREP` | ігнор (не cold flush / не еспресо) | відкрита ручка → `PHASE1`; закрита → stay + HANDLE_CLOSED | ігнор (жест hold знято) |
| `DESCALE_PHASE1` | ігнор | ігнор | ігнор |
| `DESCALE_REFILL` | ігнор | відкрита → resume `PHASE1`; закрита → HANDLE_CLOSED | ігнор |
| `DESCALE_WAIT_RINSE` | ігнор | відкрита → `PHASE2`; закрита → HANDLE_CLOSED | ігнор |
| `DESCALE_PHASE2` | ігнор | ігнор | ігнор |
| `DESCALE_REFILL_WATER` | ігнор | відкрита → resume `PHASE2`; закрита → HANDLE_CLOSED | ігнор |

Під час активних фаз закриття ручки **не** є подією FSM: імпульси тривають до volume / no-flow / `FAULT`. Старт і resume (`PREP` / `REFILL` / `WAIT_RINSE` / `REFILL_WATER`) вимагають **нового** фронту `B3` + відкритої ручки (sticky hold з жесту входу помпу не стартує).

### Політика ТЕНа (53 °C лише в `DESCALE_PHASE1`)

Гейти на робочій `015` (історично `013`): `descaleHeaterSetpoint()` / `descaleHeaterForceOff()`.

| Контекст | ТЕН |
| --- | --- |
| Hold-countdown (`DESCALE_HOLD`, до `DESCALE_PREP`) | штатний еспресо-ПІ (`001`); на `015` до першого проливу ціль лишається **110 °C**, не pot |
| **Лише** `DESCALE_PHASE1` | ПІ → `DESCALE_PHASE1_TEMP_C` = **53 °C** (ON і OFF імпульсів; помпа **без** temp-gate) |
| `DESCALE_PREP` / `DESCALE_REFILL` / `DESCALE_WAIT_RINSE` / `DESCALE_PHASE2` / `DESCALE_REFILL_WATER` | **0 %** (force-off, без ПІ) |
| Будь-який `DESCALE_*` (крім hold-countdown) | **не** еспресо- / парова уставка |

Джерело 53 °C: штатний PIC ADC `0x0177` — [`pic16f1938-operating-modes.md`](pic16f1938-operating-modes.md).

### Імпульси / no-flow / refill (симетрія фаз 1 і 2)

Обидві фази керують помпою через `millis()`. Під час декальцинації `pumpMayRun()` дозволяє роботу помпи в інтервалах ON активної фази. Прошивка ділить суму імпульсів фази на `FLOW_PULSES_PER_ML` (1,925 імп/мл). За номіналом флоуметра кожна фаза досягає цілі `DESCALE_PHASE_VOLUME_ML` (1000 мл) на 1925-му імпульсі.

| | Фаза 1 (очистка) | Фаза 2 (промивання) |
| --- | --- | --- |
| ON / OFF | `DESCALE_PHASE1_ON_MS` / `OFF_MS` (500 / 1000) | `DESCALE_PHASE2_ON_MS` / `OFF_MS` (500 / 500) |
| No-flow (лише під час ON) | ≥ `DESCALE_PHASE1_NOFLOW_MS` (1000) | ≥ `DESCALE_PHASE2_NOFLOW_MS` (1500) |
| Early no-flow + vol &lt; target | → `DESCALE_REFILL` (долив очисника) | → `DESCALE_REFILL_WATER` (долив води; **без** `DC0`) |
| Resume після доливу | `B3` + open → `PHASE1`; `phasePulses` kept; знову 53 °C | `B3` + open → `PHASE2`; `phasePulses` kept; ТЕН лишається 0 % |
| Vol ≥ target (або no-flow уже при ≥ target) | → `DESCALE_WAIT_RINSE` (**пріоритет** над refill; `DC2` stays) | → success = `DC0` (**пріоритет** над refill) |

No-flow на OFF **не** озброюється (пауза відмочування ≠ «порожній бак»). Свіжий вхід у фазу нулить `phasePulses`; refill resume — ні.

### Успіх = `DC0` (лише кінець фази 2)

`completeDescalePhase2Success()` на робочій `015` (історично `013`):

1. Помпа 0 %; сесія скинута.
2. Спільний clear як USB-сервіс: `sendToPanel("DC0")` + `clearDecalcTimer()` + `dcLatched=false` + `accumulatedOnSeconds=0` + EEPROM save (latency ≪ `DESCALE_DC0_MAX_LATENCY_MS`).
3. `coolOrReady()` → еспресо heat/ready (**не** парова ціль). Сама декальцинація `firstEspressoPourDone` **не** ставить. Якщо першого проливу ще не було, після `LT0` ціль знову **110 °C**; якщо був — pot. Новий power cycle знову дає 110 °C.

`FAULT` / invalid thermocouple / safety cutoff з будь-якого `DESCALE_*` → ТЕН OFF, помпа 0, `FAULT`, **без** `DC0` / без clear DecalcTimer. USB `DC0`/`DC1` лишаються сервісними шляхами `001`.

### Persistence: без phase EEPROM resume

`DescaleSession` (`phase`, `phasePulses`, pulse ON/OFF, no-flow arm) — **лише RAM**. Power cycle / cold start: програма **не** відновлює фазу; `dcLatched` лишається як був у EEPROM. Resume всередині сесії — лише RAM-шлях refill ⇄ phase (див. вище).

### Tunables

Усі `DESCALE_*` — іменовані константи на початку робочої `015` (поруч з Decalc / Timing; історично в `013`). Контракт і дефолти: [`contracts/descale-tunables.md`](../specs/002-descaling-program/contracts/descale-tunables.md). Стенд MAY тимчасово зменшити `DESCALE_PHASE_VOLUME_ML` / hold / pulses **лише** в секції Tunables основної.

### Гідравлічний шлях (очікування стенду)

На EC685 розведення потоку **механічне** (ручка пари + пружинний клапан групи). Прошивка **не** керує шляхом рідини і **не** заявляє керування соленоїдом / триходовим клапаном:

| Ручка пари | Очікуваний основний вихід (гідравліка) | Поведінка FSM |
| --- | --- | --- |
| Відкрита під час `PHASE1` / `PHASE2` | лінія пари / панарело (майже нульовий опір; невелика частина може підтискати клапан групи) | імпульси як звичайно |
| Закрита mid-phase | потік через холдер / групу (тиск зростає) | імпульси **продовжуються**; фаза **не** завершується лише через close |

Вимога відкритої ручки + `B3` на старті / resume — UI/безпека старту, не програмне перемикання гідравліки.

Стенд і сценарії: [`quickstart.md`](../specs/002-descaling-program/quickstart.md).

---

## Посилання

- Фіча `001`: [`specs/001-main-brew-logic/`](../specs/001-main-brew-logic/)
- Фіча `002` (декальцинація): [`specs/002-descaling-program/`](../specs/002-descaling-program/)
- FSM brew/steam: [`contracts/main-fsm.md`](../specs/001-main-brew-logic/contracts/main-fsm.md)
- FSM descale: [`contracts/descale-fsm.md`](../specs/002-descaling-program/contracts/descale-fsm.md)
- Tunables `001`: [`contracts/tunable-constants.md`](../specs/001-main-brew-logic/contracts/tunable-constants.md)
- Tunables `DESCALE_*`: [`contracts/descale-tunables.md`](../specs/002-descaling-program/contracts/descale-tunables.md)
- Panel UART (споживач): [`contracts/panel-uart.md`](../specs/001-main-brew-logic/contracts/panel-uart.md)
- Hold UART (`B3`/`R3`): [`contracts/panel-hold-uart.md`](../specs/002-descaling-program/contracts/panel-hold-uart.md)
- Контракт панелі: [`button-panel-protocol.md`](button-panel-protocol.md)
- База нагріву: [`thermoblock-pi-heater.md`](thermoblock-pi-heater.md) / `006`
- Штатна уставка ~53 °C: [`pic16f1938-operating-modes.md`](pic16f1938-operating-modes.md)
- Робоча основна: [`scripts/015_feedforward_pid.cpp`](../scripts/015_feedforward_pid.cpp) / [`feedforward-pid.md`](feedforward-pid.md)
- Панель жестів: [`button-panel-ui.md`](button-panel-ui.md)
- Тестовий лінк: [`scripts/012_main_panel_link.cpp`](../scripts/012_main_panel_link.cpp)
- Стенд `001`: [`quickstart.md`](../specs/001-main-brew-logic/quickstart.md)
- Стенд `002`: [`quickstart.md`](../specs/002-descaling-program/quickstart.md)
