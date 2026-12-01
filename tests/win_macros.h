// tests/win_macros.h - the Windows macros that have broken our build (windows.h comes in through
// Geode's precompiled header). CI compiles the simulator with this force-included so a name like
// `far` or `near` fails on Linux too, before it reaches the Windows build.
#define far
#define near
#define FAR
#define NEAR
#define small char
#define hyper __int64
#define interface struct
#define IN
#define OUT
#define OPTIONAL
#define CONST const
#define VOID void
#define PASCAL
#define pascal
#define cdecl
#define CALLBACK
#define WINAPI
#define ERROR 0
#define TRANSPARENT 1
#define OPAQUE 2
#define RELATIVE 2
#define ABSOLUTE 1
#define DELETE (0x00010000L)
#define BOOL int
#define TRUE 1
#define FALSE 0
#define MAX_PATH 260
#define NO_ERROR 0
#define IGNORE 0
#define INFINITE 0xFFFFFFFF
#define CREATE_NEW 1
#define ALTERNATE 1
#define WINDING 2
#define RGB(r,g,b) 0
#define GetObject GetObjectW
#define CreateEvent CreateEventW
#define DrawText DrawTextW
#define SendMessage SendMessageW
#define LoadImage LoadImageW
#define GetMessage GetMessageW
#define PostMessage PostMessageW
#define CreateWindow CreateWindowW
#define GetCurrentTime() 0
#define Yield()
#define DIFFERENCE 11
#define STRICT 1
#define MOD_LEFT 0x8000
#define MOD_RIGHT 0x4000
#define BLACKNESS 0x42
#define TIME_ZONE_ID_INVALID 0
#define PURE
#define THIS void
#define OVERFLOW 3
#define UNDERFLOW 4
#define DOMAIN 1
