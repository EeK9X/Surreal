// The one place Surreal's version is set. Used by the code (common.h), the exe's file properties (res/surreal.rc)
// and the packaging script (tools/package.sh).
#pragma once
#define SURREAL_VER_MAJOR 1
#define SURREAL_VER_MINOR 13
#define SURREAL_VER_PATCH 0
#define SURREAL_VER_STR2(a, b, c) #a "." #b "." #c
#define SURREAL_VER_STR(a, b, c) SURREAL_VER_STR2(a, b, c)
#define SURREAL_VERSION_A SURREAL_VER_STR(SURREAL_VER_MAJOR, SURREAL_VER_MINOR, SURREAL_VER_PATCH)
#define SURREAL_VER_WIDE2(s) L##s
#define SURREAL_VER_WIDE(s) SURREAL_VER_WIDE2(s)
#define SURREAL_VERSION SURREAL_VER_WIDE(SURREAL_VERSION_A)
#define SURREAL_REPO L"EeK9X/Surreal"   // the GitHub repository updates come from (its builds branch)
