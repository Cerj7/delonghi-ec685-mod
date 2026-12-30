// Основна Nano EC685 — версія 015 на основі 013_main_brew_logic.cpp.
// Еспресо: Feed-forward за витратою D5 + PID за металом термоблока D11.
// Після power-on ціль еспресо = ESPRESSO_WARMUP_TARGET_C, не pot A1,
// до кінця першого проливу (FR-001 / SC-025). Pot A1 як і раніше
// мапиться в espressoTargetC (TARGET_MIN_C…TARGET_MAX_C).
// Перший COLD_FLUSH тримає ESPRESSO_WARMUP_TARGET_C; наступні — ТЕН OFF.
// Термопара A2: бачок у перші 2 с, далі температура кави для USB-плотера.
// Порядок запуску, параметри й телеметрія: docs/feedforward-pid.md.
//
// Піни — за pinout у readme.md (після перенесення термопар):
//   D2  Zero-Cross диммера (INT0, Timer1)
//   D3  GATE диммера → симистор помпи
//   D4  SSR ТЕНу — вихід часового ШІМ (HIGH = нагрів)
//   D5  флоуметр — PCINT pulse counter (WaterCounter)
//   D6  штатний SDD — не використовується
//   D8  PANEL_TX → D5 плати кнопок (UART 19200)
//   D9  PANEL_RX ← D6 плати кнопок (UART 19200)
//   D10 ручка пари — isSteamHandleOpen()
//   D11 CS термопари #1 — термоблок   ← регулятор і показ
//   A2  CS термопари #2 — бачок при старті, далі вихід кави
//   D12 SO / D13 SCK — спільна шина MAX6675
//   A0  потенціометр помпи (PUMP_MIN_PCT…PUMP_MAX_PCT)
//   A1  потенціометр температури (TARGET_MIN_C…TARGET_MAX_C; ціль еспресо
//       після першого проливу; до того ціль = ESPRESSO_WARMUP_TARGET_C)
//   A4 / A5 — OLED I2C
//
// Бібліотеки (Менеджер бібліотек Arduino IDE):
//   1. Adafruit GFX Library
//   2. Adafruit SSD1306
//   3. MAX6675 library (by Adafruit)
//   4. NeoSWSerial (панель UART @ 19200). Обов'язково в NeoSWSerial.h увімкнути
//      NEOSWSERIAL_EXTERNAL_PCINT — інакше бібліотека займає всі PCINT* і
//      конфліктує з ISR флоуметра на D5 (__vector_5). Скетч сам: PCINT0→panel,
//      PCINT2→flowmeter. (SoftwareSerial має ту саму проблему.)
//   5. EEPROM (декальцинація)
//
// Режими панелі, пари й декальцинації: docs/main-brew-logic.md.

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <max6675.h>
#include <avr/wdt.h>
#include <util/atomic.h>
#include <math.h>
#include <string.h>
#include <NeoSWSerial.h>
#include <EEPROM.h>

// =============================================================================
// Tunables — specs/001-main-brew-logic/contracts/tunable-constants.md
//             + specs/002-descaling-program/contracts/descale-tunables.md
// Усі бізнес °C / мс / % / періоди тут. У тілі FSM/loop — лише імена констант
// (допустимі 0/1 для булевої логіки, індекси циклів, розміри буферів протоколу).
// =============================================================================

// --- Temperatures (°C) ---
// Потенціометр A1: проти годинникової → TARGET_MIN_C (холодний стан / нагрів OFF),
// за годинниковою → TARGET_MAX_C. FR-001.
const float TARGET_MIN_C = 85.0f;       // Низький край потенціометра еспресо (FR-030)
const float TARGET_MAX_C = 105.0f;      // Верхній край потенціометра еспресо (FR-030)
// Ціль еспресо після power-on до кінця першого проливу (FR-001 / SC-025).
// MUST бути вище TARGET_MAX_C і нижче STEAM_READY_TARGET_C.
const float ESPRESSO_WARMUP_TARGET_C = 110.0f;
const float TARGET_OFF_BAND_C = 1.0f;   // Біля мінімуму = нагрів OFF лише після першого проливу
// Dual steam targets (FR-032): ready/HS0 = 120; flow/handle-open = 132.
const float STEAM_READY_TARGET_C = 120.0f;  // Нагрів / HS0 / auto-HS1 (ручка закрита)
const float STEAM_FLOW_TARGET_C = 145.0f;   // Підтримка під час STEAM_FLOW (ручка відкрита)
// Legacy alias = ready target; не використовувати як ціль у STEAM_FLOW (T080).
const float STEAM_TARGET_C = STEAM_READY_TARGET_C;
// FR-011: HS0 = Tt ≥ STEAM_READY_TARGET_C (без верхньої смуги). STEAM_READY_BAND_C не
// використовується для HS0; залишено для сумісності (див. contracts/tunable-constants.md).
const float STEAM_READY_BAND_C = 0.0f;
// HE0: нижня межа (Tt ≥ target − band); верхньої немає. LT0: верхня (Tt ≤ target + band).
const float READY_BAND_C = 1.0f;        // Допуск готовності еспресо / після LT1 (FR-002)
const float HEATER_DEADBAND_C = 0.5f;   // Мертва зона ПІ (інтеграл «замерзає»)
// FR-027: документований допустимий короткочасний overshoot над ціллю під час/
// після heat-up (стенд; не окремий cutoff). Орієнтир ≤ цього; FAULT лише через
// SAFETY_CUTOFF_C. Див. contracts/tunable-constants.md.
const float HEAT_UP_OVERSHOOT_OK_C = 5.0f;
// Аварійний поріг перегріву термоблоку (FR-013 / FR-018 / T032): якщо Tt ≥ цього
// значення → ТЕН OFF, помпа 0, OLED «FAULT», скидання лише power cycle.
// MUST бути строго вище STEAM_FLOW_TARGET_C (FR-032 / contracts/tunable-constants.md).
const float SAFETY_CUTOFF_C = 155.0f;
const float TEMP_VALID_MIN_C = 1.0f;    // Нижня правдоподібність термопари
const float TEMP_VALID_MAX_C = 200.0f;  // Верхня правдоподібність термопари

// Тимчасово до ремонту панелі: після B2 може приходити зайвий B1.
constexpr bool B1_COLD_FLUSH_ENABLED = false;

// --- Timing (ms unless noted) ---
const unsigned long READY_HOLD_MS = 1000;            // Утримання в смузі перед HE0/LT0 (FR-002, SC-001)
const unsigned long COLD_FLUSH_MS = 3000;            // Тривалість холодного проливу B1 (FR-004)
const unsigned long PREINFUSION_MS = 2000;           // Тривалість преінфузії (FR-004, SC-002)
const unsigned long PREINFUSION_PAUSE_MS = 2000;     // Пауза після преінфузії (FR-004, SC-002)
const unsigned long STEAM_PULSE_ON_MS = 110;         // Імпульс помпи пару ON (SC-006)
const unsigned long STEAM_PULSE_OFF_MS = 780;       // Імпульс помпи пару OFF (SC-006)
// FR-014 / SC-007: Idle→LT1 вимкнено (session 4). 0 = вимкнено. Залишено як
// Tunable на випадок стенду — contracts/tunable-constants.md.
const unsigned long STEAM_IDLE_EXIT_MS = 0;
const unsigned long HEATER_WINDOW_MS = 1000;         // Вікно часового ШІМ ТЕНу
const unsigned long CONTROL_INTERVAL_MS = 100;       // Період перерахунку ПІ
const unsigned long BLOCK_TEMP_INTERVAL_MS = 250;    // Опитування MAX6675 (≥220 мс)
const unsigned long MAX6675_BOOT_DELAY_MS = 500;     // Перша конверсія MAX6675 після живлення (setup)
const unsigned long MS_PER_S = 1000UL;               // SI: мс → с (ПІ dt, decalc uptime)
const unsigned long POT_INTERVAL_MS = 20;            // Опитування потенціометрів
const unsigned long OLED_INTERVAL_MS = 200;          // Оновлення OLED (поза brew ≥2 Гц)
const unsigned long BREW_DISPLAY_INTERVAL_MS = 500;  // OLED heat/ready/brew/flush (SC-004/016/017; FR-008/033/034)
const unsigned long SERIAL_INTERVAL_MS = 500;        // Періодичний USB-лог
const unsigned long WATCHDOG_TIMEOUT_MS = 2000;      // WDT (апаратно: WDTO_2S)
const unsigned long BUTTON_REACT_MAX_MS = 300;       // SLA ручки пари / авто-HS1 / STEAM_COOL і старту/стопу/steam-exit B2 (SC-002/003/006/007)
// ESPRESSO_BUTTON_REACT_MAX_MS (SC-003): SLA зупинки повторним класифікованим B1
// = панельний BTN_DOUBLE_CLICK_MS + debounce + UART. До B2 не застосовується.
// Не таймер жестів на 015; BTN_DOUBLE_CLICK_MS / BTN_LONG_PRESS_MS живуть лише на 011.
const unsigned long TIMING_TOLERANCE_MS = 200;       // Допуск стендових перевірок (SC-002/SC-007)

// --- Powers (%) ---
// Холодний пролив B1 (FR-004). Перший COLD_FLUSH тримає
// ESPRESSO_WARMUP_TARGET_C; наступні COLD_FLUSH — ТЕН OFF (FR-028).
const uint8_t COLD_FLUSH_PCT = 100;
const uint8_t PREINFUSION_PCT = 80;   // Преінфузія (FR-004, SC-002)
const uint8_t STEAM_PULSE_PCT = 100;  // Імпульс пари (SC-006)
const uint8_t PUMP_OFF_PCT = 0;       // Явний «стоп» помпи
// Потенціометр A0: проти годинникової → PUMP_MIN_PCT, за годинниковою → PUMP_MAX_PCT (FR-031).
const uint8_t PUMP_MIN_PCT = 50;      // Низький край потенціометра помпи
const uint8_t PUMP_MAX_PCT = 100;     // Верхній край потенціометра помпи

// --- PI / pots / dimmer ---
// Kp: %/°C; Ki: %/(°C·с); Ti = Kp/Ki ≈ 100 с. Калібрувати docs/thermoblock-pi-heater.md.
// Профілі ПІ прогріву, очікування, пари та декальцинації успадковано з 013.
const float HEATER_KP = 5.0f;         // Базовий ПІ Kp
const float HEATER_KI = 0.05f;        // Базовий ПІ Ki
const float HEATER_KP_HEAT = 12.0f;   // Heat-up Kp (стартово ~2.4× base; стенд) (FR-027)
const float HEATER_KI_HEAT = 0.12f;   // Heat-up Ki (стартово ~2.4× base; стенд) (FR-027)
// Модель і початкові коефіцієнти PID для преінфузії та основного проливу.
const unsigned long INLET_CAPTURE_MS = 2000;
const unsigned long FLOW_RATE_WINDOW_MS = 500;
const float WATER_HEAT_CAPACITY_J_ML_C = 4.184f;
const float HEATER_RATED_W = 1350.0f;
const float BREW_KP = 5.0f;            // % / °C
const float BREW_KI = 0.25f;           // % / (°C·с)
const float BREW_KD = 2.0f;            // %·с / °C
const float BLOCK_SLOPE_FILTER_S = 0.75f;
const float BREW_PID_LIMIT_PCT = 20.0f;
const float HEATER_KP_STEAM = 15.0f;  // Steam-flow Kp (~3× base, стенд) — увесь STEAM_FLOW (FR-027)
const float HEATER_KI_STEAM = 0.15f; // Steam-flow Ki (~3× base, стенд) (FR-027)
const uint8_t HEATER_FF_STEAM_PCT = 15; // Адитивний FF % під час STEAM_FLOW (FR-027)
const uint8_t POT_SAMPLES = 8;                 // Усереднення АЦП
const float POT_SMOOTHING = 0.3f;              // EMA потенціометрів (0…1)
const uint8_t DIMMER_HYSTERESIS = 2;           // Гістерезис рівня диммера
const uint8_t TEMP_INVALID_STREAK_LIMIT = 3;   // Підряд невалідних читань → fault

// --- Decalc (accumulated uptime, no RTC; FR-016, SC-008) ---
const unsigned long DECALC_INTERVAL_DAYS = 28;
const unsigned long DECALC_INTERVAL_S =
    DECALC_INTERVAL_DAYS * 86400UL;  // Секунди uptime; для стенду можна зменшити
const uint16_t DECALC_EEPROM_MAGIC = 0xEC85u;  // Валідація блоку EEPROM (EC685)
const unsigned long DECALC_SAVE_EVERY_S = 60;  // Flush uptime в EEPROM (допуск SC-008)

// --- Descale program (specs/002-descaling-program/contracts/descale-tunables.md) ---
// FR-016 / SC-007: усі бізнес-літерали програми декальцинації лише тут; у тілі
// FSM/loop — імена констант. Об’ємні сценарії потребують FLOW_PULSES_PER_ML > 0.
// Hold / enter
const unsigned long DESCALE_HOLD_PROMPT_MS = 1000;     // OLED-відлік після утримання (FR-003)
const unsigned long DESCALE_HOLD_ENTER_MS = 10000;     // Утримання → DESCALE_PREP (FR-001, SC-001)
const unsigned long DESCALE_HOLD_ENTER_TOL_MS = 200;   // Допуск стенду SC-001 (тест)
// Volume / flow
const unsigned long DESCALE_PHASE_VOLUME_ML = 1000;    // Ціль об’єму фази 1 і 2 (FR-009)
// Phase 1 (clean)
const unsigned long DESCALE_PHASE1_ON_MS = 500;        // Імпульс помпи ON (FR-007, SC-003)
const unsigned long DESCALE_PHASE1_OFF_MS = 1000;      // Пауза відмочування (FR-007)
const unsigned long DESCALE_PHASE1_NOFLOW_MS = 1000;   // No-flow під час ON → refill/complete (FR-010)
// Phase 2 (rinse)
const unsigned long DESCALE_PHASE2_ON_MS = 500;        // Імпульс помпи ON (FR-008, SC-003)
const unsigned long DESCALE_PHASE2_OFF_MS = 500;       // Пауза між імпульсами (FR-008)
const unsigned long DESCALE_PHASE2_NOFLOW_MS = 1500;   // No-flow під час ON → refill/complete (FR-012)
// Heater / power
const float DESCALE_PHASE1_TEMP_C = 53.0f;             // Уставка ТЕНа лише в DESCALE_PHASE1 (FR-006)
const uint8_t DESCALE_PUMP_PCT = 100;                  // Потужність під час ON (не потенціометр)
// Timing tolerances (test aids)
const unsigned long DESCALE_PULSE_TOL_MS = 50;         // Допуск SC-003
const unsigned long DESCALE_DC0_MAX_LATENCY_MS = 1000; // Допуск SC-005 (DC0 після фази 2)

// --- Link / buffers (contracts/panel-uart.md; як у 012_main_panel_link.cpp) ---
// D9 RX ← D6 панелі, D8 TX → D5 панелі, 8N1 @ LINK_BAUD; USB debug @ PC_BAUD.
const uint8_t PANEL_RX_PIN = 9;
const uint8_t PANEL_TX_PIN = 8;
const long LINK_BAUD = 19200;
const long PC_BAUD = 115200;
const uint8_t LINK_CODE_MAX_LEN = 3;  // Макс. довжина коду панелі (напр. P11)

// --- Калібрування флоуметра ---
// Контрольний пролив 1 л через встановлений ODE AB32-S21PO12C-11R дав 2855 імпульсів.
const float FLOW_PULSES_PER_ML = 2855.0f / 1000.0f;

// --- OLED 0.91" 128x32 I2C (SDA=A4, SCL=A5) ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 32
#define OLED_RESET -1
#define OLED_I2C_ADDR 0x3C
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// --- Термопара термоблоку (MAX6675 #1, CS = D11) ---
#define THERMO_SO 12
#define THERMO_SCK 13
#define THERMO_CS_BLOCK 11
#define THERMO_CS_TANK A2
// Обидва конструктори MAX6675 тримають відповідний CS у HIGH до читання.
MAX6675 thermoT(THERMO_SCK, THERMO_CS_BLOCK, THERMO_SO);
MAX6675 thermoWater(THERMO_SCK, THERMO_CS_TANK, THERMO_SO);

// --- Піни ---
#define DIMMER_ZERO_CROSS_PIN 2
#define DIMMER_GATE_PIN 3
#define HEATER_PIN 4
#define FLOWMETER_PIN 5
#define SDD_PIN 6
#define STEAM_HANDLE_PIN 10

#define PUMP_POT_PIN A0
#define TEMP_POT_PIN A1

NeoSWSerial panel(PANEL_RX_PIN, PANEL_TX_PIN);

// --- Panel UART framing (contracts/panel-uart.md; як у 012_main_panel_link.cpp) ---
char linkBuf[LINK_CODE_MAX_LEN + 1];
uint8_t linkLen = 0;

// --- USB Serial service (contracts/panel-uart.md Service Serial; FR-023 DC0) ---
char serviceBuf[LINK_CODE_MAX_LEN + 1];
uint8_t serviceLen = 0;

// --- Потужність помпи: калібрувальна крива диммера (літерали в масиві OK) ---
// Частка потужності (%) → рівень диммера AC_Dimmer (0…240).
// Диммер ріже фазу: рівень — затримка відкриття симистора після zero-cross
// (у бібліотеці: t = (19850 − 77·level) · 0.5 мкс). Див. docs/dimmer.md.
struct DimmerPoint {
  uint8_t percent;
  uint8_t level;
};

const DimmerPoint DIMMER_CURVE[] = {
    {0, 0},   {5, 51},   {10, 65},  {15, 76},  {20, 85},  {25, 94},  {30, 101},
    {35, 108}, {40, 115}, {45, 121}, {50, 128}, {55, 134}, {60, 141}, {65, 148},
    {70, 155}, {75, 162}, {80, 170}, {85, 180}, {90, 191}, {95, 205}, {100, 240},
};
const uint8_t DIMMER_CURVE_POINTS = sizeof(DIMMER_CURVE) / sizeof(DIMMER_CURVE[0]);

// --- Стан: термопара ---
float tempBlockC = NAN;
bool tempValid = false;
uint8_t tempInvalidStreak = 0;
float blockSlopeCPerS = 0.0f;
float outletC = NAN;
float inletC = NAN;  // записується один раз, залишається в RAM до reset
unsigned long startupMs = 0;
float inletSampleSum = 0.0f;
uint8_t inletSamples = 0;
bool capturingInlet = true;

// --- Стан: помпа ---
// potPumpPercent — A0 → PUMP_MIN_PCT…PUMP_MAX_PCT (для FLOW); pumpCommandPct — фактична команда.
uint8_t potPumpPercent = PUMP_MIN_PCT;
uint8_t pumpCommandPct = PUMP_OFF_PCT;
volatile uint8_t pumpDimmerLevel = 0;  // loop записує, ISR переходу через нуль читає
float pumpFraction = 0.0f;  // згладжена позиція ручки A0, 0…1

// --- Стан: уставки (data-model TemperatureSetpoint) ---
enum TargetMode : uint8_t {
  TARGET_ESPRESSO = 0,
  TARGET_STEAM,
};

TargetMode targetMode = TARGET_ESPRESSO;
float espressoTargetC = TARGET_MIN_C;  // з A1 (TARGET_MIN_C…TARGET_MAX_C)
// Прапорець сеансу живлення (data-model TemperatureSetpoint). RAM only:
// false на power-on; true після P20/P10 першого проливу з ESPRESSO_READY.
// Steam-exit (LT1/LT0) прапорець не ставить. MUST NOT persist to EEPROM;
// MCU reset / power cycle лишає false. Статичний bool, без malloc.
bool firstEspressoPourDone = false;
float activeTargetC = TARGET_MIN_C;    // espresso / STEAM_READY_TARGET_C / STEAM_FLOW_TARGET_C
float targetFraction = 0.0f;    // згладжена позиція ручки A1, 0…1

// --- Ready criterion (READY_BAND_C + READY_HOLD_MS) ---
bool readyBandLatched = false;
unsigned long readyBandSinceMs = 0;

// --- Стан: ТЕН ---
uint8_t heaterPercent = 0;    // вихід ПІ = середня потужність за вікно, %
float brewFlowMlPerS = 0.0f;
uint32_t flowWindowStartPulses = 0;
unsigned long flowWindowStartMs = 0;
float brewIntegral = 0.0f;
float brewFeedforwardPct = 0.0f;
float heaterIntegral = 0.0f;  // інтегральна складова, %
bool heaterGateOn = false;    // фактичний стан виходу D4
unsigned long heaterWindowStartMs = 0;

bool displayOk = false;

unsigned long lastBlockTempMs = 0;
unsigned long lastPotMs = 0;
unsigned long lastControlMs = 0;
unsigned long lastOledMs = 0;
unsigned long lastSerialMs = 0;

// --- FSM (data-model.md / contracts/main-fsm.md) — без COLD_START ---
// Power-on → ESPRESSO_HEAT (HE1): ціль = ESPRESSO_WARMUP_TARGET_C, не pot A1.
// Handlers filled in user stories.
enum MachineState : uint8_t {
  ESPRESSO_HEAT = 0,
  ESPRESSO_READY,
  COLD_FLUSH,
  BREW_2,
  STEAM_HEAT,
  STEAM_READY,
  STEAM_FLOW,
  STEAM_COOL,
  // Descale FSM (data-model.md / contracts/descale-fsm.md) — stubs T006; handlers US1+
  DESCALE_HOLD,
  DESCALE_PREP,
  DESCALE_PHASE1,
  DESCALE_REFILL,
  DESCALE_WAIT_RINSE,
  DESCALE_PHASE2,
  DESCALE_REFILL_WATER,
  FAULT,
};

MachineState machineState = ESPRESSO_HEAT;

// --- DescaleHoldGesture (data-model.md; RAM only) ---
// Arms R3 routing (panel-hold-uart.md). Hold enter/cancel rules → T012+.
// Defaults: inactive → R3 no-op until hold arms active.
struct DescaleHoldGesture {
  unsigned long pressMs;  // millis() on B3
  bool active;            // waiting for R3 / timeout enter
  bool countdownVisible;  // after DESCALE_HOLD_PROMPT_MS
};

DescaleHoldGesture descaleHoldGesture = {0UL, false, false};

// Resume ESPRESSO_READY / ESPRESSO_HEAT after hold cancel (R3 mid-countdown).
// Captured in armDescaleHold(); not part of DescaleHoldGesture data-model row.
MachineState descaleHoldResumeState = ESPRESSO_READY;

// Last OLED countdown N while DESCALE_HOLD (force refresh on second change).
unsigned int lastDescaleCountdownSec = 0xFFFF;

// T014 / T021 / T022 / T025 / FR-005: OLED HANDLE_CLOSED overlay after B3 with
// closed steam handle in DESCALE_PREP / REFILL / WAIT_RINSE / REFILL_WATER.
bool descaleHandleClosedPrompt = false;

// --- DescaleSession (data-model.md; RAM only — no EEPROM phase checkpoint) ---
// Power cycle does not resume; phase / pulses live only in RAM.
enum DescaleSessionPhase : uint8_t {
  DESCALE_SESSION_NONE = 0,
  DESCALE_SESSION_PHASE1,
  DESCALE_SESSION_PHASE2,
};

enum DescalePulsePhase : uint8_t {
  DESCALE_PULSE_PHASE_ON = 0,
  DESCALE_PULSE_PHASE_OFF,
};

struct DescaleSession {
  DescaleSessionPhase phase;
  uint32_t phasePulses;               // pulses since phase start (refill keeps)
  DescalePulsePhase pulsePhase;       // ON | OFF
  unsigned long pulsePhaseStartedMs;  // start of current ON/OFF slice
  unsigned long lastFlowPulseMs;      // updated from ISR/counter during phase
  bool noFlowArmed;                   // true only during ON
};

DescaleSession descaleSession = {
    DESCALE_SESSION_NONE, 0UL, DESCALE_PULSE_PHASE_ON, 0UL, 0UL, false,
};

// --- DescaleUiPrompt (data-model.md; FR-017) ---
// IDs + Flash (F()/PROGMEM) UA strings. Show helpers below in OLED section.
// 128×32 @ text size 1 ≈ 21×4 glyphs; shorten/wrap only on overflow.
enum DescaleUiPrompt : uint8_t {
  DESCALE_UI_COUNTDOWN = 0,
  DESCALE_UI_PREP,
  DESCALE_UI_HANDLE_CLOSED,
  DESCALE_UI_PHASE1_RUN,
  DESCALE_UI_REFILL,
  DESCALE_UI_WAIT_RINSE,
  DESCALE_UI_PHASE2_RUN,
  DESCALE_UI_REFILL_WATER,
};

// Явний прототип не дає Arduino IDE вставити оголошення функції перед enum.
void printDescalePrompt(Print &out, DescaleUiPrompt id);

// --- Brew profile phase (data-model BrewProfile; FR-004) ---
enum BrewPhase : uint8_t {
  BREW_PHASE_PREINFUSE = 0,
  BREW_PHASE_PAUSE,
  BREW_PHASE_FLOW,
};

BrewPhase brewPhase = BREW_PHASE_PREINFUSE;
unsigned long brewPhaseStartMs = 0;

// SteamPulse (data-model): ON/OFF while STEAM_FLOW, handle open.
enum SteamPulsePhase : uint8_t {
  STEAM_PULSE_PHASE_ON = 0,
  STEAM_PULSE_PHASE_OFF,
};

SteamPulsePhase steamPulsePhase = STEAM_PULSE_PHASE_ON;
unsigned long steamPulsePhaseStartMs = 0;

// --- Inputs: steam handle + flowmeter (data-model SteamPulse / WaterCounter) ---
// INPUT_PULLUP + оптопара на GND → активний сигнал = LOW (як у 002/003).
// Якщо OLED показує OPEN при закритій ручці (або навпаки) — інвертувати цей прапор.
const bool STEAM_HANDLE_ACTIVE_LOW = false;

// WaterCounter.pulses — імпульси за поточний пролив; reset на старті COLD_FLUSH / BREW_2.
volatile uint32_t flowPulses = 0;

// --- DecalcTimer (data-model.md / research §7; FR-016, FR-023, SC-008) ---
// EEPROM layout @ DECALC_EEPROM_ADDR: magic | accumulatedOnSeconds | dcLatched.
// Non-blocking reminder only: dcLatched MUST NEVER gate brew/heat/steam FSM.
// EEPROM.flush deferred during COLD_FLUSH/BREW_2/STEAM_FLOW so AVR EEPROM write (~ms/byte)
// cannot stall pump/heater timing (SC-008 / constitution §III).
const int DECALC_EEPROM_ADDR = 0;
const unsigned long DECALC_MS_PER_S = MS_PER_S;  // ms → whole uptime seconds

struct DecalcEepromLayout {
  uint16_t magic;
  uint32_t accumulatedOnSeconds;
  uint8_t dcLatched;  // 0/1 у EEPROM
};

uint32_t accumulatedOnSeconds = 0;
bool dcLatched = false;
bool decalcEepromDirty = false;           // RAM ahead of EEPROM; flush when safe
unsigned long lastDecalcMs = 0;           // last millis sample for uptime
unsigned long decalcMsCarry = 0;          // leftover ms toward next whole second
unsigned long secondsSinceDecalcSave = 0; // toward DECALC_SAVE_EVERY_S flush

// ---------------------------------------------------------------------------
// Steam handle (D10) + flowmeter (D5)
// ---------------------------------------------------------------------------
// Ручка пари відкрита → true (подача пари / STEAM_FLOW).
bool isSteamHandleOpen() {
  const int raw = digitalRead(STEAM_HANDLE_PIN);
  return STEAM_HANDLE_ACTIVE_LOW ? (raw == LOW) : (raw == HIGH);
}

// PCINT ownership (NEOSWSERIAL_EXTERNAL_PCINT у NeoSWSerial.h):
//   PCINT0 / Port B — panel RX D9 → NeoSWSerial::rxISR(PINB)
//   PCINT2 / Port D — flowmeter D5 (PCINT21)
// На Nano зовнішні INT лише D2/D3; D2 зайнятий Zero-Cross диммера.
ISR(PCINT0_vect) {
  NeoSWSerial::rxISR(PINB);
}

ISR(PCINT2_vect) {
  // D5 — єдиний активний пін групи PCINT2, як у калібрувальній прошивці 014.
  if (PIND & _BV(PD5)) ++flowPulses;
}

void setupFlowmeterInterrupt() {
  pinMode(FLOWMETER_PIN, INPUT_PULLUP);
  PCICR |= (1 << PCIE2);
  PCMSK2 |= (1 << PCINT21);
}

// WaterCounter.reset — викликати на вході в COLD_FLUSH / BREW_2.
void resetFlowPulses() {
  noInterrupts();
  flowPulses = 0;
  interrupts();
}

uint32_t getFlowPulses() {
  noInterrupts();
  const uint32_t pulses = flowPulses;
  interrupts();
  return pulses;
}

// Опційний poll-шлях (без подвійного підрахунку з ISR): лише зчитування лічильника.
uint32_t pollFlowPulses() {
  return getFlowPulses();
}

float flowVolumeMl(uint32_t pulses) {
  if (FLOW_PULSES_PER_ML <= 0.0f) {
    return 0.0f;
  }
  return (float)pulses / FLOW_PULSES_PER_ML;
}

// T018 / FR-009: phase volume ≥ DESCALE_PHASE_VOLUME_ML (compare hook for T019/T020).
bool descalePhaseVolumeReached() {
  if (FLOW_PULSES_PER_ML <= 0.0f) {
    return false;
  }
  return flowVolumeMl(descaleSession.phasePulses) >= (float)DESCALE_PHASE_VOLUME_ML;
}

// T018 / FR-009: fold ISR flow counter into DescaleSession.phasePulses;
// stamp lastFlowPulseMs on new pulses (no-flow arm uses it in T019).
void accumulateDescalePhasePulses(unsigned long now) {
  // Імпульс, що надійде після зчитування та обнулення, увійде в наступну порцію.
  noInterrupts();
  const uint32_t delta = flowPulses;
  flowPulses = 0;
  interrupts();
  if (delta == 0UL) {
    return;
  }
  descaleSession.phasePulses += delta;
  descaleSession.lastFlowPulseMs = now;
}

// ---------------------------------------------------------------------------
// Помпа (диммер)
// ---------------------------------------------------------------------------
// Частка потужності (%) → рівень диммера за оберненою RMS-кривою.
uint8_t powerPercentToDimmerLevel(uint8_t percent) {
  if (percent >= 100) {
    return DIMMER_CURVE[DIMMER_CURVE_POINTS - 1].level;
  }

  for (uint8_t i = 1; i < DIMMER_CURVE_POINTS; i++) {
    if (percent > DIMMER_CURVE[i].percent) {
      continue;
    }
    const DimmerPoint &lo = DIMMER_CURVE[i - 1];
    const DimmerPoint &hi = DIMMER_CURVE[i];
    const uint16_t spanPercent = hi.percent - lo.percent;
    const uint16_t spanLevel = hi.level - lo.level;
    return lo.level + ((uint16_t)(percent - lo.percent) * spanLevel) / spanPercent;
  }
  return 0;
}

// Nano 16 MHz, Timer1 / 8: 0.5 мкс/такт. Фазова затримка та ширина
// імпульсу як в AC_Dimmer. Окремі переривання лишають UART доступним
// протягом 30 мкс між фронтами GATE (один біт панелі триває 52 мкс).
const uint16_t DIMMER_ZERO_DELAY_TICKS = 19850;
const uint8_t DIMMER_TICKS_PER_LEVEL = 77;
const uint8_t DIMMER_GATE_PULSE_TICKS = 60;

void onPumpZeroCross() {
  digitalWrite(DIMMER_GATE_PIN, LOW);
  TIMSK1 = 0;
  TCNT1 = 0;
  const uint8_t level = pumpDimmerLevel;
  if (level != 0) {
    OCR1A = DIMMER_ZERO_DELAY_TICKS - DIMMER_TICKS_PER_LEVEL * level;
    TIFR1 = _BV(OCF1A);
    TIMSK1 = _BV(OCIE1A);
  }
}

ISR(TIMER1_COMPA_vect) {
  digitalWrite(DIMMER_GATE_PIN, HIGH);
  OCR1B = TCNT1 + DIMMER_GATE_PULSE_TICKS;
  TIFR1 = _BV(OCF1B);
  TIMSK1 = _BV(OCIE1B);
}

ISR(TIMER1_COMPB_vect) {
  digitalWrite(DIMMER_GATE_PIN, LOW);
  TIMSK1 = 0;
}

void setupPumpDimmer() {
  digitalWrite(DIMMER_GATE_PIN, LOW);
  pinMode(DIMMER_GATE_PIN, OUTPUT);
  pinMode(DIMMER_ZERO_CROSS_PIN, INPUT);
  TIMSK1 = 0;
  TCCR1A = 0;
  TCCR1B = _BV(CS11);
  attachInterrupt(digitalPinToInterrupt(DIMMER_ZERO_CROSS_PIN), onPumpZeroCross, RISING);
}

void setPumpLevel(uint8_t level) {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    pumpDimmerLevel = level;
    if (level == 0) {
      TIMSK1 = 0;
      digitalWrite(DIMMER_GATE_PIN, LOW);
    }
  }
}

void applyPumpPercent(uint8_t percent) {
  const uint8_t level = powerPercentToDimmerLevel(percent);
  const int16_t delta = (int16_t)level - (int16_t)pumpDimmerLevel;
  if (delta >= DIMMER_HYSTERESIS || delta <= -DIMMER_HYSTERESIS ||
      (level == 0 && delta != 0)) {
    setPumpLevel(level);
  }
}

// Команда помпи (profile / pulse / pot у FLOW). Поза brew/steam flow — enforcePumpAuthority().
void setPumpPercent(uint8_t percent) {
  if (percent > 100) {
    percent = 100;
  }
  if (machineState == BREW_2 && ((pumpCommandPct == 0) != (percent == 0))) {
    // Кожний запуск помпи має власне вікно, незалежно від об’єму порції.
    flowWindowStartMs = millis();
    flowWindowStartPulses = getFlowPulses();
    brewFlowMlPerS = 0.0f;
    brewIntegral = 0.0f;
    brewFeedforwardPct = 0.0f;
  }
  pumpCommandPct = percent;
  applyPumpPercent(percent);
}

// Pump authority (contracts/main-fsm.md): non-zero лише в COLD_FLUSH / BREW_2 /
// STEAM_FLOW / STEAM_COOL (pulse while handle open — FR-028 / T073).
// Descale (contracts/descale-fsm.md / FR-007/008): PHASE1/PHASE2 лише під час
// pulse ON — prep/wait/refill/HOLD і pulse OFF → PUMP_OFF_PCT.
// Усі інші стани → PUMP_OFF_PCT незалежно від pot A0.
bool pumpMayRun() {
  if (machineState == COLD_FLUSH || machineState == BREW_2 ||
      machineState == STEAM_FLOW || machineState == STEAM_COOL) {
    return true;
  }
  if ((machineState == DESCALE_PHASE1 || machineState == DESCALE_PHASE2) &&
      descaleSession.pulsePhase == DESCALE_PULSE_PHASE_ON) {
    return true;
  }
  return false;
}

void enforcePumpAuthority() {
  if (!pumpMayRun() && pumpCommandPct != PUMP_OFF_PCT) {
    setPumpPercent(PUMP_OFF_PCT);
  } else if (!pumpMayRun() && pumpDimmerLevel != 0) {
    setPumpPercent(PUMP_OFF_PCT);
  }
}

// ---------------------------------------------------------------------------
// Descale heater gates (FR-006 / contracts/descale-fsm.md)
// ---------------------------------------------------------------------------
// Active program states are contiguous in MachineState; HOLD is only the entry gesture.
bool descaleProgramActive() {
  return machineState >= DESCALE_PREP && machineState <= DESCALE_REFILL_WATER;
}

// True for any DESCALE_* program/hold state (FR-014 / T010 fault abort scope).
bool isDescaleMachineState() {
  return machineState == DESCALE_HOLD || descaleProgramActive();
}

// DESCALE_HOLD: не викликати force-off — штатний еспресо-ПІ (countdown).
// DESCALE_PHASE1: єдиний стан з уставкою DESCALE_PHASE1_TEMP_C (не espresso/steam).
// PREP / REFILL / WAIT_RINSE / PHASE2 / REFILL_WATER: ТЕН 0 %, без ПІ.
bool descaleHeaterForceOff() {
  return machineState == DESCALE_PREP || machineState == DESCALE_REFILL ||
         machineState == DESCALE_WAIT_RINSE || machineState == DESCALE_PHASE2 ||
         machineState == DESCALE_REFILL_WATER;
}

// true → PHASE1 owns PI; *outSetpointC = DESCALE_PHASE1_TEMP_C.
// false → не PHASE1 (HOLD = espresso path; force-off states → descaleHeaterForceOff).
bool descaleHeaterSetpoint(float *outSetpointC) {
  if (machineState != DESCALE_PHASE1) {
    return false;
  }
  if (outSetpointC != nullptr) {
    *outSetpointC = DESCALE_PHASE1_TEMP_C;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Уставки / ready / fault (data-model.md, contracts/main-fsm.md)
// ---------------------------------------------------------------------------
void refreshActiveTarget();  // used by setTargetMode (defined below)

// До firstEspressoPourDone — ESPRESSO_WARMUP_TARGET_C; після — espressoTargetC
// (data-model TemperatureSetpoint). MUST NOT hardcode warmup literal.
float espressoHoldTargetC() {
  return firstEspressoPourDone ? espressoTargetC : ESPRESSO_WARMUP_TARGET_C;
}

// Параметр — uint8_t, не TargetMode: Arduino IDE генерує прототипи до enum
// у .ino, інакше «TargetMode was not declared in this scope».
void setTargetMode(uint8_t mode) {
  targetMode = static_cast<TargetMode>(mode);
  // refreshActiveTarget gates DESCALE_* (FR-006): PHASE1 → 53 °C; force-off
  // states skip espresso/steam; HOLD / non-descale → espresso or steam as before.
  refreshActiveTarget();
}

void refreshActiveTarget() {
  // FR-006: DESCALE_* never takes espresso/steam setpoint except HOLD countdown.
  float descaleSp = 0.0f;
  if (descaleHeaterSetpoint(&descaleSp)) {
    activeTargetC = descaleSp;
    return;
  }
  if (descaleHeaterForceOff()) {
    return;
  }
  if (targetMode == TARGET_STEAM) {
    activeTargetC = (machineState == STEAM_FLOW) ? STEAM_FLOW_TARGET_C
                                                 : STEAM_READY_TARGET_C;
  } else {
    // TARGET_ESPRESSO: до firstEspressoPourDone — ESPRESSO_WARMUP_TARGET_C, після — pot.
    activeTargetC = espressoHoldTargetC();
  }
}

void resetReadyHold() {
  readyBandLatched = false;
  readyBandSinceMs = 0;
}

// HE0 перевіряє нижню межу, LT0 — верхню. Обидві вимагають READY_HOLD_MS.
bool readyAfterHold(unsigned long now, bool inBand) {
  if (!tempValid || !inBand) {
    resetReadyHold();
    return false;
  }
  if (!readyBandLatched) {
    readyBandLatched = true;
    readyBandSinceMs = now;
  }
  return now - readyBandSinceMs >= READY_HOLD_MS;
}

// Steam HS0: Tt ≥ STEAM_READY_TARGET_C — миттєво, без hold і без верхньої смуги
// (FR-011, SC-005, T080).
bool steamReadyCriterion() {
  if (!tempValid) {
    return false;
  }
  return tempBlockC >= STEAM_READY_TARGET_C;
}

void printOledLine(uint8_t y, const __FlashStringHelper *text) {
  display.setCursor(0, y);
  display.print(text);
}

void showFaultOled() {
  if (!displayOk) {
    return;
  }
  display.clearDisplay();
  display.setTextSize(2);
  printOledLine(8, F("FAULT"));
  display.setTextSize(1);
  display.display();
  lastOledMs = millis();
}

void sendToPanel(const char *code);  // defined with panel UART section
void clearDecalcTimer();               // USB + descale phase-2 success (FR-013)

// Latched FAULT: heater OFF, pump 0, OLED fault. Exit v1 = power cycle only.
// T022 / quickstart S6 / SC fault stop: abort active flush/brew/steam panel
// frames so LEDs are not left dangling (P11→P10, P21→P20, SS1→SS0).
// FR-014 / T010 / contracts/descale-fsm.md: from any DESCALE_* — same latch
// (ТЕН OFF, PUMP_OFF_PCT); MUST NOT send DC0 / clear DecalcTimer (dcLatched /
// accumulatedOnSeconds / EEPROM untouched — never call handleServiceDc0 here).
void enterFault() {
  if (machineState == FAULT) {
    heaterPercent = 0;
    heaterIntegral = 0.0f;
    digitalWrite(HEATER_PIN, LOW);
    heaterGateOn = false;
    setPumpPercent(PUMP_OFF_PCT);
    return;
  }

  const bool programInterrupted = descaleProgramActive();
  // Abort active portion / steam flow / descale program before latching.
  if (machineState == COLD_FLUSH) {
    sendToPanel("P10");
  } else if (machineState == BREW_2) {
    sendToPanel("P20");
  } else if (machineState == STEAM_FLOW) {
    sendToPanel("SS0");
  } else if (isDescaleMachineState()) {
    // Drop hold + session; leave DC1 / DecalcTimer as-is (no DC0).
    descaleHoldGesture = {0UL, false, false};
    descaleSession = {
        DESCALE_SESSION_NONE, 0UL, DESCALE_PULSE_PHASE_ON, 0UL, 0UL, false,
    };
  }

  setPumpPercent(PUMP_OFF_PCT);
  machineState = FAULT;
  heaterPercent = 0;
  heaterIntegral = 0.0f;
  digitalWrite(HEATER_PIN, LOW);
  heaterGateOn = false;
  if (programInterrupted) sendToPanel(dcLatched ? "DC1" : "DCX");
  resetReadyHold();
  showFaultOled();
  Serial.println(F("# FAULT latched — power cycle to clear"));
}

// ---------------------------------------------------------------------------
// Потенціометри
// ---------------------------------------------------------------------------
uint16_t readPotAverage(uint8_t pin) {
  uint16_t sum = 0;
  for (uint8_t i = 0; i < POT_SAMPLES; i++) {
    sum += analogRead(pin);
  }
  return sum / POT_SAMPLES;
}

float filteredPotFraction(uint8_t pin, float previous, bool first) {
  const float fraction = readPotAverage(pin) / 1023.0f;
  return first ? fraction : previous + POT_SMOOTHING * (fraction - previous);
}

void samplePots(bool first) {
  pumpFraction = filteredPotFraction(PUMP_POT_PIN, pumpFraction, first);
  targetFraction = filteredPotFraction(TEMP_POT_PIN, targetFraction, first);
  potPumpPercent = (uint8_t)(PUMP_MIN_PCT + (PUMP_MAX_PCT - PUMP_MIN_PCT) * pumpFraction + 0.5f);
  espressoTargetC = TARGET_MIN_C + (TARGET_MAX_C - TARGET_MIN_C) * targetFraction;
  refreshActiveTarget();
}

// ---------------------------------------------------------------------------
// ТЕН: часове ШІМ
// ---------------------------------------------------------------------------
// heaterPercent — середня потужність за вікно HEATER_WINDOW_MS: спочатку вікна
// нагрів увімкнений на percent·вікно, решта вікна — пауза.
//
// Викликається КОЖЕН loop, а не раз на CONTROL_INTERVAL_MS: інакше момент
// вимкнення квантувався б до CONTROL_INTERVAL_MS, і на сталій потужності 6 %
// реально було б грубіше (квант CONTROL_INTERVAL_MS із HEATER_WINDOW_MS) —
// регулятор не міг би тримати ціль точно.
void updateHeaterGate(unsigned long now) {
  if (heaterPercent == 0) {
    digitalWrite(HEATER_PIN, LOW);
    heaterGateOn = false;
    return;
  }

  if (now - heaterWindowStartMs >= HEATER_WINDOW_MS) {
    heaterWindowStartMs = now;
  }
  const uint16_t onTimeMs =
      (uint16_t)((uint32_t)heaterPercent * HEATER_WINDOW_MS / 100UL);
  const bool on = (now - heaterWindowStartMs) < onTimeMs;

  digitalWrite(HEATER_PIN, on ? HIGH : LOW);
  heaterGateOn = on;
}

// ---------------------------------------------------------------------------
// ТЕН: потік під час еспресо та зворотний зв’язок за металом термоблоку
// ---------------------------------------------------------------------------
void updateBrewFlow() {
  const unsigned long now = millis();
  const unsigned long elapsed = now - flowWindowStartMs;
  if (elapsed < FLOW_RATE_WINDOW_MS) return;

  const uint32_t pulses = getFlowPulses();
  brewFlowMlPerS = flowVolumeMl(pulses - flowWindowStartPulses) * MS_PER_S / elapsed;
  flowWindowStartPulses = pulses;
  flowWindowStartMs = now;
}

// Одна формула anti-windup, окрема пам’ять інтеграла для ПІ та PID проливу.
uint8_t regulatedDuty(float error, float pd, float kiDt, float ff, float &integral,
                      float integralMin, float integralMax, float outputMin, float outputMax) {
  if (fabs(error) >= HEATER_DEADBAND_C) {
    const float candidate = constrain(integral + kiDt * error, integralMin, integralMax);
    const float proposed = ff + pd + candidate;
    if (!((proposed > outputMax && error > 0) || (proposed < outputMin && error < 0))) {
      integral = candidate;
    }
  }
  const float duty = constrain(ff + pd + integral, outputMin, outputMax);
  return (uint8_t)(duty + 0.5f);
}

// FR-013 / T032 / T080: у TARGET_STEAM ПІ тримає activeTargetC =
// STEAM_READY_TARGET_C або STEAM_FLOW_TARGET_C — не pot A1 —
// до виходу з пару (B1/B2 → coolOrReady; idle→LT1 вимкнено — T071). FR-018:
// невалідна Tt або Tt ≥ SAFETY_CUTOFF_C → ТЕН OFF (+ FAULT на cutoff / streak).
void updateHeaterControl(unsigned long now) {
  if (now - lastControlMs < CONTROL_INTERVAL_MS) {
    return;
  }
  const unsigned long dtMs = now - lastControlMs;
  lastControlMs = now;
  brewFeedforwardPct = 0.0f;

  // Перегрів перевіряється на кожному зразку D11 в updateTemperature().
  // espressoOff: pot біля TARGET_MIN_C вимикає ТЕН лише після firstEspressoPourDone.
  // До першого проливу нагрів до ESPRESSO_WARMUP_TARGET_C лишається, навіть якщо pot 85…86 °C.
  const bool espressoOff = firstEspressoPourDone && machineState != DESCALE_PHASE1 &&
                          targetMode == TARGET_ESPRESSO &&
                          espressoTargetC <= TARGET_MIN_C + TARGET_OFF_BAND_C;
  // COLD_FLUSH: forced OFF лише після firstEspressoPourDone (FR-004 / FR-027 / SC-010).
  // Перший пролив пропускає force-off і нижче йде базовим ПІ до ESPRESSO_WARMUP_TARGET_C.
  const bool coldFlushHeaterOff =
      machineState == COLD_FLUSH && firstEspressoPourDone;
  if (!tempValid || espressoOff || machineState == FAULT || coldFlushHeaterOff ||
      machineState == STEAM_COOL || descaleHeaterForceOff()) {
    brewIntegral = 0.0f;
    heaterIntegral = 0.0f;
    heaterPercent = 0;
    return;
  }

  const float error = activeTargetC - tempBlockC;
  const float dt = (float)dtMs / MS_PER_S;
  if (machineState == BREW_2 && pumpCommandPct != PUMP_OFF_PCT && !isnan(inletC)) {
    const float deltaC = max(0.0f, activeTargetC - inletC);
    const float ff = (100.0f * WATER_HEAT_CAPACITY_J_ML_C / HEATER_RATED_W) * brewFlowMlPerS * deltaC;
    brewFeedforwardPct = min(ff, 100.0f);
    const float pd = BREW_KP * error - BREW_KD * blockSlopeCPerS;
    heaterPercent = regulatedDuty(error, pd, BREW_KI * dt, brewFeedforwardPct, brewIntegral,
                                  -BREW_PID_LIMIT_PCT, BREW_PID_LIMIT_PCT,
                                  max(0.0f, brewFeedforwardPct - BREW_PID_LIMIT_PCT),
                                  min(100.0f, brewFeedforwardPct + BREW_PID_LIMIT_PCT));
    return;
  }

  // Без валідного Tin при старті еспресо залишається на базовому ПІ за D11.
  // Перший COLD_FLUSH теж базовий HEATER_KP / HEATER_KI, FF=0 (не heat-up / не flow).
  float kp = HEATER_KP;
  float ki = HEATER_KI;
  float ffPct = 0.0f;
  if ((machineState == ESPRESSO_HEAT || machineState == STEAM_HEAT) &&
      tempBlockC < activeTargetC) {
    kp = HEATER_KP_HEAT;
    ki = HEATER_KI_HEAT;
  } else if (machineState == STEAM_FLOW) {
    kp = HEATER_KP_STEAM;
    ki = HEATER_KI_STEAM;
    ffPct = (float)HEATER_FF_STEAM_PCT;
  }

  heaterPercent = regulatedDuty(error, kp * error, ki * dt, ffPct, heaterIntegral,
                                0.0f, 100.0f, 0.0f, 100.0f);
}

// ---------------------------------------------------------------------------
// Термопара
// ---------------------------------------------------------------------------
void readWaterProbe(unsigned long now) {
  outletC = thermoWater.readCelsius();
  if (capturingInlet && now - startupMs < INLET_CAPTURE_MS &&
      outletC > 0.0f && outletC < 100.0f) {
    inletSampleSum += outletC;
    ++inletSamples;
  }
}

void finishInletCapture(unsigned long now) {
  if (!capturingInlet || now - startupMs < INLET_CAPTURE_MS) return;
  capturingInlet = false;
  if (inletSamples != 0) {
    inletC = inletSampleSum / inletSamples;
    Serial.print(F("# inlet_C="));
    Serial.print(inletC, 2);
    Serial.println(F(" move A2 probe to outlet"));
  } else {
    Serial.println(F("# inlet_C=nan brew PI only"));
  }
}

void updateTemperature(unsigned long now) {
  if (now - lastBlockTempMs < BLOCK_TEMP_INTERVAL_MS) {
    return;
  }
  const float sampleDt = (float)(now - lastBlockTempMs) / MS_PER_S;
  const float previousBlockC = tempBlockC;
  lastBlockTempMs = now;
  readWaterProbe(now);
  tempBlockC = thermoT.readCelsius();

  const bool plausible = tempBlockC > TEMP_VALID_MIN_C && tempBlockC < TEMP_VALID_MAX_C;
  if (tempBlockC >= SAFETY_CUTOFF_C && machineState != FAULT) enterFault();
  if (plausible) {
    if (tempValid) {
      const float slope = (tempBlockC - previousBlockC) / sampleDt;
      blockSlopeCPerS += sampleDt / (BLOCK_SLOPE_FILTER_S + sampleDt) * (slope - blockSlopeCPerS);
    }
    tempInvalidStreak = 0;
    tempValid = true;
    return;
  }

  tempValid = false;
  blockSlopeCPerS = 0.0f;
  heaterPercent = 0;
  heaterIntegral = 0.0f;
  brewIntegral = 0.0f;
  brewFeedforwardPct = 0.0f;
  if (tempInvalidStreak < 255) {
    tempInvalidStreak++;
  }
  if (tempInvalidStreak >= TEMP_INVALID_STREAK_LIMIT && machineState != FAULT) {
    if (tempBlockC == 0.0f) Serial.println(F("# Tt=0: check CS A2/D11"));
    enterFault();
  }
}

// ---------------------------------------------------------------------------
// OLED
// ---------------------------------------------------------------------------
void printTargetTemperature(uint8_t y) {
  printOledLine(y, F("T_tar="));
  display.print((int)(activeTargetC + 0.5f));
}

void printHeaterPercent(uint8_t x, uint8_t percent) {
  display.setCursor(x, 12);
  display.print(F("Heat="));
  display.print(percent);
  display.print(F("%"));
}

void printBlockTemperature() {
  printOledLine(0, F("T_now="));
  if (isnan(tempBlockC)) {
    display.print(F("---"));
  } else {
    display.print(tempBlockC, 1);
    display.print(F("C"));
  }
}

// T084 / FR-033 / SC-016: COLD_FLUSH OLED — countdown only (not brew-metrics).
// N = ceil(remainingMs/1000); EN ASCII for default SSD1306 font.
void showColdFlushOled(unsigned long now) {
  if (!displayOk) {
    return;
  }

  const unsigned long elapsed = now - brewPhaseStartMs;
  const unsigned long remainingMs =
      (elapsed >= COLD_FLUSH_MS) ? 0UL : (COLD_FLUSH_MS - elapsed);
  // Integer ceil for non-negative ms: ceil(x/1000) == (x + 999) / 1000.
  const unsigned int nSec = (unsigned int)((remainingMs + 999UL) / 1000UL);

  display.clearDisplay();
  printOledLine(12, F("Cold flush "));
  display.print(nSec);
  display.print(F(" s"));
  display.display();
}

// FR-008 / FR-034: espresso and brew metrics share three OLED rows.
// (T_tar+Heat combined; P_now / P_tar spaced). Y = 0 / 12 / 24 for even gaps on 128×32.
// Labels from contracts/tunable-constants.md § OLED labels (no raw Tt/S/H/Pp/Ps).
// Pump row uses short aliases (width); routed from updateOled @ BREW_DISPLAY_INTERVAL_MS (T090).
void showEspressoMetricsOled(bool showPumpTarget) {
  if (!displayOk) {
    return;
  }

  display.clearDisplay();

  // Row 1 — T_current (tempBlockC); short T_now fits 128 px with decimals.
  printBlockTemperature();

  // Row 2 — T_target + Heat_power on one line. T_tar prints activeTargetC
  // (FR-008 / FR-034): до firstEspressoPourDone це espressoHoldTargetC() =
  // ESPRESSO_WARMUP_TARGET_C у heat/ready і під час першого BREW_2
  // (PREINFUSE/PAUSE/FLOW), не espressoTargetC; після першого проливу — pot.
  // Поворот A1 до першого проливу T_tar не змінює.
  // Heat at x=72 — same column as P_tar; gap stays wide for 2–3 digit T_tar.
  printTargetTemperature(12);
  printHeaterPercent(72, heaterPercent);

  // Row 3 — Pump_current (pumpCommandPct) + Pump_target (potPumpPercent / A0).
  printOledLine(24, F("P_now="));
  display.print(pumpCommandPct);
  if (showPumpTarget) {
    display.setCursor(72, 24);
    display.print(F("P_tar="));
    display.print(potPumpPercent);
  } else {
    display.print(F("%"));
  }

  display.display();
}

// T085 / T092 / FR-029 / SC-013: steam + STEAM_COOL OLED —
// T_current, Heat_power, Valve open|close (short T_now / Heat / V open|V close).
// У STEAM_COOL Heat_power MUST = 0 (FR-029 Option A).
void showSteamOled() {
  if (!displayOk) {
    return;
  }

  const uint8_t heaterPctShown =
      (machineState == STEAM_COOL) ? 0 : heaterPercent;

  display.clearDisplay();

  // Row 1 — T_current (tempBlockC); short T_now.
  printBlockTemperature();

  // Row 2 — Heat_power (heaterPercent); short Heat; cool always 0.
  printHeaterPercent(0, heaterPctShown);

  // Row 3 — Valve open|close (FR-024 / FR-029); short V open|V close.
  display.setCursor(0, 24);
  if (isSteamHandleOpen()) {
    display.print(F("V open"));
  } else {
    display.print(F("V close"));
  }

  display.display();
}

// Start each OLED row at its original coordinates. Serial uses the same text.
void printDescaleLine(Print &out, uint8_t row, const __FlashStringHelper *text) {
  if (&out == &display) {
    display.setCursor(0, row * 8);
  } else if (row > 0) {
    out.println();
  }
  out.print(text);
}

void printDescalePrompt(Print &out, DescaleUiPrompt id) {
  const __FlashStringHelper *steamButton = F("натисніть кнопку Пар");
  switch (id) {
    case DESCALE_UI_COUNTDOWN:
      printDescaleLine(out, 0, F("Режим декальцинації"));
      printDescaleLine(out, 1, F("через "));
      out.print(lastDescaleCountdownSec);
      out.print(F(" сек"));
      break;
    case DESCALE_UI_HANDLE_CLOSED:
      printDescaleLine(out, 0, F("Відкрийте ручку пари"));
      break;
    case DESCALE_UI_PHASE1_RUN:
    case DESCALE_UI_PHASE2_RUN:
      printDescaleLine(out, 0, F("Виконується"));
      printDescaleLine(out, 1, F("декальцинація:"));
      printDescaleLine(out, 2, id == DESCALE_UI_PHASE1_RUN ? F("фаза очистки") : F("фаза промивання"));
      break;
    case DESCALE_UI_PREP:
      printDescaleLine(out, 0, F("Залийте 1 л очисника,"));
      printDescaleLine(out, 1, F("відкрийте ручку та"));
      printDescaleLine(out, 2, steamButton);
      break;
    case DESCALE_UI_REFILL:
      printDescaleLine(out, 0, F("Долийте очисник і"));
      printDescaleLine(out, 1, steamButton);
      break;
    case DESCALE_UI_WAIT_RINSE:
      printDescaleLine(out, 0, F("Залийте 1 л води та"));
      printDescaleLine(out, 1, steamButton);
      break;
    case DESCALE_UI_REFILL_WATER:
      printDescaleLine(out, 0, F("Долийте воду і"));
      printDescaleLine(out, 1, steamButton);
      break;
  }
}

// T012 / FR-003: whole seconds remaining until DESCALE_HOLD_ENTER_MS (ceil).
unsigned int descaleHoldCountdownSec(unsigned long now) {
  if (!descaleHoldGesture.active) {
    return 0;
  }
  const unsigned long elapsed = now - descaleHoldGesture.pressMs;
  if (elapsed >= DESCALE_HOLD_ENTER_MS) {
    return 0;
  }
  const unsigned long remainingMs = DESCALE_HOLD_ENTER_MS - elapsed;
  return (unsigned int)((remainingMs + 999UL) / 1000UL);
}

// Map DESCALE_* to the prompt for both OLED and USB Serial.
// Returns false if state has no static prompt (e.g. HOLD before countdown).
bool showDescalePromptForState(bool logPrompt) {
  DescaleUiPrompt id;
  switch (machineState) {
    case DESCALE_HOLD:
      if (!descaleHoldGesture.countdownVisible) {
        return false;
      }
      id = DESCALE_UI_COUNTDOWN;
      break;
    case DESCALE_PREP:
      id = DESCALE_UI_PREP;
      break;
    case DESCALE_PHASE1:
      id = DESCALE_UI_PHASE1_RUN;
      break;
    case DESCALE_REFILL:
      id = DESCALE_UI_REFILL;
      break;
    case DESCALE_WAIT_RINSE:
      id = DESCALE_UI_WAIT_RINSE;
      break;
    case DESCALE_PHASE2:
      id = DESCALE_UI_PHASE2_RUN;
      break;
    case DESCALE_REFILL_WATER:
      id = DESCALE_UI_REFILL_WATER;
      break;
    default:
      return false;
  }
  if (descaleHandleClosedPrompt) {
    id = DESCALE_UI_HANDLE_CLOSED;
  }
  if (logPrompt) {
    printDescalePrompt(Serial, id);
    Serial.println();
  }
  if (displayOk) {
    display.clearDisplay();
    printDescalePrompt(display, id);
    display.display();
  }
  return true;
}

void updateOled(unsigned long now) {
  if (capturingInlet && machineState != FAULT) return;
  // T083 / T084 / T090: heat/ready + BREW_2 + COLD_FLUSH @ BREW_DISPLAY_INTERVAL_MS.
  const bool brewDisplay =
      (machineState == ESPRESSO_HEAT || machineState == ESPRESSO_READY ||
       machineState == COLD_FLUSH || machineState == BREW_2);
  const unsigned long interval =
      brewDisplay ? BREW_DISPLAY_INTERVAL_MS : OLED_INTERVAL_MS;
  if (now - lastOledMs < interval) {
    return;
  }
  // Descale transitions, button prompts and new countdown seconds force a refresh.
  const bool logDescalePrompt = lastOledMs == 0;
  lastOledMs = now;

  if (showDescalePromptForState(logDescalePrompt) || !displayOk) {
    return;
  }

  if (machineState == FAULT) {
    showFaultOled();
    return;
  }

  // T090 / FR-034 / SC-017: do not use legacy 006-style idle layout for these.
  if (machineState == ESPRESSO_HEAT || machineState == ESPRESSO_READY ||
      machineState == DESCALE_HOLD) {  // Espresso metrics until the countdown starts.
    showEspressoMetricsOled(true);
    return;
  }

  if (machineState == BREW_2) {
    showEspressoMetricsOled(false);
    return;
  }

  if (machineState == COLD_FLUSH) {
    showColdFlushOled(now);
    return;
  }

  // T085 / FR-029: STEAM_HEAT / STEAM_READY / STEAM_FLOW / STEAM_COOL.
  if (machineState == STEAM_HEAT || machineState == STEAM_READY ||
      machineState == STEAM_FLOW || machineState == STEAM_COOL) {
    showSteamOled();
  }
}

// ---------------------------------------------------------------------------
// Serial
// ---------------------------------------------------------------------------
void printMeasurement(const __FlashStringHelper *label, float value, uint8_t digits) {
  Serial.print(label);
  Serial.print(value, digits);
}

void logSerial(unsigned long now) {
  if (now - lastSerialMs < SERIAL_INTERVAL_MS) {
    return;
  }
  lastSerialMs = now;

  const uint32_t pulses = getFlowPulses();
  Serial.print(F("t_ms="));
  Serial.print(now);
  printMeasurement(F(" T_now="), tempBlockC, 2);
  printMeasurement(F(" C T_tar="), activeTargetC, 1);
  printMeasurement(F(" C water_C="), outletC, 2);
  printMeasurement(F(" inlet_C="), inletC, 2);
  printMeasurement(F(" brew_ml_s="), brewFlowMlPerS, 2);
  printMeasurement(F(" brew_ff_pct="), brewFeedforwardPct, 1);
  Serial.print(isSteamHandleOpen() ? F(" V open") : F(" V close"));
  Serial.print(F(" Heat="));
  Serial.print(heaterPercent);
  Serial.print(F(" flow_ml="));
  Serial.print(flowVolumeMl(descaleSession.phase == DESCALE_SESSION_NONE
                                ? pulses : descaleSession.phasePulses), 2);
  Serial.print(F(" P_now="));
  Serial.print(pumpCommandPct);
  Serial.print(F("% P_tar="));
  Serial.print(potPumpPercent);
  Serial.println('%');
}

// ---------------------------------------------------------------------------
// Panel UART (egress + ingress framing)
// ---------------------------------------------------------------------------
void sendToPanel(const char *code) {
  panel.print(code);
  panel.write('\n');

  Serial.print(F("→ panel "));
  Serial.println(code);
}

// Steam exit (session 4 / FR-014/028 / T072 / T129 / T152): ONLY from classified
// B1 or immediate B2 in HS1/HS0/STEAM_FLOW (steam-hold SS0). B2 steam-exit SLA
// ≤ BUTTON_REACT_MAX_MS (no 600 ms / 2 s wait on main). MUST NOT call from
// D1/L1, handle-close SS0, idle, B3, or Tt drop in STEAM_FLOW. Body: stop
// pulses → espressoHoldTargetC() orient → LT1/STEAM_COOL with heater OFF.
// Steam-exit MUST NOT set firstEspressoPourDone. Pulse/ready loop in
// STEAM_COOL = T073/T152. contracts/main-fsm.md — coolOrReady()
void coolOrReady() {
  // FR-018: FAULT latched until power cycle — never auto-recover via coolOrReady
  if (machineState == FAULT) {
    return;
  }

  // 1. Stop steam pulse pump if active (e.g. exit from STEAM_FLOW).
  setPumpPercent(PUMP_OFF_PCT);
  steamPulsePhase = STEAM_PULSE_PHASE_ON;
  steamPulsePhaseStartMs = millis();

  // 2. Espresso orient: TARGET_ESPRESSO → refreshActiveTarget() →
  // espressoHoldTargetC() (ESPRESSO_WARMUP_TARGET_C until first pour, else pot).
  // Steam ready/flow hold ends. MUST NOT set firstEspressoPourDone (FR-014).
  setTargetMode(TARGET_ESPRESSO);

  // 3. Heater OFF + LT1 / STEAM_COOL (FR-028). Contract MAY short-cut to LT0
  // if espresso ready criterion already holds; primary UX path is always LT1.
  heaterPercent = 0;
  heaterIntegral = 0.0f;
  digitalWrite(HEATER_PIN, LOW);
  heaterGateOn = false;

  if (machineState != STEAM_COOL) {
    sendToPanel("LT1");
  }
  machineState = STEAM_COOL;
  resetReadyHold();
}

// FR-004 / T066 / T068 / T148: B1 @ ESPRESSO_READY → P11, COLD_FLUSH, counter reset,
// pump COLD_FLUSH_PCT. Перший пролив (firstEspressoPourDone == false): ТЕН НЕ
// примусово OFF — тримає ESPRESSO_WARMUP_TARGET_C базовим ПІ. Після першого
// проливу — ТЕН forced OFF (без ПІ-підтримки уставки).
// MUST NOT start from BREW_2 / STEAM_HEAT / STEAM_READY (HS0/SS0) / STEAM_FLOW /
// STEAM_COOL — those block flush (FR-004/FR-022); HS0/SS0 B1 = steam-exit (T070).
void startColdFlush() {
  // T068: sole entry is ESPRESSO_READY; refuse any other machine state.
  if (machineState != ESPRESSO_READY) {
    return;
  }
  sendToPanel("P11");
  machineState = COLD_FLUSH;
  resetFlowPulses();
  brewPhaseStartMs = millis();  // stamp flush start (timeout → COLD_FLUSH_MS)
  setPumpPercent(COLD_FLUSH_PCT);
  // Пізніші flush: одразу гасимо ТЕН до наступного updateHeaterControl.
  // Перший пролив: лишаємо поточний вихід ПІ / інтеграл (hold ESPRESSO_WARMUP_TARGET_C).
  if (firstEspressoPourDone) {
    heaterPercent = 0;
    heaterIntegral = 0.0f;
    digitalWrite(HEATER_PIN, LOW);
    heaterGateOn = false;
  }
}

// FR-005 / SC-003 / T067 / T149: timeout or repeat classified B1 @ COLD_FLUSH
// → PUMP_OFF_PCT, P10, ESPRESSO_READY (бюджет реакції ≤ ESPRESSO_BUTTON_REACT_MAX_MS).
// Якщо цей flush був першим проливом — firstEspressoPourDone = true і
// refreshActiveTarget(), щоб ціль стала pot (FR-005). Прапорець MUST NOT
// ставитись на ігнорований READY B1, коли B1_COLD_FLUSH_ENABLED=false.
void stopColdFlush() {
  const bool wasFirstPour = !firstEspressoPourDone;
  setPumpPercent(PUMP_OFF_PCT);
  sendToPanel("P10");
  machineState = ESPRESSO_READY;
  if (wasFirstPour) {
    firstEspressoPourDone = true;
    refreshActiveTarget();
  }
}

// FR-006 / FR-007 / T023 / T150: B2 @ ESPRESSO_READY → P21, BREW_2, counter reset,
// PREINFUSE. Перший пролив тримає warmup через espressoHoldTargetC() /
// refreshActiveTarget() (TARGET_ESPRESSO). MUST NOT ставити firstEspressoPourDone
// на старті — прапорець лише після P20 (T151). MUST NOT перемикати ціль на pot
// і MUST NOT додавати cool-wait. Під час PREINFUSE/PAUSE/FLOW першого проливу
// activeTargetC = ESPRESSO_WARMUP_TARGET_C; стендовий ПІ 015 не чіпати.
void startBrew2() {
  sendToPanel("P21");
  machineState = BREW_2;
  resetFlowPulses();
  brewPhase = BREW_PHASE_PREINFUSE;
  brewPhaseStartMs = millis();
  setPumpPercent(PREINFUSION_PCT);
  // T150: firstEspressoPourDone лишається як є (false до кінця першого проливу).
  // TARGET_ESPRESSO → refreshActiveTarget() → espressoHoldTargetC().
  setTargetMode(TARGET_ESPRESSO);
}

// FR-007 / SC-003 / T024 / T128 / T151: repeat B2 @ BREW_2 → pump off, P20,
// ESPRESSO_READY (цільовий бюджет реакції: BUTTON_REACT_MAX_MS).
// Якщо цей BREW_2 був першим проливом — firstEspressoPourDone = true і
// refreshActiveTarget(), щоб T_tar стала pot після P20 (FR-007 / SC-025).
// Наступний B2 з ESPRESSO_READY MUST стартувати одразу, навіть якщо Tt ще
// ≈ ESPRESSO_WARMUP_TARGET_C; MUST NOT додавати cool-wait стан або таймер.
// OLED BREW_2 T_tar під час першого проливу лишається warmup (FR-008), бо
// прапорець ставиться лише тут, не в startBrew2().
void stopBrew2() {
  const bool wasFirstPour = !firstEspressoPourDone;
  setPumpPercent(PUMP_OFF_PCT);
  sendToPanel("P20");
  machineState = ESPRESSO_READY;
  if (wasFirstPour) {
    firstEspressoPourDone = true;
    refreshActiveTarget();
  }
}

// FR-009 / FR-025 / T044 / T050: enter / return to steam (ESPRESSO_READY or STEAM_COOL via B3).
// contracts/main-fsm.md — enterSteam()
void enterSteam() {
  // FR-018: FAULT latched until power cycle — never enter steam from fault.
  // T016: no dcLatched/DC1 gate — short «пар» and cool-interrupt steam alike.
  if (machineState == FAULT) {
    return;
  }

  setTargetMode(TARGET_STEAM);  // activeTargetC = STEAM_READY_TARGET_C (120)

  // FR-009 / FR-011 / SC-007 / T080: Tt ≥ STEAM_READY_TARGET_C → HS0 immediately
  // (no band/hold); if handle already open → SS1 / STEAM_FLOW @ 132.
  if (steamReadyCriterion()) {
    sendToPanel("HS0");
    machineState = STEAM_READY;
    if (isSteamHandleOpen()) {
      sendToPanel("SS1");
      machineState = STEAM_FLOW;
      activeTargetC = STEAM_FLOW_TARGET_C;
      steamPulsePhase = STEAM_PULSE_PHASE_ON;
      steamPulsePhaseStartMs = millis();
      setPumpPercent(STEAM_PULSE_PCT);
    }
    return;
  }

  sendToPanel("HS1");
  machineState = STEAM_HEAT;
}

// FR-006 / SC-002 / T018: BREW_2 espresso profile — PREINFUSE → PAUSE → FLOW.
// During PREINFUSE/PAUSE ignore pot A0; FLOW tracks live potPumpPercent.
// loop() samples now after processing button frames. Unsigned subtraction
// also measures the phase correctly across millis() rollover.
void updateBrewPhases(unsigned long now) {
  switch (brewPhase) {
    case BREW_PHASE_PREINFUSE:
      // Hold fixed PREINFUSION_PCT (pot ignored).
      setPumpPercent(PREINFUSION_PCT);
      if (now - brewPhaseStartMs >= PREINFUSION_MS) {
        brewPhase = BREW_PHASE_PAUSE;
        brewPhaseStartMs = now;
        setPumpPercent(PUMP_OFF_PCT);
      }
      break;

    case BREW_PHASE_PAUSE:
      // Hold pump off for PREINFUSION_PAUSE_MS (pot ignored).
      setPumpPercent(PUMP_OFF_PCT);
      if (now - brewPhaseStartMs >= PREINFUSION_PAUSE_MS) {
        brewPhase = BREW_PHASE_FLOW;
        brewPhaseStartMs = now;
        setPumpPercent(potPumpPercent);
      }
      break;

    case BREW_PHASE_FLOW:
      // Live pot A0 until stop button (T019/T024).
      setPumpPercent(potPumpPercent);
      break;
  }
}

// ---------------------------------------------------------------------------
// FSM dispatch stubs (contracts/main-fsm.md button matrix + loop tick)
// ---------------------------------------------------------------------------
// T011 / FR-001, FR-002, FR-018: arm hold from espresso ready/heat.
// Does NOT enterSteam(); short-press steam path is R3 in T012.
void armDescaleHold() {
  // Capture resume target before leaving READY/HEAT (cancel path, T012).
  descaleHoldResumeState = machineState;
  descaleHoldGesture.pressMs = millis();
  descaleHoldGesture.active = true;
  descaleHoldGesture.countdownVisible = false;
  lastDescaleCountdownSec = 0xFFFF;
  machineState = DESCALE_HOLD;
}

// T012: clear hold gesture + OLED countdown bookkeeping.
void clearDescaleHoldGesture() {
  descaleHoldGesture = {0UL, false, false};
  lastDescaleCountdownSec = 0xFFFF;
}

// T013 / FR-001, FR-004, FR-004a: HOLD elapsed ≥ ENTER → DESCALE_PREP.
// Independent of dcLatched/DC1. Clears hold gesture so R3 after entry
// MUST NOT cancel; sticky hold must not start pump (new B3 → T014).
void enterDescalePrep() {
  clearDescaleHoldGesture();
  descaleHandleClosedPrompt = false;
  descaleSession = {
      DESCALE_SESSION_NONE, 0UL, DESCALE_PULSE_PHASE_ON, 0UL, 0UL, false,
  };
  setPumpPercent(PUMP_OFF_PCT);
  // Reset steam indicators before showing the active program.
  sendToPanel("SS0");
  sendToPanel("HS0");
  sendToPanel("LT0");
  // Heater force-off via descaleHeaterForceOff() once state is PREP (FR-004).
  machineState = DESCALE_PREP;
  sendToPanel("DC2");
  lastOledMs = 0;  // force OLED PREP «Залийте 1 л очисника…»
}

// T015 / FR-006, FR-006a: PREP (or later refill resume) → DESCALE_PHASE1.
// OLED PHASE1_RUN; PI @ DESCALE_PHASE1_TEMP_C; pulse ON immediately (no temp-gate).
// Pulse ON/OFF slices advanced in updateMachineState (T017); refill resume → T021.
// T018 / FR-009: fresh entry zeros phasePulses; resume from refill keeps them;
// ISR counter reset so only new pulses accumulate on top of kept total.
void enterDescalePhase1() {
  clearDescaleHoldGesture();
  descaleHandleClosedPrompt = false;

  const bool resume = (descaleSession.phase == DESCALE_SESSION_PHASE1);
  const uint32_t keptPulses = resume ? descaleSession.phasePulses : 0UL;
  const unsigned long now = millis();

  descaleSession.phase = DESCALE_SESSION_PHASE1;
  descaleSession.phasePulses = keptPulses;
  descaleSession.pulsePhase = DESCALE_PULSE_PHASE_ON;
  descaleSession.pulsePhaseStartedMs = now;
  descaleSession.lastFlowPulseMs = now;
  descaleSession.noFlowArmed = true;
  resetFlowPulses();

  machineState = DESCALE_PHASE1;
  // FR-006: heater setpoint 53 °C via descaleHeaterSetpoint / refreshActiveTarget.
  refreshActiveTarget();
  // FR-006a: start pulse path immediately — pumpMayRun true while pulse ON.
  setPumpPercent(DESCALE_PUMP_PCT);
  lastOledMs = 0;  // force OLED PHASE1_RUN «Виконується декальцинація: фаза очистки»
}

// T019 / FR-010: no-flow during pulse ON + volume < target → DESCALE_REFILL.
// Keep phasePulses / session phase (resume → T021); keep DC1 (no DC0/clear).
// Pump 0; heater 0 % via descaleHeaterForceOff once state is REFILL.
// FR-014a: no auto-timeout abort while waiting for refill B3.
void enterDescaleRefill() {
  descaleHandleClosedPrompt = false;
  descaleSession.noFlowArmed = false;
  setPumpPercent(PUMP_OFF_PCT);
  machineState = DESCALE_REFILL;
  lastOledMs = 0;  // OLED REFILL «Долийте очисник і натисніть кнопку "Пар"»
}

// T020 / FR-011, FR-014: phase-1 volume ≥ DESCALE_PHASE_VOLUME_ML (or no-flow
// ON with volume already ≥ target) → DESCALE_WAIT_RINSE. Pump 0; heater 0 %
// via descaleHeaterForceOff. MUST NOT send DC0 / clear DecalcTimer (DC1 stays).
void enterDescaleWaitRinse() {
  descaleHandleClosedPrompt = false;
  descaleSession.noFlowArmed = false;
  setPumpPercent(PUMP_OFF_PCT);
  machineState = DESCALE_WAIT_RINSE;
  lastOledMs = 0;  // OLED WAIT_RINSE «Залийте 1 л води та натисніть кнопку "Пар"»
}

// T022 / FR-005, FR-014a: WAIT_RINSE → DESCALE_PHASE2 (fresh phase zeros
// phasePulses). Resume from REFILL_WATER keeps pulses (T025). Heater stays
// force-off. Pulse ON/OFF slices advanced in updateMachineState (T023).
// Volume / no-flow → T024 (REFILL_WATER or success stub).
void enterDescalePhase2() {
  descaleHandleClosedPrompt = false;

  const bool resume = (descaleSession.phase == DESCALE_SESSION_PHASE2);
  const uint32_t keptPulses = resume ? descaleSession.phasePulses : 0UL;
  const unsigned long now = millis();

  descaleSession.phase = DESCALE_SESSION_PHASE2;
  descaleSession.phasePulses = keptPulses;
  descaleSession.pulsePhase = DESCALE_PULSE_PHASE_ON;
  descaleSession.pulsePhaseStartedMs = now;
  descaleSession.lastFlowPulseMs = now;
  descaleSession.noFlowArmed = true;
  resetFlowPulses();

  machineState = DESCALE_PHASE2;
  // FR-006: heater force-off via descaleHeaterForceOff (PHASE2).
  // T023: entry arms pulse ON; ON/OFF slices in updateMachineState.
  setPumpPercent(DESCALE_PUMP_PCT);
  lastOledMs = 0;  // force OLED PHASE2_RUN «Виконується декальцинація: фаза промивання»
}

// T024 / FR-012: no-flow during phase-2 ON + volume < target → DESCALE_REFILL_WATER.
// Keep phasePulses / session phase (resume → T025); keep DC1 (MUST NOT DC0).
// Pump 0; heater 0 % via descaleHeaterForceOff once state is REFILL_WATER.
// FR-014a: no auto-timeout abort while waiting for refill-water B3.
void enterDescaleRefillWater() {
  descaleHandleClosedPrompt = false;
  descaleSession.noFlowArmed = false;
  setPumpPercent(PUMP_OFF_PCT);
  machineState = DESCALE_REFILL_WATER;
  lastOledMs = 0;  // OLED REFILL_WATER «Долийте воду і натисніть кнопку "Пар"»
}

// T024 / T026 / FR-012a, FR-013, SC-005: phase-2 volume ≥ DESCALE_PHASE_VOLUME_ML
// (or no-flow ON with volume already ≥ target) → success. Pump 0; shared clear
// via clearDecalcTimer() after the panel success frame (dcLatched=false
// + accumulatedOnSeconds=0 + EEPROM) synchronously so latency ≪
// DESCALE_DC0_MAX_LATENCY_MS; then coolOrReady() → espresso heat-or-ready
// (TARGET_ESPRESSO / STEAM_COOL→ready — not steam target).
void completeDescalePhase2Success() {
  descaleHandleClosedPrompt = false;
  descaleSession.noFlowArmed = false;
  setPumpPercent(PUMP_OFF_PCT);
  descaleSession = {
      DESCALE_SESSION_NONE, 0UL, DESCALE_PULSE_PHASE_ON, 0UL, 0UL, false,
  };
  // FR-013 / SC-005: same DecalcTimer clear as USB path (sync ≪ DESCALE_DC0_MAX_LATENCY_MS).
  sendToPanel("DC0");
  clearDecalcTimer();
  coolOrReady();
}

// T012 / FR-003: R3 with prompt ≤ elapsed < enter — cancel countdown, no steam.
void cancelDescaleHoldToEspresso() {
  clearDescaleHoldGesture();
  setPumpPercent(PUMP_OFF_PCT);
  setTargetMode(TARGET_ESPRESSO);
  machineState = descaleHoldResumeState;
  if (machineState != ESPRESSO_READY && machineState != ESPRESSO_HEAT) {
    machineState = ESPRESSO_HEAT;
  }
  lastOledMs = 0;
}

// Central button entry: framing delivers B1/B2/B3 as '1'/'2'/'3'.
// R3 (steam release) → onPanelSteamRelease(); B3 from READY/HEAT arms
// DESCALE_HOLD (T011); short steam via R3 is T012 (panel-hold-uart.md).
void onPanelButton(char code) {
  // FR-018 / T011: FAULT — ignore all buttons (no hold, no steam)
  if (machineState == FAULT) {
    return;
  }

  // 001 matrix: ESPRESSO_HEAT ignores B1/B2; B3 may arm DESCALE_HOLD (T011)
  if (machineState == ESPRESSO_HEAT && code != '3') {
    return;
  }

  switch (machineState) {
    case ESPRESSO_READY:
      // T149: B1_COLD_FLUSH_ENABLED=false → READY B1 ignore; firstEspressoPourDone
      // MUST NOT be set without a real COLD_FLUSH that reached P10.
      if (code == '1' && B1_COLD_FLUSH_ENABLED) {
        startColdFlush();
      } else if (code == '2') {
        startBrew2();
      } else if (code == '3') {
        // T011: B3 → DESCALE_HOLD + pressMs; not enterSteam() (R3 → T012)
        armDescaleHold();
      }
      break;

    case ESPRESSO_HEAT:
      // T011 / descale-fsm: B3 → DESCALE_HOLD (same as READY)
      if (code == '3') {
        armDescaleHold();
      }
      break;

    case COLD_FLUSH:
      // FR-005 / T067: repeat B1 → early stop; B2/B3 ignored (no side effects)
      // T011: brew — ignore B3 for DESCALE_HOLD
      if (code == '1') {
        stopColdFlush();
      }
      // code == '2' / '3': ignore
      break;

    case BREW_2:
      // FR-007 / T024 / T068: only B2 stops; B1 MUST NOT start cold flush (FR-004);
      // B1/B3 — no pump/mode/indication side effects
      // T011: brew — ignore B3 for DESCALE_HOLD
      if (code == '2') {
        stopBrew2();
      }
      break;

    case STEAM_HEAT:
      // FR-010/014/021/022 / T070 / T129: classified B1 or immediate B2 →
      // coolOrReady() (ONLY steam exit to LT1). B2 SLA ≤ BUTTON_REACT_MAX_MS.
      // B3 ignore (supersedes T028 B3-cancel). B1 MUST NOT start cold flush (FR-004).
      // T011: steam — ignore B3 for DESCALE_HOLD. D1/L1 never reach here.
      if (code == '1' || code == '2') {
        coolOrReady();
      }
      // code == '3': ignore
      break;

    case STEAM_READY:
      // FR-010/014/021/022 / T070 / T129: classified B1 or immediate B2 →
      // coolOrReady(); B2 SLA ≤ BUTTON_REACT_MAX_MS. B3 ignore (NOT cancel, NOT SS1).
      // Supersedes T029 B3-cancel. B1 @ HS0/SS0 is steam-exit, not flush (FR-004).
      // T011: steam — ignore B3 for DESCALE_HOLD. D1/L1 never reach here.
      if (code == '1' || code == '2') {
        coolOrReady();
      }
      // code == '3': ignore
      break;

    case STEAM_FLOW:
      // FR-010/014/021/022 / T070 / T129: classified B1 or immediate B2 →
      // coolOrReady(); B2 SLA ≤ BUTTON_REACT_MAX_MS. B3 ignore.
      // B1/B2 MUST NOT start cold flush (FR-004); supersedes T031/T050 B1-ignore here.
      // T011: steam — ignore B3 for DESCALE_HOLD. D1/L1 never reach here.
      if (code == '1' || code == '2') {
        coolOrReady();
      }
      // code == '3': ignore
      break;

    case STEAM_COOL:
      // FR-025 / SC-009 / T050: B3 → enterSteam() (interrupt cool; HS0 if hot else HS1)
      // T068 / FR-004/FR-022: B1/B2 block flush/brew during LT1…LT0
      // T011: steam — do not arm DESCALE_HOLD
      if (code == '3') {
        enterSteam();
      }
      break;

    case DESCALE_HOLD:
      // T029 / descale-fsm button matrix: B1/B2 ignore; B3 already held —
      // ignore (R3 → onPanelSteamRelease: short steam / cancel / race PREP).
      break;

    case DESCALE_PREP:
      // T014 / T029 / FR-004a, FR-005, FR-015: new B3 front + open handle →
      // PHASE1; closed handle + B3 → stay + OLED HANDLE_CLOSED; ignore B1/B2
      // (no cold flush / espresso). Sticky hold that entered PREP does not
      // re-fire B3 (UART edge) → no pump. R3 ignored via inactive gesture.
      if (code == '3') {
        if (isSteamHandleOpen()) {
          enterDescalePhase1();
        } else {
          descaleHandleClosedPrompt = true;
          lastOledMs = 0;
        }
      }
      // code == '1' / '2': ignore (no cold flush / brew)
      break;

    case DESCALE_REFILL:
      // T021 / T029 / FR-005, FR-014a, FR-015: new B3 + open handle → resume
      // PHASE1 (keeps phasePulses + 53 °C); closed → HANDLE_CLOSED; ignore
      // B1/B2 (no cold flush / espresso). R3 ignored (no active hold).
      // No auto-timeout abort while waiting (FR-014a).
      if (code == '3') {
        if (isSteamHandleOpen()) {
          enterDescalePhase1();
        } else {
          descaleHandleClosedPrompt = true;
          lastOledMs = 0;
        }
      }
      // code == '1' / '2': ignore
      break;

    case DESCALE_WAIT_RINSE:
      // T022 / T029 / FR-005, FR-014a, FR-015: new B3 + open handle → PHASE2
      // (zeros phasePulses); closed → HANDLE_CLOSED; ignore B1/B2 (no cold
      // flush / espresso). R3 ignored (no active hold). No auto-timeout.
      if (code == '3') {
        if (isSteamHandleOpen()) {
          enterDescalePhase2();
        } else {
          descaleHandleClosedPrompt = true;
          lastOledMs = 0;
        }
      }
      // code == '1' / '2': ignore
      break;

    case DESCALE_REFILL_WATER:
      // T025 / T029 / FR-012, FR-014a, FR-015: new B3 + open handle → resume
      // PHASE2 (keeps phasePulses; heater 0 %); closed → HANDLE_CLOSED;
      // ignore B1/B2 (no cold flush / espresso). R3 ignored (no active hold).
      // No auto-timeout abort while waiting (FR-014a).
      if (code == '3') {
        if (isSteamHandleOpen()) {
          enterDescalePhase2();
        } else {
          descaleHandleClosedPrompt = true;
          lastOledMs = 0;
        }
      }
      // code == '1' / '2': ignore
      break;

    case DESCALE_PHASE1:
    case DESCALE_PHASE2:
      // T028 / T029 / US4 / descale-fsm: B1/B2/B3 ignored (no flush/brew/
      // cancel). Mid-phase handle close is hydraulic-only — never gated here.
      // R3 no-op (gesture inactive). Pulses continue until volume/no-flow/FAULT.
      break;

    case FAULT:
      // unreachable: early return above
      break;
  }
}

// panel-hold-uart.md / descale-fsm.md / T012 + T013:
// R3 without active hold-gesture = no-op (incl. after PREP entry — FR-004a).
// elapsed < prompt → short steam (enterSteam / 001 matrix);
// prompt ≤ elapsed < enter → cancel countdown, restore READY/HEAT, no steam;
// elapsed ≥ enter → enterDescalePrep (race if tick not yet run); never cancel.
void onPanelSteamRelease() {
  if (!descaleHoldGesture.active) {
    return;
  }
  if (machineState != DESCALE_HOLD) {
    // Gesture stale outside HOLD (e.g. already PREP) — drop arm, do not steam
    // or cancel program (FR-004a).
    clearDescaleHoldGesture();
    return;
  }

  const unsigned long now = millis();
  const unsigned long elapsed = now - descaleHoldGesture.pressMs;

  if (elapsed < DESCALE_HOLD_PROMPT_MS) {
    // T016 / SC-001 / FR-001 edge: short «пар» (no hold ≥ prompt) → existing
    // enterSteam() / 001 matrix. Independent of dcLatched / active DC1 —
    // reminder must never gate steam (same with or without DC1).
    clearDescaleHoldGesture();
    lastOledMs = 0;
    enterSteam();
    return;
  }

  if (elapsed < DESCALE_HOLD_ENTER_MS) {
    cancelDescaleHoldToEspresso();
    return;
  }

  // elapsed ≥ ENTER: commit PREP if tick lagged; R3 MUST NOT cancel (FR-004a).
  enterDescalePrep();
}

// Per-state tick from loop().
// PI → activeTargetC у loop (espresso pot | 120/128 steam); cutoff → FAULT (T032).
void updateMachineState(unsigned long now) {
  switch (machineState) {
    case ESPRESSO_HEAT:
      // FR-019: heat idle — помпа завжди PUMP_OFF_PCT, pot A0 ігнорується
      setPumpPercent(PUMP_OFF_PCT);
      // FR-002 / SC-001: Tt ≥ espressoHoldTargetC() − READY_BAND_C for
      // READY_HOLD_MS → HE0. До першого проливу ціль = warmup, не pot A1;
      // досягнення уставки pot само по собі HE0 не дає. Нижня межа одностороння;
      // верхньої немає; overshoot над ціллю валідний.
      if (readyAfterHold(now, tempBlockC >= espressoHoldTargetC() - READY_BAND_C)) {
        sendToPanel("HE0");
        machineState = ESPRESSO_READY;
        resetReadyHold();
      }
      break;
    case ESPRESSO_READY:
      // FR-019: ready idle — помпа завжди PUMP_OFF_PCT, pot A0 ігнорується
      setPumpPercent(PUMP_OFF_PCT);
      break;
    case COLD_FLUSH:
      // FR-004 / SC-002 / T066 / T148: COLD_FLUSH_PCT for COLD_FLUSH_MS.
      // TARGET_ESPRESSO → activeTargetC = espressoHoldTargetC() (ESPRESSO_WARMUP_TARGET_C до
      // першого проливу). ТЕН: перший пролив — base PI у updateHeaterControl;
      // після firstEspressoPourDone — forced OFF. Timeout → stopColdFlush()
      // (P10 / ESPRESSO_READY; early B1 = T067). Прапорець firstEspressoPourDone
      // ставить stopColdFlush() (T149), не цей tick.
      setTargetMode(TARGET_ESPRESSO);
      setPumpPercent(COLD_FLUSH_PCT);
      if (now - brewPhaseStartMs >= COLD_FLUSH_MS) {
        stopColdFlush();
      }
      break;
    case BREW_2:
      // FR-006 / FR-007 / T023 / T150: PREINFUSE → PAUSE → FLOW @ pot.
      // TARGET_ESPRESSO → activeTargetC = espressoHoldTargetC() (warmup до
      // firstEspressoPourDone, далі pot). Старт проливу прапорець не ставить.
      // ПІ 015: brew PID+FF коли помпа > 0 і Tin валідний (PREINFUSE/FLOW);
      // PAUSE (помпа 0) — базовий HEATER_KP / HEATER_KI. Warmup профіль не змінює.
      setTargetMode(TARGET_ESPRESSO);
      updateBrewPhases(now);
      break;
    case STEAM_HEAT:
      // FR-019: heat idle — помпа PUMP_OFF_PCT
      // FR-013 / T032 / T080: PI → STEAM_READY_TARGET_C (120) до HS0 / cancel
      setPumpPercent(PUMP_OFF_PCT);
      setTargetMode(TARGET_STEAM);  // activeTargetC = STEAM_READY_TARGET_C
      // FR-011 / SC-005 / T043 / T080: Tt ≥ STEAM_READY_TARGET_C → HS0 одразу
      // (без READY_HOLD_MS, без верхньої смуги)
      // FR-026 / T045: якщо ручка вже відкрита — одразу resume SS1 / STEAM_FLOW @ 132
      if (steamReadyCriterion()) {
        sendToPanel("HS0");
        machineState = STEAM_READY;
        if (isSteamHandleOpen()) {
          sendToPanel("SS1");
          machineState = STEAM_FLOW;
          activeTargetC = STEAM_FLOW_TARGET_C;
          steamPulsePhase = STEAM_PULSE_PHASE_ON;
          steamPulsePhaseStartMs = now;
          setPumpPercent(STEAM_PULSE_PCT);
        }
      }
      break;
    case STEAM_READY:
      // FR-019: steam-ready idle — помпа PUMP_OFF_PCT
      // FR-013 / T032 / T046 / T080: PI на STEAM_READY_TARGET_C (120) до B1/B2 exit
      setPumpPercent(PUMP_OFF_PCT);
      setTargetMode(TARGET_STEAM);  // activeTargetC = STEAM_READY_TARGET_C
      // FR-026 / T057 / T080: auto-HS1 ONLY when handle closed AND
      // Tt < STEAM_READY_TARGET_C. Open handle → SS1 / STEAM_FLOW @ 132.
      // STEAM_FLOW has no auto-HS1 on temp drop (T056).
      if (!isSteamHandleOpen() && !steamReadyCriterion()) {
        sendToPanel("HS1");
        machineState = STEAM_HEAT;
        break;
      }
      // FR-012 / SC-006 / T029 / T080: handle open → SS1 / STEAM_FLOW @ 132
      if (isSteamHandleOpen()) {
        sendToPanel("SS1");
        machineState = STEAM_FLOW;
        activeTargetC = STEAM_FLOW_TARGET_C;
        // FR-012 / T030: start pulse ON immediately
        steamPulsePhase = STEAM_PULSE_PHASE_ON;
        steamPulsePhaseStartMs = now;
        setPumpPercent(STEAM_PULSE_PCT);
        break;
      }
      // FR-014 / SC-007 / T071: NO idle auto-exit → LT1 (T049 path removed).
      // STEAM_IDLE_EXIT_MS=0 (T064); вихід з пару лише B1/B2 → coolOrReady() (T070).
      break;
    case STEAM_FLOW:
      // T081 / FR-013 / FR-026 / SC-006: while handle open keep PI @
      // STEAM_FLOW_TARGET_C (132). Tt drop below 132 (or even < 120) MUST
      // stay in STEAM_FLOW — continuous pulses, steam-flow PI toward 132.
      // MUST NOT send HS1/SS0 or pause pump solely due to temp drop
      // (T048 removed by T056; dual-target confirm after T080).
      // No auto-HS1 here (that path is STEAM_READY + handle closed only — T057).
      setTargetMode(TARGET_STEAM);  // → STEAM_FLOW_TARGET_C while state==STEAM_FLOW
      // FR-015 / SC-006 / T047 / T080: handle close → SS0, pump 0,
      // restore STEAM_READY_TARGET_C (120) → STEAM_READY
      // (MUST NOT coolOrReady; no idle→LT1 — T071)
      if (!isSteamHandleOpen()) {
        setPumpPercent(PUMP_OFF_PCT);
        sendToPanel("SS0");
        machineState = STEAM_READY;
        setTargetMode(TARGET_STEAM);  // → STEAM_READY_TARGET_C after leave FLOW
        break;
      }
      // Intentionally no Tt / steamReadyCriterion branch — temp drop ≠ exit.
      // FR-012 / SC-006: STEAM_PULSE_ON_MS @ STEAM_PULSE_PCT / STEAM_PULSE_OFF_MS @ 0
      if (steamPulsePhase == STEAM_PULSE_PHASE_ON) {
        setPumpPercent(STEAM_PULSE_PCT);
        if ((now - steamPulsePhaseStartMs) >= STEAM_PULSE_ON_MS) {
          steamPulsePhase = STEAM_PULSE_PHASE_OFF;
          steamPulsePhaseStartMs = now;
          setPumpPercent(PUMP_OFF_PCT);
        }
      } else {
        setPumpPercent(PUMP_OFF_PCT);
        if ((now - steamPulsePhaseStartMs) >= STEAM_PULSE_OFF_MS) {
          steamPulsePhase = STEAM_PULSE_PHASE_ON;
          steamPulsePhaseStartMs = now;
          setPumpPercent(STEAM_PULSE_PCT);
        }
      }
      break;
    case STEAM_COOL:
      // FR-028 / SC-011 / T073 / T152: ТЕН FORCED OFF; orient =
      // espressoHoldTargetC() (warmup until first pour, else pot);
      // handle open → STEAM_PULSE_* @ STEAM_PULSE_PCT; closed → pump 0;
      // ready → pump 0 even if handle open → LT0 → ESPRESSO_READY.
      // Steam-exit MUST NOT set firstEspressoPourDone.
      // B3→enterSteam / B1·B2 block — onPanelButton (T050/T068).
      setTargetMode(TARGET_ESPRESSO);  // → espressoHoldTargetC()
      heaterPercent = 0;
      heaterIntegral = 0.0f;
      digitalWrite(HEATER_PIN, LOW);
      heaterGateOn = false;

      // Ready first: stop pulse even if handle still open (FR-028, SC-011).
      // LT0: Tt ≤ espressoHoldTargetC() + READY_BAND_C for READY_HOLD_MS
      // (upper band only — not HE0 one-sided lower). До першого проливу
      // орієнтир = ESPRESSO_WARMUP_TARGET_C, не сирий espressoTargetC.
      if (readyAfterHold(now, tempBlockC <= espressoHoldTargetC() + READY_BAND_C)) {
        setPumpPercent(PUMP_OFF_PCT);
        sendToPanel("LT0");
        machineState = ESPRESSO_READY;
        // Після LT0 знову тримати hold-ціль: ESPRESSO_WARMUP_TARGET_C, якщо перший пролив
        // ще не було; інакше pot (FR-028 / SC-025).
        refreshActiveTarget();
        resetReadyHold();
        break;
      }

      if (isSteamHandleOpen()) {
        // Same STEAM_PULSE_ON_MS / OFF @ STEAM_PULSE_PCT as STEAM_FLOW.
        if (steamPulsePhase == STEAM_PULSE_PHASE_ON) {
          setPumpPercent(STEAM_PULSE_PCT);
          if ((now - steamPulsePhaseStartMs) >= STEAM_PULSE_ON_MS) {
            steamPulsePhase = STEAM_PULSE_PHASE_OFF;
            steamPulsePhaseStartMs = now;
            setPumpPercent(PUMP_OFF_PCT);
          }
        } else {
          setPumpPercent(PUMP_OFF_PCT);
          if ((now - steamPulsePhaseStartMs) >= STEAM_PULSE_OFF_MS) {
            steamPulsePhase = STEAM_PULSE_PHASE_ON;
            steamPulsePhaseStartMs = now;
            setPumpPercent(STEAM_PULSE_PCT);
          }
        }
      } else {
        setPumpPercent(PUMP_OFF_PCT);
        // Next open starts ON immediately (same as STEAM_READY→FLOW entry).
        steamPulsePhase = STEAM_PULSE_PHASE_ON;
        steamPulsePhaseStartMs = now;
      }
      break;
    case DESCALE_HOLD: {
      // T012 / FR-003 / FR-006a countdown: espresso PI stays (heater path);
      // pump gated off (pumpMayRun). OLED countdown after PROMPT_MS.
      setPumpPercent(PUMP_OFF_PCT);

      if (!descaleHoldGesture.active) {
        break;
      }

      const unsigned long elapsed = now - descaleHoldGesture.pressMs;

      if (elapsed >= DESCALE_HOLD_PROMPT_MS) {
        if (!descaleHoldGesture.countdownVisible) {
          descaleHoldGesture.countdownVisible = true;
          lastDescaleCountdownSec = 0xFFFF;
          lastOledMs = 0;
        }
        const unsigned int sec = descaleHoldCountdownSec(now);
        if (sec != lastDescaleCountdownSec) {
          lastDescaleCountdownSec = sec;
          lastOledMs = 0;  // refresh «через N сек» on second change
        }
      }

      // T013 / FR-001, FR-004: elapsed ≥ ENTER → PREP regardless of dcLatched.
      if (elapsed >= DESCALE_HOLD_ENTER_MS) {
        enterDescalePrep();
      }
      break;
    }
    case DESCALE_PREP:
      // T013 / FR-004: pump 0; heater force-off (descaleHeaterForceOff);
      // OLED PREP / HANDLE_CLOSED via updateOled. New B3 → onPanelButton (T014).
      setPumpPercent(PUMP_OFF_PCT);
      break;
    case DESCALE_REFILL:
      // T021 / FR-014a: pump 0; heater force-off (descaleHeaterForceOff);
      // OLED REFILL / HANDLE_CLOSED via updateOled. New B3 → onPanelButton.
      // No auto-timeout abort — wait indefinitely for refill B3.
      setPumpPercent(PUMP_OFF_PCT);
      break;
    case DESCALE_WAIT_RINSE:
      // T022 / FR-014a: pump 0; heater force-off (descaleHeaterForceOff);
      // OLED WAIT_RINSE / HANDLE_CLOSED via updateOled. New B3 → onPanelButton.
      // No auto-timeout abort — wait indefinitely for rinse B3.
      setPumpPercent(PUMP_OFF_PCT);
      break;
    case DESCALE_REFILL_WATER:
      // T025 / FR-012, FR-014a: pump 0; heater force-off (descaleHeaterForceOff);
      // OLED REFILL_WATER / HANDLE_CLOSED via updateOled; phasePulses kept;
      // no DC0 / DC1 stays. New B3 → onPanelButton. No auto-timeout abort.
      setPumpPercent(PUMP_OFF_PCT);
      break;
    case DESCALE_PHASE1: {
      // T017 / FR-007, FR-006: ON DESCALE_PHASE1_ON_MS @ DESCALE_PUMP_PCT /
      // OFF DESCALE_PHASE1_OFF_MS @ PUMP_OFF_PCT via millis() (no delay());
      // PI holds DESCALE_PHASE1_TEMP_C through ON and OFF (descaleHeaterSetpoint).
      // T018 / FR-009: accumulate phasePulses; ml via FLOW_PULSES_PER_ML.
      // T019 / FR-010: no-flow armed only during ON → REFILL if vol < target.
      // T020 / FR-011: volume ≥ target → WAIT_RINSE (priority over refill).
      // T028 / US4: isSteamHandleOpen() MUST NOT stop pulses or force
      // wait/success/refill — only volume / no-flow / FAULT (hydraulic path).
      float sp = 0.0f;
      if (descaleHeaterSetpoint(&sp)) {
        activeTargetC = sp;
      }

      // T018: fold ISR → phasePulses; stamp lastFlowPulseMs on new pulses.
      accumulateDescalePhasePulses(now);

      // T020 / FR-011: volume ≥ target (incl. no-flow ON when already ≥ target)
      // → WAIT_RINSE; priority over refill. No DC0 / DecalcTimer clear (FR-014).
      if (descalePhaseVolumeReached()) {
        enterDescaleWaitRinse();
        break;
      }

      if (descaleSession.pulsePhase == DESCALE_PULSE_PHASE_ON &&
          descaleSession.noFlowArmed &&
          (now - descaleSession.lastFlowPulseMs) >= DESCALE_PHASE1_NOFLOW_MS) {
        // T019 / FR-010: early empty → REFILL; keep pulses + DC1.
        enterDescaleRefill();
        break;
      }

      if (descaleSession.pulsePhase == DESCALE_PULSE_PHASE_ON) {
        setPumpPercent(DESCALE_PUMP_PCT);
        descaleSession.noFlowArmed = true;  // T019: arm only during ON
        if ((now - descaleSession.pulsePhaseStartedMs) >= DESCALE_PHASE1_ON_MS) {
          descaleSession.pulsePhase = DESCALE_PULSE_PHASE_OFF;
          descaleSession.pulsePhaseStartedMs = now;
          descaleSession.noFlowArmed = false;  // T019: pause no-flow on OFF
          setPumpPercent(PUMP_OFF_PCT);
        }
      } else {
        setPumpPercent(PUMP_OFF_PCT);
        descaleSession.noFlowArmed = false;
        if ((now - descaleSession.pulsePhaseStartedMs) >= DESCALE_PHASE1_OFF_MS) {
          // T019 / FR-010: pause across OFF — restore ON-only elapsed so
          // DESCALE_PHASE1_NOFLOW_MS can span multiple ON slices (defaults
          // ON=500 < NOFLOW=1000). Hard reset would never trip with defaults.
          const unsigned long offStarted = descaleSession.pulsePhaseStartedMs;
          if (descaleSession.lastFlowPulseMs <= offStarted) {
            const unsigned long elapsedAtOff =
                offStarted - descaleSession.lastFlowPulseMs;
            descaleSession.lastFlowPulseMs = now - elapsedAtOff;
          } else {
            descaleSession.lastFlowPulseMs = now;
          }
          descaleSession.pulsePhase = DESCALE_PULSE_PHASE_ON;
          descaleSession.pulsePhaseStartedMs = now;
          descaleSession.noFlowArmed = true;
          setPumpPercent(DESCALE_PUMP_PCT);
        }
      }
      break;
    }
    case DESCALE_PHASE2: {
      // T023 / FR-008, FR-006: ON DESCALE_PHASE2_ON_MS @ DESCALE_PUMP_PCT /
      // OFF DESCALE_PHASE2_OFF_MS @ PUMP_OFF_PCT via millis() (no delay());
      // heater force-off entire phase 2 (descaleHeaterForceOff / updateHeaterControl).
      // T024 / FR-012, FR-012a: accumulate phasePulses; no-flow armed only during
      // ON → REFILL_WATER if vol < target (no DC0); volume ≥ target → success stub.
      // OLED PHASE2_RUN via updateOled.
      // T028 / US4: isSteamHandleOpen() MUST NOT stop pulses or force
      // wait/success/refill — only volume / no-flow / FAULT (hydraulic path).

      // T024: fold ISR → phasePulses; stamp lastFlowPulseMs on new pulses.
      accumulateDescalePhasePulses(now);

      // T024 / T026 / FR-012a, FR-013: volume ≥ target (incl. no-flow ON when
      // already ≥ target) → success (DC0 clear + coolOrReady); priority over refill.
      if (descalePhaseVolumeReached()) {
        completeDescalePhase2Success();
        break;
      }

      if (descaleSession.pulsePhase == DESCALE_PULSE_PHASE_ON &&
          descaleSession.noFlowArmed &&
          (now - descaleSession.lastFlowPulseMs) >= DESCALE_PHASE2_NOFLOW_MS) {
        // T024 / FR-012: early empty → REFILL_WATER; keep pulses + DC1; no DC0.
        enterDescaleRefillWater();
        break;
      }

      if (descaleSession.pulsePhase == DESCALE_PULSE_PHASE_ON) {
        setPumpPercent(DESCALE_PUMP_PCT);
        descaleSession.noFlowArmed = true;  // T024: arm only during ON
        if ((now - descaleSession.pulsePhaseStartedMs) >= DESCALE_PHASE2_ON_MS) {
          descaleSession.pulsePhase = DESCALE_PULSE_PHASE_OFF;
          descaleSession.pulsePhaseStartedMs = now;
          descaleSession.noFlowArmed = false;  // T024: pause no-flow on OFF
          setPumpPercent(PUMP_OFF_PCT);
        }
      } else {
        setPumpPercent(PUMP_OFF_PCT);
        descaleSession.noFlowArmed = false;
        if ((now - descaleSession.pulsePhaseStartedMs) >= DESCALE_PHASE2_OFF_MS) {
          // T024 / FR-012: pause across OFF — restore ON-only elapsed so
          // DESCALE_PHASE2_NOFLOW_MS can span multiple ON slices (defaults
          // ON=500 < NOFLOW=1500). Hard reset would never trip with defaults.
          const unsigned long offStarted = descaleSession.pulsePhaseStartedMs;
          if (descaleSession.lastFlowPulseMs <= offStarted) {
            const unsigned long elapsedAtOff =
                offStarted - descaleSession.lastFlowPulseMs;
            descaleSession.lastFlowPulseMs = now - elapsedAtOff;
          } else {
            descaleSession.lastFlowPulseMs = now;
          }
          descaleSession.pulsePhase = DESCALE_PULSE_PHASE_ON;
          descaleSession.pulsePhaseStartedMs = now;
          descaleSession.noFlowArmed = true;
          setPumpPercent(DESCALE_PUMP_PCT);
        }
      }
      break;
    }
    case FAULT:
      // FR-018: latch until power cycle — heater OFF, pump 0; OLED via updateOled;
      // no transition out (buttons ignored; coolOrReady refuses FAULT).
      enterFault();
      break;
  }
}

void handlePanelByte(char c) {
  if (c == '\r') {
    return;
  }

  if (c == '\n') {
    if (linkLen > 0) {
      linkBuf[linkLen] = '\0';

      // Ingress ≤ LINK_CODE_MAX_LEN: B1/B2/B3 press + R3 «пар» release
      // + D1/D2/L1/L2 classified espresso gestures (FR-035/036: main ignore).
      // (contracts/panel-hold-uart.md). Unknown codes → USB log only.
      if (linkLen == 2 && linkBuf[0] == 'B' &&
          (linkBuf[1] == '1' || linkBuf[1] == '2' || linkBuf[1] == '3')) {
        Serial.print(F("← panel "));
        Serial.println(linkBuf);
        onPanelButton(linkBuf[1]);
      } else if (linkLen == 2 && linkBuf[0] == 'R' && linkBuf[1] == '3') {
        onPanelSteamRelease();
      } else if (linkLen == 2 &&
                 (linkBuf[0] == 'D' || linkBuf[0] == 'L') &&
                 (linkBuf[1] == '1' || linkBuf[1] == '2')) {
        // D*/L* : USB log only; MUST NOT call onPanelButton / coolOrReady /
        // change pump/mode/LED (FR-035 / T129).
        Serial.print(F("← panel (ignore gesture) "));
        Serial.println(linkBuf);
      } else {
        Serial.print(F("← panel (unknown) "));
        Serial.println(linkBuf);
      }

      linkLen = 0;
    }
    return;
  }

  if (linkLen < LINK_CODE_MAX_LEN) {
    linkBuf[linkLen++] = c;
  } else {
    // Overflow beyond LINK_CODE_MAX_LEN — discard frame
    linkLen = 0;
  }
}

void pollPanelUart() {
  while (panel.available() > 0) {
    handlePanelByte((char)panel.read());
  }
}

// ---------------------------------------------------------------------------
// Decalc EEPROM + uptime (FR-016, FR-023, SC-008)
// ---------------------------------------------------------------------------
// True while pump/flow timing is SLA-sensitive — defer blocking EEPROM.put.
// Include STEAM_COOL: open-handle pulse + B3≤300 ms (SC-009/011) must not
// stall on AVR EEPROM.write during cool.
bool decalcEepromWriteWouldStallTransitions() {
  return machineState == COLD_FLUSH || machineState == BREW_2 ||
         machineState == STEAM_FLOW || machineState == STEAM_COOL;
}

void saveDecalcToEeprom() {
  if (decalcEepromWriteWouldStallTransitions()) {
    decalcEepromDirty = true;
    return;
  }

  DecalcEepromLayout rec;
  rec.magic = DECALC_EEPROM_MAGIC;
  rec.accumulatedOnSeconds = accumulatedOnSeconds;
  rec.dcLatched = dcLatched ? 1u : 0u;
  EEPROM.put(DECALC_EEPROM_ADDR, rec);
  decalcEepromDirty = false;
}

void loadDecalcFromEeprom() {
  // FR-014 / T027: power cycle restores latch + accumulator — never auto-DC0 /
  // never zero interval on boot (only first-boot / corrupt magic seeds empty).
  DecalcEepromLayout rec;
  EEPROM.get(DECALC_EEPROM_ADDR, rec);
  if (rec.magic != DECALC_EEPROM_MAGIC) {
    accumulatedOnSeconds = 0;
    dcLatched = false;
    saveDecalcToEeprom();  // seed valid block on first boot / corrupt magic
    return;
  }
  accumulatedOnSeconds = rec.accumulatedOnSeconds;
  dcLatched = (rec.dcLatched != 0);
  decalcEepromDirty = false;
}

// Non-blocking: accumulate powered-on seconds, flush EEPROM periodically,
// send one DC1 when interval reached and not yet latched.
// SC-008: never waits; never consults/gates MachineState; EEPROM deferred in brew/steam flow.
void updateDecalcUptime(unsigned long now) {
  const unsigned long elapsedMs = now - lastDecalcMs;
  lastDecalcMs = now;
  decalcMsCarry += elapsedMs;

  while (decalcMsCarry >= DECALC_MS_PER_S) {
    decalcMsCarry -= DECALC_MS_PER_S;
    if (accumulatedOnSeconds < 0xFFFFFFFFu) {
      accumulatedOnSeconds++;
    }

    secondsSinceDecalcSave++;
    if (secondsSinceDecalcSave >= DECALC_SAVE_EVERY_S) {
      secondsSinceDecalcSave = 0;
      saveDecalcToEeprom();
    }
  }

  // Latch + panel frame only — does not change MachineState (SC-008).
  // Also covers boot with EEPROM already past interval and latch cleared.
  if (!dcLatched && accumulatedOnSeconds >= DECALC_INTERVAL_S) {
    if (!descaleProgramActive()) sendToPanel("DC1");
    dcLatched = true;
    secondsSinceDecalcSave = 0;
    saveDecalcToEeprom();
  }

  // Catch up deferred persist once brew/steam flow ends.
  if (decalcEepromDirty) {
    saveDecalcToEeprom();
  }
}

// ---------------------------------------------------------------------------
// USB Serial service (FR-023 DC0 clear; optional DC1 force for stand)
// ---------------------------------------------------------------------------
// Shared DecalcTimer clear (USB + phase-2 success only).
// FR-019 / T027: USB DC0 MUST still clear reminder without entering/running the
// descaling program (no MachineState change here). FR-013 success reuses this.
// FR-014: interrupt / FAULT / power cycle MUST NOT call this — only the two
// callers below (USB handleServiceLine, completeDescalePhase2Success).
void clearDecalcTimer() {
  dcLatched = false;
  accumulatedOnSeconds = 0;
  secondsSinceDecalcSave = 0;
  saveDecalcToEeprom();
  Serial.println(F("# DC0 timer cleared"));
}

// Optional stand force: send DC1 and latch even if already latched.
void handleServiceDc1() {
  if (!descaleProgramActive()) sendToPanel("DC1");
  dcLatched = true;
  secondsSinceDecalcSave = 0;
  saveDecalcToEeprom();
  Serial.println(F("# service DC1: forced latch"));
}

void handleServiceLine(const char *cmd) {
  // FR-019 / T027: USB "DC0\n" → clear only (same as 001); does not start descale.
  if (strcmp(cmd, "DC0") == 0) {
    if (!descaleProgramActive()) sendToPanel("DC0");
    clearDecalcTimer();
    return;
  }
  if (strcmp(cmd, "DC1") == 0) {
    handleServiceDc1();
    return;
  }

  Serial.print(F("# service (unknown) "));
  Serial.println(cmd);
}

void handleServiceByte(char c) {
  if (c == '\r') {
    return;
  }

  if (c == '\n') {
    if (serviceLen > 0) {
      serviceBuf[serviceLen] = '\0';
      handleServiceLine(serviceBuf);
      serviceLen = 0;
    }
    return;
  }

  if (serviceLen < LINK_CODE_MAX_LEN) {
    serviceBuf[serviceLen++] = c;
  } else {
    // Overflow beyond LINK_CODE_MAX_LEN — discard frame
    serviceLen = 0;
  }
}

void pollUsbSerial() {
  while (Serial.available() > 0) {
    handleServiceByte((char)Serial.read());
  }
}

// ---------------------------------------------------------------------------
// setup / loop
// ---------------------------------------------------------------------------
void setupUnusedPins() {
  // Входи штатної плати, які в цій прошивці нічого не роблять
  pinMode(SDD_PIN, INPUT_PULLUP);

  // Ручка пари (D10) — активний LOW через оптопару; API: isSteamHandleOpen()
  pinMode(STEAM_HANDLE_PIN, INPUT_PULLUP);

  // FLOWMETER_PIN — pinMode + PCINT у setupFlowmeterInterrupt()

  // D8/D9 — NeoSWSerial panel (TX/RX); pinMode тут не ставимо

  // Потенціометри — аналогові входи без підтяжки
  pinMode(PUMP_POT_PIN, INPUT);
  pinMode(TEMP_POT_PIN, INPUT);
}

void setup() {
  // Після watchdog-reset бутлоадер може лишити WDT увімкненим → цикл
  // перезавантажень. Гасимо його й чистимо прапорці скидання.
  MCUSR = 0;
  wdt_disable();
  startupMs = millis();

  // Watchdog: якщо loop() зависне (I2C, Serial), МК перезавантажиться і
  // актуатори знову опиняться у безпечному стані (ТЕН LOW, помпа 0).
  wdt_enable(WDTO_2S);

  Serial.begin(PC_BAUD);
  panel.begin(LINK_BAUD);

  // ТЕН заблокований (LOW) ще до ініціалізації периферії
  pinMode(HEATER_PIN, OUTPUT);
  digitalWrite(HEATER_PIN, LOW);

  setupUnusedPins();
  setupFlowmeterInterrupt();
  resetFlowPulses();
  loadDecalcFromEeprom();

  setupPumpDimmer();

  // OLED: шина I2C. Adafruit_SSD1306 сама викликає Wire.begin() і тримає
  // 400 кГц під час передачі кадру (128×32 ≈ 512 байт ≈ 12 мс).
  displayOk = display.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR);
  if (!displayOk) {
    Serial.println(F("# OLED init failed"));
  } else {
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(1);
    printOledLine(4, F("EC685 FF + PID"));
    printOledLine(16, F("Sampling tank (A2)"));
    display.display();
  }

  delay(MAX6675_BOOT_DELAY_MS);  // перша конверсія MAX6675 після живлення

  Serial.println(F("# EC685 015 feed-forward + PID"));

  const unsigned long now = millis();
  lastPotMs = now;
  lastControlMs = now;
  lastOledMs = now;
  lastSerialMs = now;
  heaterWindowStartMs = now;
  lastDecalcMs = now;
  decalcMsCarry = 0;
  secondsSinceDecalcSave = 0;

  // Стартова позиція потенціометрів — одразу, без плавного «розгону» з нуля
  samplePots(true);
  setPumpPercent(PUMP_OFF_PCT);
  setTargetMode(TARGET_ESPRESSO);

  // ТЕН на старті вимкнений; ПІ вийде на потрібну потужність за перші 100 мс
  digitalWrite(HEATER_PIN, LOW);
  heaterIntegral = 0.0f;
  heaterPercent = 0;
  resetReadyHold();

  // Power-on HE1 / ESPRESSO_HEAT (немає COLD_START): ціль = ESPRESSO_WARMUP_TARGET_C
  // (warmup), не pot. Pot sampling як і раніше пише espressoTargetC
  // (TARGET_MIN_C…TARGET_MAX_C, 85…105 °C). setTargetMode вище; FR-001 / SC-025.
  updateTemperature(now);
  if (machineState == FAULT) return;
  sendToPanel(dcLatched ? "DC1" : "DCX");
  sendToPanel("HE1");  // FR-001/FR-002: одразу на панель
}

void loop() {
  wdt_reset();

  // 0. Panel UART RX + USB service — до знімка `now`, щоб startBrew* /
  // brewPhaseStartMs=millis() не опинився пізніше за `now` і не дав
  // unsigned underflow у updateBrewPhases (миттєвий skip PREINFUSE).
  pollPanelUart();
  pollUsbSerial();

  const unsigned long now = millis();

  // 1. Термопара термоблоку — джерело зворотного зв'язку для регулятора
  finishInletCapture(now);
  updateTemperature(now);

  // 2. Потенціометри: A0 → potPumpPercent, A1 → espressoTargetC / activeTargetC
  if (now - lastPotMs >= POT_INTERVAL_MS) {
    lastPotMs = now;
    samplePots(false);
  }

  // 3. Стан машини та фаза проливу
  updateMachineState(now);

  // 4. Pump authority: поза brew/steam flow завжди PUMP_OFF_PCT
  enforcePumpAuthority();

  if (machineState == BREW_2 && pumpCommandPct != PUMP_OFF_PCT) updateBrewFlow();

  // 5. Регулятор → цільова потужність ТЕНу (activeTargetC)
  updateHeaterControl(now);

  // 6. Часове ШІМ на SSR — КОЖЕН цикл, щоб фронт не квантувався до 100 мс
  updateHeaterGate(now);

  // 7. Decalc uptime (FR-016, SC-008): accumulate / periodic EEPROM / one DC1
  updateDecalcUptime(now);

  // 8. Вивід
  updateOled(now);
  logSerial(now);
}
