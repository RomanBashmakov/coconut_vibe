/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Три механические кнопки + светодиод led0.
 *
 * По нажатию/отжатию любой кнопки:
 *   - зажигается/гаснет светодиод led0;
 *   - вызывается hid_send_key() из модуля BLE:
 *       sw0 (PH3) — Enter,
 *       sw1 (PB6) — Cmd+C (Copy),
 *       sw2 (PB7) — Cmd+V (Paste).
 *
 * sw0 определён в базовом DTS платы WeAct STM32WB55 Core (boot_button PH3);
 * sw1/sw2 добавлены в app.overlay (PB6/PB7 — EXTI6/7 свободны).
 */

#ifndef BUTTON_H
#define BUTTON_H

/*
 * Инициализация кнопок и светодиода:
 *   - настраивает GPIO кнопок на вход с прерыванием по обоим фронтам;
 *   - включает антидребезг (BUTTON_DEBOUNCE_MS);
 *   - настраивает светодиод led0 на выход.
 *
 * Возвращает 0 при успехе, отрицательный код ошибки при неудаче.
 */
int button_init(void);

void button_set_activity_callback(void (*callback)(void));
#endif /* BUTTON_H */