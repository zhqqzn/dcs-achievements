/* Task2 trace arguments are derived from the firmware's compile-time configuration. */
#include <stdio.h>
#include "../src/config.inc"

#if !TASK2_PERIODIC_ONLY
#error "This helper is only for Task2"
#endif

int main(void)
{
    unsigned const phase = UART_DEFAULT_STREAM1_FRAME_BYTES * UART_FRAME_CYCLES_TASK2 + OUTPUT_GUARD_CYCLES;
    unsigned const max_byte_gap = UART_FRAME_CYCLES_TASK2 + 48U;
    printf("--t1 %u --t2 %u --phi %u --max-byte-gap %u\n",
           (unsigned)TIMER1_INTERVAL, (unsigned)TIMER2_INTERVAL, phase, max_byte_gap);
    return 0;
}
