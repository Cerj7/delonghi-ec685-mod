# Specification Quality Checklist: Main Brew Logic (EC685)

**Purpose**: Validate specification completeness and quality before proceeding to planning
**Created**: 2026-11-10
**Feature**: [spec.md](../spec.md)

## Content Quality

- [x] No implementation details (languages, frameworks, APIs)
- [x] Focused on user value and business needs
- [x] Written for non-technical stakeholders
- [x] All mandatory sections completed

## Requirement Completeness

- [x] No [NEEDS CLARIFICATION] markers remain
- [x] Requirements are testable and unambiguous
- [x] Success criteria are measurable
- [x] Success criteria are technology-agnostic (no implementation details)
- [x] All acceptance scenarios are defined
- [x] Edge cases are identified
- [x] Scope is clearly bounded
- [x] Dependencies and assumptions identified

## Feature Readiness

- [x] All functional requirements have clear acceptance criteria
- [x] User scenarios cover primary flows
- [x] Feature meets measurable outcomes defined in Success Criteria
- [x] No implementation details leak into specification

## Notes

- Validation iteration 2 (2026-11-10): уточнення застосовано — Q1=A (пара: `HS0` одразу після 120 °C, idle 3 с → `LT1`…`LT0`, ручка → `SS1`/`SS0`), Q2=A (енергонезалежний відлік `DC1`), Q3=A (під час проливу ігнорувати «чужі» кнопки). Усі пункти checklist пройдені.
- Validation after `/speckit-clarify` (2026-11-10): 5 уточнень інтегровано (`B3`@`HS0`, ігнор `B1`/`B2` у парі, `LT*` при скасуванні `HS1`, критерій `HE0`, `DC0` через USB Serial). Checklist без змін стану: 16/16. Готово до `/speckit-plan`.
- Post-analyze remediation (2026-11-11): `DC1` = накопичений uptime (не wall-clock); `HS0` без `READY_HOLD_MS`; `SS0` → `coolOrReady()`; `FAULT` до power cycle; конституція v1.0.0.
- `/speckit-clarify` (2026-11-11, session 2): `B3`@`STEAM_COOL` → знову пар; готовність пару = `Tt ≥ 120` (без верхньої смуги); авто `HS0`↔`HS1` при падінні; після догріву авто-`SS1` якщо ручка відкрита; `STEAM_IDLE_EXIT_MS=3000`; закриття ручки → `HS0` (не миттєвий cool). Checklist 16/16 без змін стану.
- `/speckit-clarify` (2026-11-11, session 3): під час `STEAM_FLOW` Tt < 120 → без `HS1`/паузи помпи; три ПІ-профілі; brew-flow лише у фазі `FLOW`. Стенд: B (3×/2× без FF) мало → **C** (4×/2.5× + FF). Checklist 16/16 без змін стану.
- `/speckit-clarify` (2026-11-15, HE1/HE0 OLED + labels): FR-034 (heat/ready telemetry + pot pump); спільний словник labels для FR-008/029/034; checklist 16/16 без змін стану.
- `/speckit-clarify` (2026-12-27, жести еспресо-кнопок): Q1=A — одиночні натискання зберігають чинні дії; подвійне (600 мс) і довге (2 с) «1»/«2» — окремі події. Q2=C — усі чотири нові жести лише розпізнаються й ігноруються машиною станів. Q3=A — класифікацію жестів «1»/«2» робить плата кнопок; утримання «пар» міряє основна. Q4=A — одиночна подія видається лише коли жест уже не може стати подвійним або довгим. Q5=A — зупинка повторним одиночним «1»/«2» допускає до 600 мс плюс антибрязкіт і кадр UART; ліміт 300 мс для цих кнопок знято. Checklist 16/16. Відкладено: коди UART нових подій, сумісність пар прошивок, точка відліку вікна 600 мс, момент видачі довгого жесту.
- `/speckit-clarify` (2026-12-27, протокол жестів): Q1=A — `B1`/`B2` одиночне після класифікації; `D1`/`D2` подвійне; `L1`/`L2` довге; `B3`/`R3` без змін; кадр ≤ 3 символи. Q2=A — підтримується лише пара оновлених прошивок. Q3=A — вікно 600 мс від початку першого натискання до початку другого. Q4=A — `L1`/`L2` у момент досягнення 2 с, без очікування відпускання. Q5=A — `D1`/`D2` на початку другого натискання в вікні 600 мс. Checklist 16/16. Відкладено низького впливу: інша кнопка в тому ж вікні, потрійне натискання, чи друге натискання `D*`, утримане 2 с, додатково дає `L*`.
- `/speckit-plan` (2026-12-27): research закрив краї — класифікатори «1» і «2» незалежні; після `D*`/`L*` наступне натискання починає новий жест; друге натискання double, утримане ≥ long, дає лише `D*`. Вікно й поріг — `BTN_DOUBLE_CLICK_MS` / `BTN_LONG_PRESS_MS` на початку `011`. Checklist 16/16.
- `/speckit-clarify` (2026-12-30, розігрів 110 °C): Q1=A — перший пролив = перший `B2` або ввімкнений `B1` з готовності; вихід з пару не є першим проливом. Q2=A — початковий `HE0` від 110 °C. Q3=A — після першого проливу наступний можна почати одразу, без очікування охолодження. Q4=A — перший `B1` тримає 110 °C, наступні `B1` з ТЕНом OFF. Q5=A — пар до першого проливу 110 °C не скасовує; `LT0` тоді йде до 110 °C. Checklist 16/16 без змін стану.
