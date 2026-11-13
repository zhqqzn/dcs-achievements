#include "protocol_contract.inc"

/*
 * Task2 is configured entirely at build time. Task3 preserves its
 * independently validated 16-MHz asynchronous USART timing contract.
 */
#ifndef TIMER1_INTERVAL
#define TIMER1_INTERVAL 24064
#endif
#ifndef TIMER2_INTERVAL
#define TIMER2_INTERVAL 24064
#endif
#ifndef TASK2_PERIODIC_ONLY
#define TASK2_PERIODIC_ONLY 0
#endif

#if TASK2_PERIODIC_ONLY
#ifndef TASK2_UART_SYNC
#define TASK2_UART_SYNC 0
#endif
#ifndef TASK2_UART_U2X
#define TASK2_UART_U2X 1
#endif
#ifndef TASK2_UART_UBRR
#define TASK2_UART_UBRR 0
#endif
#ifndef TASK2_UART_UCPOL
#define TASK2_UART_UCPOL 0
#endif
#ifndef TASK2_TIMER2_PRESCALER
#define TASK2_TIMER2_PRESCALER 8
#endif
#ifndef TASK2_GUARD_CYCLES
#define TASK2_GUARD_CYCLES 32
#endif
#if (TASK2_UART_SYNC != 0 && TASK2_UART_SYNC != 1) || (TASK2_UART_U2X != 0 && TASK2_UART_U2X != 1)
#error "Task2 sync and U2X must be boolean"
#endif
#if TASK2_UART_SYNC && TASK2_UART_U2X
#error "U2X must be zero in synchronous USART mode"
#endif
#if TASK2_UART_UCPOL != 0 && TASK2_UART_UCPOL != 1
#error "Task2 UCPOL must be 0 or 1"
#endif
#if !TASK2_UART_SYNC && TASK2_UART_UCPOL
#error "UCPOL is only valid in synchronous USART mode"
#endif
#if TASK2_UART_UBRR < 0 || TASK2_UART_UBRR > 4095
#error "Task2 UBRR must fit the 12-bit USART divider"
#endif
#if TASK2_UART_SYNC
#define UART_CYCLES_PER_BIT (2 * (TASK2_UART_UBRR + 1))
#elif TASK2_UART_U2X
#define UART_CYCLES_PER_BIT (8 * (TASK2_UART_UBRR + 1))
#else
#define UART_CYCLES_PER_BIT (16 * (TASK2_UART_UBRR + 1))
#endif
#define UART_FRAME_CYCLES_TASK2 (10 * UART_CYCLES_PER_BIT) /* 8N1 */
#if UART_FRAME_CYCLES_TASK2 * UART_OUTPUT_LINE_MAX_BYTES > 65535
#error "Task2 string transmission duration overflows 16 bits"
#endif
#define UART_UBRR_VALUE TASK2_UART_UBRR
#define UART_U2X_VALUE TASK2_UART_U2X
#define TIMER2_PRESCALER TASK2_TIMER2_PRESCALER
#define OUTPUT_GUARD_CYCLES TASK2_GUARD_CYCLES
#else
#define TASK2_UART_SYNC 0
#define TASK2_UART_UCPOL 0
#define UART_UBRR_VALUE 16
#define UART_U2X_VALUE 1
#define TIMER2_PRESCALER 128
#define OUTPUT_GUARD_CYCLES UART_OUTPUT_GUARD_CYCLES
#endif
#if UART_U2X_VALUE
#define UART_UCSRA_U2X_BITS (1<<U2X)
#else
#define UART_UCSRA_U2X_BITS 0
#endif

#define MAX_STR_LEN UART_OUTPUT_LINE_MAX_BYTES /* Передаваемые байты с CR/LF, без завершающего NUL. */
#define MAX_TEXT_LEN UART_USER_TEXT_MAX_BYTES /* Максимум символов пользовательского текста. */
#define COMMAND_MAX UART_COMMAND_MAX_BYTES

#define EVENT_QUEUE_SIZE 8
#define EVENT_QUEUE_MASK 7
#define EV_NONE 0
#define EV_OK 3
#define EV_ERROR 4

/* Command-channel timing remains fixed; Task2 uses its own frame calculation. */
#define STATUS_MAX_LEN UART_STATUS_ERR_FRAME_BYTES /* Длина ответа ERR с CR/LF. */
#define STATUS_TX_CYCLES UART_STATUS_TX_CYCLES /* Передача максимального ответа ERR с CR/LF. */
#define CONTROL_SLOT_SETUP UART_CONTROL_SLOT_SETUP_CYCLES /* Резерв на планирование и запуск ответа OK/ERR. */
#define CONTROL_CHECK_AHEAD 128 /* Минимальный запас до ближайшего compare перед отправкой ответа. */
#define COMMIT_CHECK_AHEAD 1024 /* Не изменять расписание ближе этого расстояния до следующего compare. */

/*
 * Компенсация пути от сравнения Timer1 до записи первого байта в UDR.
 * Значения 19/20 тактов получены испытательным стендом для данной версии;
 * после изменения кода/оптимизации измерение необходимо повторить.
 */
#define COMPARE_EARLY_A 19
#define COMPARE_EARLY_PHASE 20 /* Timer1B: компенсация до сброса предделителя Timer2; требуется повторная трассировка после изменений ISR. */
#if (TIMER2_PRESCALER != 1 && TIMER2_PRESCALER != 8 && TIMER2_PRESCALER != 32 && TIMER2_PRESCALER != 64 && TIMER2_PRESCALER != 128 && TIMER2_PRESCALER != 256 && TIMER2_PRESCALER != 1024)
#error "Timer2 prescaler must be one of 1, 8, 32, 64, 128, 256, 1024"
#endif
#if TIMER2_PRESCALER == 1
#define TIMER2_CS_BITS (1<<CS20)
#elif TIMER2_PRESCALER == 8
#define TIMER2_CS_BITS (1<<CS21)
#elif TIMER2_PRESCALER == 32
#define TIMER2_CS_BITS ((1<<CS21)|(1<<CS20))
#elif TIMER2_PRESCALER == 64
#define TIMER2_CS_BITS (1<<CS22)
#elif TIMER2_PRESCALER == 128
#define TIMER2_CS_BITS ((1<<CS22)|(1<<CS20))
#elif TIMER2_PRESCALER == 256
#define TIMER2_CS_BITS ((1<<CS22)|(1<<CS21))
#else
#define TIMER2_CS_BITS ((1<<CS22)|(1<<CS21)|(1<<CS20))
#endif
#define TIMER2_MAX_INTERVAL (TIMER2_PRESCALER * 256)
#if TASK2_PERIODIC_ONLY
#if TIMER2_INTERVAL < TIMER2_PRESCALER || TIMER2_INTERVAL > TIMER2_MAX_INTERVAL || (TIMER2_INTERVAL % TIMER2_PRESCALER) != 0
#error "Task2 TIMER2_INTERVAL cannot be represented by Timer2 CTC"
#endif
#if TIMER1_INTERVAL != TIMER2_INTERVAL
#error "Task2 currently supports equal periods only; unequal periods need a separate schedulability proof"
#endif
#if TASK2_GUARD_CYCLES < 0 || TASK2_GUARD_CYCLES > 65535
#error "Task2 guard must fit in uint16"
#endif
#if (UART_DEFAULT_STREAM1_FRAME_BYTES * UART_FRAME_CYCLES_TASK2 + OUTPUT_GUARD_CYCLES) > 65535
#error "Task2 phase cannot fit Timer1 compare B"
#endif
#if TIMER1_INTERVAL < 2 * (UART_DEFAULT_STREAM1_FRAME_BYTES * UART_FRAME_CYCLES_TASK2 + OUTPUT_GUARD_CYCLES)
#error "Task2 timer period is shorter than both output windows and guards"
#endif
#endif
#if TIMER1_INTERVAL < 1 || TIMER1_INTERVAL > 65535
#error "TIMER1_INTERVAL must fit the 16-bit Timer1 counter"
#endif
#if TIMER2_INTERVAL < 1 || TIMER2_INTERVAL > 65535
#error "TIMER2_INTERVAL must fit the 16-bit command/config representation"
#endif
