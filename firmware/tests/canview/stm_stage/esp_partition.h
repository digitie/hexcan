#pragma once
#include <stdint.h>
#include <stddef.h>
typedef struct { size_t size, erase_size; } esp_partition_t;
typedef unsigned esp_partition_mmap_handle_t;
enum { ESP_OK = 0, ESP_PARTITION_TYPE_DATA = 1, ESP_PARTITION_MMAP_DATA = 2 };
const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *name);
int esp_partition_read(const esp_partition_t *, size_t off, void *data, size_t size);
int esp_partition_write(const esp_partition_t *, size_t off, const void *data, size_t size);
int esp_partition_erase_range(const esp_partition_t *, size_t off, size_t size);
int esp_partition_mmap(const esp_partition_t *, size_t off, size_t size, int mode, const void **data,
                       esp_partition_mmap_handle_t *handle);
void esp_partition_munmap(esp_partition_mmap_handle_t);
