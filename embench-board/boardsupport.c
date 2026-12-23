/* Triggers emit marker NOPs (slti x0,x0,0x7a1/0x7a2) that the counting plugin uses to bracket the benchmark. */
#include <support.h>
void initialise_board(void) {}
void start_trigger(void) { __asm__ volatile(".word 0x7a102013" ::: "memory"); }
void stop_trigger(void)  { __asm__ volatile(".word 0x7a202013" ::: "memory"); }
