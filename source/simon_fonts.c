#include "simon_fonts.h"
#include <stdio.h>

#define MAX_CACHED_FONTS 10

typedef struct {
    int size;
    TTF_Font* font;
} CachedFont;

static CachedFont regularFonts[MAX_CACHED_FONTS];
static int regularCount = 0;

static CachedFont boldFonts[MAX_CACHED_FONTS];
static int boldCount = 0;

static const char* FONT_REGULAR_PATH = "romfs:/resources/fonts/Roboto-Regular.ttf";
static const char* FONT_BOLD_PATH    = "romfs:/resources/fonts/Roboto-Bold.ttf";

static TTF_Font* getCachedFont(int size, bool bold)
{
    CachedFont* cache = bold ? boldFonts : regularFonts;
    int* count = bold ? &boldCount : &regularCount;

    for (int i = 0; i < *count; i++) {
        if (cache[i].size == size) {
            return cache[i].font;
        }
    }

    if (*count < MAX_CACHED_FONTS) {
        const char* path = bold ? FONT_BOLD_PATH : FONT_REGULAR_PATH;
        TTF_Font* font = TTF_OpenFont(path, size);
        if (font) {
            cache[*count].size = size;
            cache[*count].font = font;
            (*count)++;
            return font;
        }
    }

    return NULL;
}

bool initSimonFonts(void)
{
    regularCount = 0;
    boldCount = 0;
    return getCachedFont(25, false) != NULL;
}

void cleanupSimonFonts(void)
{
    for (int i = 0; i < regularCount; i++) {
        if (regularFonts[i].font) {
            TTF_CloseFont(regularFonts[i].font);
            regularFonts[i].font = NULL;
        }
    }
    for (int i = 0; i < boldCount; i++) {
        if (boldFonts[i].font) {
            TTF_CloseFont(boldFonts[i].font);
            boldFonts[i].font = NULL;
        }
    }
    regularCount = 0;
    boldCount = 0;
}

static void renderSimonTextInternal(
    SDL_Renderer* renderer,
    const char* text,
    int x,
    int y,
    int size,
    SDL_Color color,
    bool bold,
    bool centered,
    bool rightAligned,
    int rightX
)
{
    if (!renderer || !text)
        return;

    TTF_Font* font = getCachedFont(size, bold);
    if (!font)
        return;

    SDL_Surface* surface = TTF_RenderUTF8_Blended(font, text, color);
    if (!surface)
        return;

    if (centered)
    {
        int screenWidth, screenHeight;
        if (SDL_GetRendererOutputSize(renderer, &screenWidth, &screenHeight) == 0)
        {
            x = (screenWidth - surface->w) / 2;
        }
        else
        {
            x = (1280 - surface->w) / 2;
        }
    }
    else if (rightAligned)
    {
        x = rightX - surface->w;
    }

    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    if (texture)
    {
        SDL_Rect destination = { x, y, surface->w, surface->h };
        SDL_RenderCopy(renderer, texture, NULL, &destination);
        SDL_DestroyTexture(texture);
    }

    SDL_FreeSurface(surface);
}

// --- Funciones Regular ---
void drawSimonTextRegular(SDL_Renderer* renderer, const char* text, int x, int y, int size, SDL_Color color)
{
    renderSimonTextInternal(renderer, text, x, y, size, color, false, false, false, 0);
}

void drawSimonTextRegularCentered(SDL_Renderer* renderer, const char* text, int y, int size, SDL_Color color)
{
    renderSimonTextInternal(renderer, text, 0, y, size, color, false, true, false, 0);
}

void drawSimonTextRegularRightAligned(SDL_Renderer* renderer, const char* text, int rightX, int y, int size, SDL_Color color)
{
    renderSimonTextInternal(renderer, text, 0, y, size, color, false, false, true, rightX);
}

// --- Funciones Bold ---
void drawSimonTextBold(SDL_Renderer* renderer, const char* text, int x, int y, int size, SDL_Color color)
{
    renderSimonTextInternal(renderer, text, x, y, size, color, true, false, false, 0);
}

void drawSimonTextBoldCentered(SDL_Renderer* renderer, const char* text, int y, int size, SDL_Color color)
{
    renderSimonTextInternal(renderer, text, 0, y, size, color, true, true, false, 0);
}

void drawSimonTextBoldRightAligned(SDL_Renderer* renderer, const char* text, int rightX, int y, int size, SDL_Color color)
{
    renderSimonTextInternal(renderer, text, 0, y, size, color, true, false, true, rightX);
}