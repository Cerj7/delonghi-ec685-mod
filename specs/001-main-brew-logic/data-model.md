# Data Model: Main Brew Logic (EC685)

Оновлено після clarify 2026-11-15: dual steam targets, pot ranges, OLED layouts; HE1/HE0 telemetry (FR-034) + shared OLED labels.

Оновлено після clarify/plan 2026-12-27: класифікатор жестів на панелі; коди `B*`/`D*`/`L*`; tunables `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS`.

Оновлено після clarify/plan 2026-12-30: класифікатор лише для «1»; «2» дає `B2` на confirmed press; `D2`/`L2` не існують.

Оновлено після clarify/plan 2026-12-30 (warmup): ціль `ESPRESSO_WARMUP_TARGET_C` (110 °C) до кінця першого проливу; прапорець `firstEspressoPourDone`.

## Entities

### MachineState (FSM)

Фаза життєвого циклу основної плати.

| Value | Meaning | Panel indication (typical) |
| --- | --- | --- |
| `ESPRESSO_HEAT` | Початковий / повторний розігрів еспресо (також одразу після power-on); heat-up ПІ; OLED FR-034 | `HE1`… |
| `ESPRESSO_READY` | Готовність до еспресо; OLED FR-034 (у т.ч. після cold flush / brew / `LT0`) | після `HE0` або `LT0` |
| `COLD_FLUSH` | Холодний пролив / промив групи (`B1`); якщо це перший пролив після power-on — ТЕН тримає 110 °C, інакше ТЕН OFF; OLED countdown | `P11`…`P10` |
| `BREW_2` | Пролив 2 еспресо (преінфузія / пауза / пролив); OLED FR-008 labels | `P21`…`P20` |
| `STEAM_HEAT` | Нагрів до `STEAM_READY_TARGET_C` (120 °C); heat-up ПІ | `HS1`… |
| `STEAM_READY` | Пар готовий; утримання **120 °C**; ручка / авто-`HS1` (закрита); вихід лише `B1`/`B2` | `HS0` |
| `STEAM_FLOW` | Подача пару (ручка відкрита); ціль **128 °C**; імпульси без паузи; steam-flow ПІ | `SS1` |
| `STEAM_COOL` | Охолодження після `B1`/`B2` з пару; ТЕН OFF; OLED FR-029 (`Valve …`); `B3` → пар | `LT1`…`LT0` |
| `FAULT` | Невалідна термопара / cutoff / аварія | дисплей аварії; ТЕН/помпа OFF |

> Примітка імплементації: колишній `BREW_1` **перейменовано** в `COLD_FLUSH`.

**Transitions** (скорочено; повний контракт — [contracts/main-fsm.md](./contracts/main-fsm.md)):

- Power-on → `ESPRESSO_HEAT` (`HE1`); `firstEspressoPourDone=false`; ціль = 110 °C
- `ESPRESSO_HEAT` + ready criterion від 110 °C → `ESPRESSO_READY` (`HE0`)
- `ESPRESSO_READY` + `B1` → `COLD_FLUSH` (`P11`); + `B2` → `BREW_2` (`P21`); + `B3` → `enterSteam()`
- `COLD_FLUSH` + timeout/`B1` → `ESPRESSO_READY` (`P10`); якщо це був перший пролив — `firstEspressoPourDone=true`, ціль = pot
- `BREW_2` + `B2` → `ESPRESSO_READY` (`P20`); якщо це був перший пролив — `firstEspressoPourDone=true`, ціль = pot
- `STEAM_HEAT` + `Tt ≥ STEAM_READY_TARGET_C` → `STEAM_READY` (`HS0`); якщо ручка відкрита → одразу `STEAM_FLOW` (ціль 128); `B1`/`B2` → `coolOrReady()`
- `STEAM_READY` + handle open → `STEAM_FLOW` (ціль 128); `Tt < 120` (ручка закрита) → `STEAM_HEAT`; `B1`/`B2` → `coolOrReady()`
- `STEAM_FLOW` + handle close → `SS0`, ціль 120 → `STEAM_READY`; Tt drop → **залишитись** у flow; `B1`/`B2` → `coolOrReady()`
- `STEAM_COOL` + handle open → pulse; ready → pump 0 + `LT0`; `B3` → `enterSteam()`
- Any active + fault → `FAULT` (вихід v1: лише power cycle)

### TemperatureSetpoint

| Field | Type | Source | Notes |
| --- | --- | --- | --- |
| `espressoTargetC` | float | Pot `A1` | Шкала `TARGET_MIN_C`…`TARGET_MAX_C` (**85…105 °C**); off-band біля мінімуму діє лише після першого проливу |
| `espressoHoldTargetC` | float | Derived | До `firstEspressoPourDone` = `ESPRESSO_WARMUP_TARGET_C` (110); після — `espressoTargetC` |
| `activeTargetC` | float | Derived | `espressoHoldTargetC`, або `STEAM_READY_TARGET_C` (120), або `STEAM_FLOW_TARGET_C` (128); у cool — орієнтир еспресо (ТЕН OFF) |
| `firstEspressoPourDone` | bool | RAM | `false` на power-on; `true` після `P20`/`P10` першого проливу з ready. Steam-exit прапорець не ставить |
| `mode` | enum | FSM | `ESPRESSO` \| `STEAM_READY` \| `STEAM_FLOW` \| `COOL` |

**Validation**: Невалідна Tt → нагрів заборонено. Cutoff `SAFETY_CUTOFF_C` (>128 °C) → ТЕН OFF.

### PumpSetpoint

| Field | Type | Source | Notes |
| --- | --- | --- | --- |
| `potPumpPercent` | uint8 | Pot `A0` | Мапінг на `PUMP_MIN_PCT`…`PUMP_MAX_PCT` (**50…100 %**) |
| `pumpCommandPct` | uint8 | FSM | 0 поза дозволеними контекстами; інакше flush / preinfuse / pot / pulse |

### ColdFlushProfile

| Field | Constant | Default |
| --- | --- | --- |
| durationMs | `COLD_FLUSH_MS` | 4000 (стенд може відрізнятись) |
| powerPct | `COLD_FLUSH_PCT` | 100 |
| heater | first pour: hold 110 °C (base PI); later: forced OFF | — |
| panel | `P11` / `P10` | early stop on repeat `B1` |
| oled | countdown | «Cold flush N s» (`N=ceil(remainingMs/1000)`) |

### BrewProfile

| Field | Constant | Default |
| --- | --- | --- |
| preinfusionMs | `PREINFUSION_MS` | 2000 |
| preinfusionPct | `PREINFUSION_PCT` | стенд (Tunables у прошивці) |
| pauseMs | `PREINFUSION_PAUSE_MS` | 2000 |
| brewPct | pot `A0` | `PUMP_MIN_PCT`…`PUMP_MAX_PCT` live after pause |
| phase | enum | `PREINFUSE` \| `PAUSE` \| `FLOW` |
| heaterProfile | derived | `PREINFUSE`/`PAUSE` → base; `FLOW` → brew-flow |
| oled | brew metrics | `T_current` / `T_target` / `Heat_power` / `Pump_current` (без `Pump_target`) |

Лише для `BREW_2` (не для `COLD_FLUSH`).

### OledLayout

| Context | Fields / labels (full \| short) |
| --- | --- |
| `ESPRESSO_HEAT` / `ESPRESSO_READY` | FR-034: `T_current`\|`T_now`, `T_target`\|`T_tar`, `Heat_power`\|`Heat`, `Pump_current`\|`P_now` + `Pump_target`\|`P_tar` на 4-му рядку |
| `BREW_2` | FR-008: `T_current`\|`T_now`, `T_target`\|`T_tar`, `Heat_power`\|`Heat`, `Pump_current`\|`P_now` |
| `COLD_FLUSH` | «Cold flush N s» (або UA якщо шрифт дозволяє) |
| Steam (`HS*`/`SS*`) + `STEAM_COOL` | FR-029: `T_current`\|`T_now`, `Heat_power`\|`Heat`, `Valve open`\|`Valve close` (коротко `V open`\|`V close`); у cool Heat=0 |
| `FAULT` | fault message |

**Rules**: заборонені сирі `Tt`/`S`/`H`/`Pp`/`Ps` і голі `open`/`close`; heat/ready/brew refresh ≥ `BREW_DISPLAY_INTERVAL_MS`; `Pump_current` = фактична команда; `Pump_target` = pot A0 (лише FR-034).

### PanelEvent / PanelCommand

| Direction | Codes |
| --- | --- |
| In (panel → main) | `B1` (одиночне «1» після класифікації), `B2` (confirmed press «2»), `D1` (double «1»), `L1` (long «1»), `B3`/`R3` (пар press/release). `D2`/`L2` панель не шле |
| Out (main → panel) | `HE1`/`HE0`, `P11`/`P10`, `P21`/`P20`, `HS1`/`HS0`, `SS1`/`SS0`, `LT1`/`LT0`, `DC1`/`DC0`/`DC2`/`DCX` |
| Service (USB → main) | `DC0` (обов’язково); опційно тестові `DC1`, `TIME`, зменшений інтервал |

Формат: ASCII ≤3 символи + `\n`, UART 19200 8N1. `LT1` = LED3 double-blink. Панель `011` оновлюється разом з основною.

### EspressoGestureClassifier (panel only, кнопка «1»)

Один екземпляр лише для «1 еспресо». Деталі — [contracts/panel-gestures.md](./contracts/panel-gestures.md).

| Field | Type | Notes |
| --- | --- | --- |
| `phase` | enum | `IDLE` / `WAIT_SECOND` / `WAIT_GAP` / `LONG_LATCH` / `DOUBLE_LATCH` |
| `t0Ms` | uint32 | `millis()` першого confirmed press «1» |
| `doubleWindowMs` | const | `BTN_DOUBLE_CLICK_MS` (дефолт 600) на початку `011` |
| `longPressMs` | const | `BTN_LONG_PRESS_MS` (дефолт 2000) на початку `011` |

**Rules**: emit `B1` лише коли жест «1» уже не double/long; `D1` на початку другого press «1»; `L1` у момент порога long; після `D1` утримання другого press ≥ long **не** дає `L1`. Натискання «2» жест «1» не скасовує.

### Espresso2Press (panel only, кнопка «2»)

Класифікатора немає.

| Field | Type | Notes |
| --- | --- | --- |
| emit | `B2` | На кожен confirmed press «2» після debounce |
| release | — | Release «2» кадру не шле |
| double / long | — | Не класифікуються; `D2`/`L2` не шлються |

**Rules**: друге confirmed press «2» = ще один `B2`; утримання ≥ 2 с не скасовує вже надісланий `B2`.

### WaterCounter

| Field | Type | Notes |
| --- | --- | --- |
| `pulses` | uint32 | Імпульси з `FLOWMETER_PIN` (внутрішня логіка / лог; **не** обов’язкове OLED-поле) |
| `displayValue` | derived | опційно мл якщо `FLOW_PULSES_PER_ML > 0` |
| `reset` | action | На старті `COLD_FLUSH` / `BREW_2` |

### SteamPulse

| Field | Constant | Default |
| --- | --- | --- |
| onMs | `STEAM_PULSE_ON_MS` | стенд (Tunables) |
| offMs | `STEAM_PULSE_OFF_MS` | 880 |
| powerPct | `STEAM_PULSE_PCT` | 100 |
| phase | enum | ON / OFF while handle open in `STEAM_FLOW` **або** `STEAM_COOL` |

### DecalcTimer

| Field | Storage | Notes |
| --- | --- | --- |
| `accumulatedOnSeconds` | EEPROM | Накопичений **uptime** під живленням (v1 без RTC / wall-clock) |
| `dcLatched` | EEPROM + RAM | `DC1` уже надіслано |
| `intervalSeconds` | const | `DECALC_INTERVAL_DAYS * 86400` с роботи |
| `saveEverySeconds` | const | `DECALC_SAVE_EVERY_S` |

**Rules**:
- Після `accumulatedOnSeconds ≥ intervalSeconds` → один `DC1`, `dcLatched=true`
- USB `DC0` → панель `DC0`, `dcLatched=false`, `accumulatedOnSeconds=0`
- Не блокує еспресо / cold flush

### HeaterControl (from 006 + FR-027)

| Field | Notes |
| --- | --- |
| `tempBlockC`, `tempValid` | MAX6675 #1 |
| `heaterPercent`, integral, window | ПІ + time PWM |
| `activeKp`, `activeKi` | Вибір профілю: heat-up / base / brew-flow / steam-flow |
| `pumpCommandPct` | 0 поза cold flush / brew-2 / steam(+cool) pulse |

### HeaterPiProfile

| Profile | Constants | Defaults | Active when |
| --- | --- | --- | --- |
| heat-up | `HEATER_KP_HEAT` / `HEATER_KI_HEAT` | **стенд у прошивці** (> base) | `ESPRESSO_HEAT`, `STEAM_HEAT` |
| base | `HEATER_KP` / `HEATER_KI` | стенд (типово 5.0 / 0.05) | Idle, ready, brew PREINFUSE/PAUSE, `STEAM_READY` |
| brew-flow | `HEATER_KP_BREW` / `HEATER_KI_BREW` + FF | **стенд у прошивці** | `BREW_2` phase `FLOW` only |
| steam-flow | `HEATER_KP_STEAM` / `HEATER_KI_STEAM` + FF | **стенд у прошивці** | Entire `STEAM_FLOW` |
| *(forced off)* | — | heaterPercent=0 | `COLD_FLUSH` після першого проливу, `STEAM_COOL`, `FAULT` |
| first `COLD_FLUSH` | base `HEATER_KP` / `HEATER_KI` | стенд | Перший пролив після power-on; ціль 110 °C |

**Rules**: brew-flow > steam-flow; heat-up > base; цілі без offset; FF лише під час brew-`FLOW` / `STEAM_FLOW`; `SAFETY_CUTOFF_C` спільний (>128); критерії `HE0`/`HS0` не послаблюються; **не відкочувати** стендові Kp/Ki/FF у цій ітерації.

## Validation Rules (cross-cutting)

1. Espresso heat ready (`HE0`): `Tt ≥ espressoHoldTargetC − READY_BAND_C` continuously for `READY_HOLD_MS` (no upper bound). До першого проливу `espressoHoldTargetC` = 110 °C.
2. Espresso cool ready (`LT0`): `Tt ≤ espressoHoldTargetC + READY_BAND_C` continuously for `READY_HOLD_MS` (upper bound only). До першого проливу орієнтир = 110 °C.
3. Steam ready (`HS0`): `Tt ≥ STEAM_READY_TARGET_C` (120) → immediate. In `STEAM_READY` handle closed: `Tt < 120` → auto `STEAM_HEAT`. In `STEAM_FLOW`: target 128; Tt drop does **not** leave flow / pause pump.
4. During `ESPRESSO_HEAT`: ignore `B1`/`B2`/`B3` and `D1`/`L1`.
5. During `COLD_FLUSH`: only classified `B1` stops early (≤ `ESPRESSO_BUTTON_REACT_MAX_MS`); OLED countdown; duration `COLD_FLUSH_MS` @ 100 %. If this is the first pour after power-on, heater holds 110 °C; otherwise heater OFF. `B2`/`D1`/`L1` ignore. Completing the first flush sets `firstEspressoPourDone`.
6. During `BREW_2`: only `B2` (confirmed press «2») stops (≤ `BUTTON_REACT_MAX_MS`); brew-flow PI only in phase `FLOW`; OLED FR-008 labels (no `Pump_target`). `B1`/`D1`/`L1` ignore.
6b. During `ESPRESSO_HEAT` / `ESPRESSO_READY`: OLED FR-034 (5 values / 4 rows; includes `Pump_target`).
7. During `HS1`/`HS0`/`SS*`: classified `B1` or immediate `B2` → `coolOrReady()`; `B3` ignored; no idle auto-exit. `B2` steam-exit ≤ `BUTTON_REACT_MAX_MS`.
8. During `STEAM_COOL`: heater OFF; open handle → pulse; cool-ready → pump 0 + `LT0`; OLED steam layout; `B3` = `enterSteam()`.
9. Pump MUST be 0% outside `COLD_FLUSH`, brew-2 FLOW/preinfuse, and steam/cool pulse ON phases.
10. Pot A1 → 85…105 °C; pot A0 → 50…100 %. До завершення першого проливу pot A1 не змінює активну ціль еспресо (вона = 110 °C). Після першого проливу наступний старт з ready дозволений одразу, навіть якщо `Tt` ще вища за pot.
11. Fault forces heater OFF, pump 0, latch `FAULT` until **power cycle**.
12. Heater PI profile switches within ≤ one `CONTROL_INTERVAL_MS` when entering/leaving heat-up / `FLOW` / `STEAM_FLOW`.
