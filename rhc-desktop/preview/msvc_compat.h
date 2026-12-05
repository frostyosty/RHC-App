// Force-included by preview.bat when building with Visual Studio's compiler instead of mingw.
// NOMINMAX keeps windows.h's min/max macros out of std::min/std::max, and GDI+'s headers then
// need min/max from somewhere, so they get std's.
#pragma once
#define NOMINMAX
#include <windows.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
