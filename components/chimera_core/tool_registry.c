#include "chimera_tool.h"

#include <string.h>
#include "esp_err.h"

/* 必须 >= main/chimera_main.c 里注册的工具总数（v0.9.0 为 17 个，留出余量） */
#define CHIMERA_MAX_TOOLS 32

static const chimera_tool_t *s_tools[CHIMERA_MAX_TOOLS];
static int s_count = 0;

esp_err_t chimera_tool_register(const chimera_tool_t *tool)
{
    if (tool == NULL || tool->name == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_count >= CHIMERA_MAX_TOOLS) {
        return ESP_ERR_NO_MEM;
    }
    for (int i = 0; i < s_count; i++) {
        if (strcmp(s_tools[i]->name, tool->name) == 0) {
            return ESP_ERR_INVALID_STATE; /* 重复注册 */
        }
    }
    s_tools[s_count++] = tool;
    return ESP_OK;
}

const chimera_tool_t *chimera_tool_find(const char *name)
{
    if (name == NULL) {
        return NULL;
    }
    for (int i = 0; i < s_count; i++) {
        if (strcmp(s_tools[i]->name, name) == 0) {
            return s_tools[i];
        }
    }
    return NULL;
}

int chimera_tool_count(void)
{
    return s_count;
}

const chimera_tool_t *chimera_tool_get(int index)
{
    if (index < 0 || index >= s_count) {
        return NULL;
    }
    return s_tools[index];
}
