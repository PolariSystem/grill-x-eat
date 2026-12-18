#pragma once
#include <stdint.h>
#define EXPORT __attribute__((visibility("default")))

typedef struct {
    uint16_t major, minor, patch;
    char name[64];
} ForgePluginInfo;
_Static_assert(sizeof(ForgePluginInfo) == 70, "Forge ABI");

enum { INFO = 1, WARN = 2 };
extern uint32_t forge_mem_getMainTextAddr(void);
extern int forge_input_isDown(uint32_t button);
extern void *forge_singleton_getInstanceByName(const char *name);
extern void forge_log(int level, const char *fmt, ...);
