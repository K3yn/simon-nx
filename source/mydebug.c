#include "mydebug.h"
#include <SDL2/SDL_ttf.h>
#include "SDL_helper.h"
#include "simon_textures.h"
#include "simon_fonts.h"

void displayDebugVisual(SDL_Renderer *renderer)
{
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    renderTexture(back_colors_m8.texture, renderer, 0, 0, 285, 20, 696, 696);

    renderTexture(colorM8_on[0].texture, renderer, 0, 0, 410, 35, 204, 202);
    renderTexture(colorM8_on[1].texture, renderer, 0, 0, 645, 35, 204, 202);
    renderTexture(colorM8_on[2].texture, renderer, 0, 0, 760, 145, 202, 204);
    renderTexture(colorM8_on[3].texture, renderer, 0, 0, 760, 380, 204, 202);
    renderTexture(colorM8_on[4].texture, renderer, 0, 0, 645, 495, 204, 202);
    renderTexture(colorM8_on[5].texture, renderer, 0, 0, 410, 495, 204, 202);
    renderTexture(colorM8_on[6].texture, renderer, 0, 0, 300, 380, 204, 204);
    renderTexture(colorM8_on[7].texture, renderer, 0, 0, 300, 145, 204, 202);

    drawSimonTextRegular(renderer, "DEBUG VISUAL - MODO 8 COLORES", 25, 25, 35, WHITE);
    drawSimonTextRegular(renderer, "Pulsa B o Y para volver al menu", 25, 730, 25, WHITE);

    SDL_RenderPresent(renderer);
}
// Numeros de colores
//renderTexture(numerosColoresTxt.texture, renderer, 0, 0, 650, 280, 50, 45);//0
//renderTexture(numerosColoresTxt.texture, renderer, 45, 0, 690, 280, 50, 45);//1
//renderTexture(numerosColoresTxt.texture, renderer, 90, 0, 730, 280, 50, 45);//2

//renderTexture(numerosColoresTxt.texture, renderer, 135, 0, 650, 340, 50, 45);//3
//renderTexture(numerosColoresTxt.texture, renderer, 180, 0, 690, 340, 50, 45);//4
//renderTexture(numerosColoresTxt.texture, renderer, 0, 50, 730, 340, 50, 45);//5

//renderTexture(numerosColoresTxt.texture, renderer, 45, 50, 650, 400, 50, 45);//6
//renderTexture(numerosColoresTxt.texture, renderer, 90, 50, 690, 400, 50, 45);//7
//renderTexture(numerosColoresTxt.texture, renderer, 135, 50, 730, 400, 50, 45);//8