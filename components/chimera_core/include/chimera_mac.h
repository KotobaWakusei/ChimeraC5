#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 解析 "aa:bb:cc:dd:ee:ff" 为 6 字节 MAC */
static inline bool chimera_mac_parse(const char *s, uint8_t out[6])
{
    if (s == NULL) {
        return false;
    }
    unsigned v[6];
    char tail = 0;
    if (sscanf(s, "%2x:%2x:%2x:%2x:%2x:%2x%c",
               &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &tail) != 6) {
        return false;
    }
    for (int i = 0; i < 6; i++) {
        if (v[i] > 0xff) {
            return false;
        }
        out[i] = (uint8_t)v[i];
    }
    return true;
}

static inline void chimera_mac_fmt(const uint8_t mac[6], char out[18])
{
    snprintf(out, 18, "%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static inline bool chimera_mac_is_broadcast(const uint8_t mac[6])
{
    for (int i = 0; i < 6; i++) {
        if (mac[i] != 0xff) {
            return false;
        }
    }
    return true;
}

#ifdef __cplusplus
}
#endif