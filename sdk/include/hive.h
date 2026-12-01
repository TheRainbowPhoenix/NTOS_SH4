#pragma once
#include "ntdef.h"
typedef void (*HIVE_CALLBACK)(void *ctx, const char *key, const char *name, const char *value);
void hive_parse(const char *text, ULONG size, HIVE_CALLBACK cb, void *ctx); /* name==0: key header */
int hive_list_contains(const char *commaList, const char *item);
