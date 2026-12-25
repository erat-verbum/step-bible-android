#ifndef STEP_JAR_READER_H
#define STEP_JAR_READER_H

#include <stdint.h>

/* Find and read a class file from a JAR/ZIP archive.
 * Returns malloc'd buffer with class bytes, sets *out_len.
 * Returns NULL on failure. Caller must free the result. */
uint8_t *jar_read_class(const char *jar_path, const char *class_name, uint32_t *out_len);

#endif
