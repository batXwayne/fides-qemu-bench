/* The stack runtime does not exist yet: stack objects stay untagged (index 0). */
#include <stdint.h>
uint64_t __fides_stack_metadata_update(uint64_t p, uint64_t size) { (void)size; return p; }
uint64_t __fides_max_stack_id_read(void) { return 0; }
void __fides_max_stack_id_write(uint64_t v) { (void)v; }
