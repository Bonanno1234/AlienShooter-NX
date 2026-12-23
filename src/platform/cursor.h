#ifndef PLATFORM_CURSOR_H
#define PLATFORM_CURSOR_H

struct SDL_Cursor;

SDL_Cursor* Platform_LoadCursor(const char* p_path);

SDL_Cursor* Platform_DefaultCursor();

void Platform_SetCursor(SDL_Cursor* p_cursor);

void Platform_FreeCursor(SDL_Cursor* p_cursor);

#ifdef __SWITCH__
struct SDL_Surface;
void Platform_SetCursorPos(float p_x, float p_y);
SDL_Surface* Platform_GetActiveCursor(float* p_x, float* p_y, int* p_hotX, int* p_hotY);
#endif

#endif
