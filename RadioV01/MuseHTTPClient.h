#pragma once

// Bell also provides HTTPClient.h. Use the Arduino library explicitly.
#if __has_include(<HTTPClient/src/HTTPClient.h>)
#include <HTTPClient/src/HTTPClient.h>
#else
#include <HTTPClient.h>
#endif
