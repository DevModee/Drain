// Left in memory is only for Windows so far. Elsewhere there is nothing to list or to close.
#include <stddef.h>
#include <stdint.h>

#define NOT_SUPPORTED 50

int32_t drain_proc_list(uint8_t *out, size_t cap, uint64_t *used) { (void)out; (void)cap; *used = 0; return NOT_SUPPORTED; }
int32_t drain_proc_about(uint32_t pid, int64_t created, uint8_t *out, size_t cap, uint64_t *used) { (void)pid; (void)created; (void)out; (void)cap; *used = 0; return NOT_SUPPORTED; }
uint64_t drain_proc_windows(uint32_t *out, size_t cap) { (void)out; (void)cap; return 0; }
uint64_t drain_proc_ports(uint32_t *out, size_t cap) { (void)out; (void)cap; return 0; }
int32_t drain_proc_memory(uint64_t *available, uint64_t *total) { *available = 0; *total = 0; return NOT_SUPPORTED; }
int32_t drain_proc_stop(uint32_t pid, int64_t created) { (void)pid; (void)created; return NOT_SUPPORTED; }
uint32_t drain_proc_me(void) { return 0; }
