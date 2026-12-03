#ifndef SIMON_FONTS_H
#define SIMON_FONTS_H

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <stdbool.h>

bool initSimonFonts(void);
void cleanupSimonFonts(void);

// Fuente Regular (Normal)
void drawSimonTextRegular(SDL_Renderer* renderer, const char* text, int x, int y, int size, SDL_Color color);
void drawSimonTextRegularCentered(SDL_Renderer* renderer, const char* text, int y, int size, SDL_Color color);
void drawSimonTextRegularRightAligned(SDL_Renderer* renderer, const char* text, int rightX, int y, int size, SDL_Color color);

// Fuente Bold (Negrita)
void drawSimonTextBold(SDL_Renderer* renderer, const char* text, int x, int y, int size, SDL_Color color);
void drawSimonTextBoldCentered(SDL_Renderer* renderer, const char* text, int y, int size, SDL_Color color);
void drawSimonTextBoldRightAligned(SDL_Renderer* renderer, const char* text, int rightX, int y, int size, SDL_Color color);

#endif