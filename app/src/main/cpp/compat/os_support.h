// The rnnoise 0.2 release tarball omits this header, which vec_neon.h includes.
#pragma once
#include <string.h>
#define OPUS_CLEAR(dst, n) (memset((dst), 0, (n) * sizeof(*(dst))))
