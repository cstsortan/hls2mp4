#ifndef HTTP_H
#define HTTP_H

#include <stddef.h>
#include <stdint.h>

int http_get_memory(const char *url, uint8_t **out_data, size_t *out_size, int timeout_ms);
int http_get_file(const char *url, const char *path, int timeout_ms);

#endif /* HTTP_H */
