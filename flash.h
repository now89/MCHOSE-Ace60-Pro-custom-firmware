#pragma once
#include <stdint.h>
int flash_save(const void *data, uint32_t len);       // returns 1 if the data reads back correctly
const void *flash_data(void);
