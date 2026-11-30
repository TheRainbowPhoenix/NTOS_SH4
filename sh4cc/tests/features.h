#ifndef FEATURES_H
#define FEATURES_H
#include <stdint.h>
#include <stddef.h>
struct entry {
    const char *name;
    uint16_t code;
    int (*run)(int);
};
struct pair {
    char tag;
    int value;
    short extra[3];
};
#endif
