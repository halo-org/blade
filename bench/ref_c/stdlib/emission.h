#ifndef STDLIB_EMISSION_H
#define STDLIB_EMISSION_H

#include "reference.h"

/* Append one ASCII number or string to a JSON array, including the comma. */
size_t array_item(uint8_t *dst, size_t room, int comma, int numeric, const char *raw);

#endif
