// The app family hides _popen and _pclose (lua's io.popen), but the CRT still has them.
// liolib.c calls them from luaconf.h's Windows branch; this header puts the two back.
#pragma once
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

FILE* __cdecl _popen(const char* command, const char* mode);
int __cdecl _pclose(FILE* stream);

#ifdef __cplusplus
}
#endif
