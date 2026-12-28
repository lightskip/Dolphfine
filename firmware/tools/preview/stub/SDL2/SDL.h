// Just enough to let LovyanGFX draw into memory on a PC. No window, no real SDL.
#pragma once
#define SDL_h_
struct SDL_Window; struct SDL_Renderer; struct SDL_Texture; struct SDL_mutex;
enum SDL_Keymod { KMOD_NONE }; enum SDL_KeyCode { SDLK_UNKNOWN };
