#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool hexcan_stm_sha256(const uint8_t *bytes, size_t size, uint8_t hash[32]);
bool hexcan_stm_verify_digest(const uint8_t key[64], const uint8_t digest[32], const uint8_t signature[64]);
