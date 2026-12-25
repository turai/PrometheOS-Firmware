#pragma once

// Force-included (rxdk.project.json, compileFlags) when building with the open RXDK toolchain.
// The Microsoft XDK build (PrometheOSXbe.vcproj) never sees this file.
#define RXDK

#include <xtl.h>
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <winsockx.h> // the XDK's xtl.h includes it

#define STBI_NO_SIMD // stb takes this compiler for one that may use SSE2; the console's CPU is a Pentium III
