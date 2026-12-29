#include "chimera_cmd.h"
#include "chimera_tool.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "esp_err.h"
#include "esp_chip_info.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "chimera_version.h"

#define CHIMERA_CMD_MAX_TOKENS 8

static bool has_flag(int argc, char **argv, const char *flag)
{
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], flag) == 0) {
            return true;
        }
    }
    return false;
}

static int cmd_help(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    printf("commands:\n");
    printf("  help                     显示本帮助\n");
    printf("  tools                    列出已注册工具\n");
    printf("  run <tool> [args...]     运行工具（主动类需追加 --authorized）\n");
    printf("  stop <tool>              停止工具\n");
    printf("  status <tool>            查看工具状态\n");
    printf("  info                     打印设备信息（单行 JSON，供上位机探测/解析）\n");
    return 0;
}

static int cmd_info(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    esp_chip_info_t ci;
    esp_chip_info(&ci);
    printf("INFO:{\"name\":\"ChimeraC5\",\"ver\":\"%s\",\"chip\":\"esp32c5\",\"rev\":%u,"
           "\"cores\":%u,\"heap\":%lu,\"min_heap\":%lu,\"up\":%lu}\n",
           CHIMERA_VERSION_FULL, (unsigned)ci.revision, (unsigned)ci.cores,
           (unsigned long)esp_get_free_heap_size(),
           (unsigned long)esp_get_minimum_free_heap_size(),
           (unsigned long)(esp_timer_get_time() / 1000000LL));
    return 0;
}

static int cmd_tools(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    int n = chimera_tool_count();
    if (n == 0) {
        printf("(no tools registered)\n");
        return 0;
    }
    for (int i = 0; i < n; i++) {
        const chimera_tool_t *t = chimera_tool_get(i);
        printf("%-16s cat=%-2d caps=0x%02lx  %s\n", t->name, (int)t->category,
               (unsigned long)t->caps, t->summary != NULL ? t->summary : "");
    }
    return 0;
}

static int cmd_run(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: run <tool> [args...]\n");
        return -1;
    }
    const chimera_tool_t *t = chimera_tool_find(argv[1]);
    if (t == NULL) {
        printf("err: tool not found: %s\n", argv[1]);
        return -1;
    }

    /* 合规闸门：主动测试类工具必须显式确认已获授权 */
    if ((t->caps & CHIMERA_CAP_ACTIVE) != 0 && !has_flag(argc, argv, "--authorized")) {
        printf("refused: '%s' 属于主动测试类工具，仅可用于你拥有或已获书面授权的网络。\n", t->name);
        printf("确认已获授权后，在命令末尾加上 --authorized 重新执行。\n");
        return -1;
    }

    if (t->init != NULL) {
        esp_err_t e = t->init();
        if (e != ESP_OK) {
            printf("err: %s init failed: %s\n", t->name, esp_err_to_name(e));
            return -1;
        }
    }
    esp_err_t e = (t->run != NULL) ? t->run(argc - 2, &argv[2]) : ESP_ERR_NOT_SUPPORTED;
    printf("run %s: %s\n", t->name, esp_err_to_name(e));
    return 0;
}

static int cmd_stop(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: stop <tool>\n");
        return -1;
    }
    const chimera_tool_t *t = chimera_tool_find(argv[1]);
    if (t == NULL) {
        printf("err: tool not found: %s\n", argv[1]);
        return -1;
    }
    esp_err_t e = (t->stop != NULL) ? t->stop() : ESP_ERR_NOT_SUPPORTED;
    printf("stop %s: %s\n", t->name, esp_err_to_name(e));
    return 0;
}

static int cmd_status(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: status <tool>\n");
        return -1;
    }
    const chimera_tool_t *t = chimera_tool_find(argv[1]);
    if (t == NULL) {
        printf("err: tool not found: %s\n", argv[1]);
        return -1;
    }
    char buf[128] = {0};
    if (t->status != NULL) {
        (void)t->status(buf, sizeof(buf));
    }
    printf("%s: %s\n", t->name, buf);
    return 0;
}

esp_err_t chimera_cmd_bus_init(void)
{
    printf("ChimeraC5 command bus ready. Type 'help'.\n");
    return ESP_OK;
}

esp_err_t chimera_cmd_execute(const char *line)
{
    if (line == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    char buf[192];
    strncpy(buf, line, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    char *argv[CHIMERA_CMD_MAX_TOKENS] = {0};
    int argc = 0;
    char *save = NULL;
    for (char *tok = strtok_r(buf, " \t\r\n", &save);
         tok != NULL && argc < CHIMERA_CMD_MAX_TOKENS;
         tok = strtok_r(NULL, " \t\r\n", &save)) {
        argv[argc++] = tok;
    }
    if (argc == 0) {
        return ESP_OK;
    }

    if (strcmp(argv[0], "help") == 0) {
        return cmd_help(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "tools") == 0) {
        return cmd_tools(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "run") == 0) {
        return cmd_run(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "stop") == 0) {
        return cmd_stop(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "status") == 0) {
        return cmd_status(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "info") == 0) {
        return cmd_info(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }

    printf("unknown command: %s (try 'help')\n", argv[0]);
    return ESP_ERR_NOT_FOUND;
}
