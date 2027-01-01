#ifndef FM_URI_H
#define FM_URI_H

#include <stddef.h>

/* percent-encodes a path; out needs strlen(s) * 3 + 1 bytes; returns the length */
size_t uri_encode(const char *s, char *out);
/* decodes len bytes of s into out (n > 0); returns the length */
size_t uri_decode(const char *s, size_t len, char *out, size_t n);
#endif
