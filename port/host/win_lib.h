#pragma once
struct WinReplace { const char* name; void* function; };                          // a function (Windows way of calling) used instead of the one a library asks for by that name
bool win_load(const char* path, const WinReplace* replace = nullptr);             // loads a Windows library; the ones it needs come first
void* win_function(const char* library, const char* name);                        // a library's own function; nullptr: any library's
extern "C" void* win_callable(void* windows_function);                            // makes a Windows function callable from here (whole-number arguments only)
void* win_callable_giving_function(void* windows_function);                       // the same, for one that gives back a Windows function
void* win_for_windows(void* function, int narrow = -1);                           // makes a function of this program callable from Windows code; narrow: its one-byte argument
