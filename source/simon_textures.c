#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>
#include "SDL_Helper.h"
#include "simon_textures.h"

void load_textures(void){
	
	//FONDOS
	
	surface = IMG_Load("romfs:/resources/images/menu/BG_SQUARE.png");
	bgSquare.texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/game/backgrounds/BG_CIRCLE.png");
	bgCircle.texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/game/backgrounds/BG_CIRCLE.png");
	bgCircle.texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);	
	// user icon

	/**surface = IMG_Load("romfs:/resources/icon_frame.png");
	iconframe.texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);**/
	
	// Numeros de colores
	surface = IMG_Load("romfs:/resources/images/numeros/NUMBERS_SET.png");
	numerosColoresTxt.texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);	
	
	// Joycon
	surface = IMG_Load("romfs:/resources/images/game/JOYCON.png");
	joyconTxt.texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);	
	
	// Loop
	surface = IMG_Load("romfs:/resources/images/game/LOOP.png");
	loop.texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);	

	// Colores  M3 ON 

	surface = IMG_Load("romfs:/resources/images/colores/colors_m3/green-on.png");
	colorM3_on[0].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m3/red-on.png");
	colorM3_on[1].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m3/blue-on.png");
	colorM3_on[2].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);

	// Colores M3 OFF

	surface = IMG_Load("romfs:/resources/images/colores/colors_m3/green-off.png");
	colorM3_off[0].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m3/red-off.png");
	colorM3_off[1].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m3/blue-off.png");
	colorM3_off[2].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	// Colores  M4 ON 
		// Fondo modo m4
	surface = IMG_Load("romfs:/resources/images/game/backgrounds/back_colors_m4.png");
	back_colors_m4.texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m4/green-on.png");
	colorM4_on[0].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m4/red-on.png");
	colorM4_on[1].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m4/yellow-on.png");
	colorM4_on[2].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m4/blue-on.png");
	colorM4_on[3].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	// Colores M4 OFF

	surface = IMG_Load("romfs:/resources/images/colores/colors_m4/green-off.png");
	colorM4_off[0].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m4/red-off.png");
	colorM4_off[1].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m4/yellow-off.png");
	colorM4_off[2].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m4/blue-off.png");
	colorM4_off[3].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);	
	
	// Colores  M5 ON 
		// Fondo modo m5
	surface = IMG_Load("romfs:/resources/images/game/backgrounds/back_colors_m5.png");
	back_colors_m5.texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);	

	surface = IMG_Load("romfs:/resources/images/colores/colors_m5/green-on.png");
	colorM5_on[0].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m5/red-on.png");
	colorM5_on[1].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m5/yellow-on.png");
	colorM5_on[2].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m5/blue-on.png");
	colorM5_on[3].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m5/pink-on.png");
	colorM5_on[4].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	

	
	// Colores M5 OFF

	surface = IMG_Load("romfs:/resources/images/colores/colors_m5/green-off.png");
	colorM5_off[0].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m5/red-off.png");
	colorM5_off[1].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m5/yellow-off.png");
	colorM5_off[2].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m5/blue-off.png");
	colorM5_off[3].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m5/pink-off.png");
	colorM5_off[4].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	// Colores  M8 ON 
		// Fondo modo m8
	surface = IMG_Load("romfs:/resources/images/game/backgrounds/back_colors_m8.png");
	back_colors_m8.texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);	
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/green-on.png");
	colorM8_on[0].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/yellow-on.png");
	colorM8_on[1].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/orange-on.png");
	colorM8_on[2].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/red-on.png");
	colorM8_on[3].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/violet-on.png");
	colorM8_on[4].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);	

	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/pink-on.png");
	colorM8_on[5].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);

	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/blue-on.png");
	colorM8_on[6].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/cyan-on.png");
	colorM8_on[7].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);	
	
	// Colores M8 OFF

	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/green-off.png");
	colorM8_off[0].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/yellow-off.png");
	colorM8_off[1].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/orange-off.png");
	colorM8_off[2].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/red-off.png");
	colorM8_off[3].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/violet-off.png");
	colorM8_off[4].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);	

	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/pink-off.png");
	colorM8_off[5].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);

	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/blue-off.png");
	colorM8_off[6].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);
	
	surface = IMG_Load("romfs:/resources/images/colores/colors_m8/cyan-off.png");
	colorM8_off[7].texture = SDL_CreateTextureFromSurface(renderer, surface);
	SDL_FreeSurface(surface);	
	
}

void free_textures(void) {
    // Fondos e iconos generales
    if (bgSquare.texture) { SDL_DestroyTexture(bgSquare.texture); bgSquare.texture = NULL; }
    if (bgCircle.texture) { SDL_DestroyTexture(bgCircle.texture); bgCircle.texture = NULL; }
    if (iconframe.texture) { SDL_DestroyTexture(iconframe.texture); iconframe.texture = NULL; }
    if (numerosColoresTxt.texture) { SDL_DestroyTexture(numerosColoresTxt.texture); numerosColoresTxt.texture = NULL; }
    if (joyconTxt.texture) { SDL_DestroyTexture(joyconTxt.texture); joyconTxt.texture = NULL; }
    if (loop.texture) { SDL_DestroyTexture(loop.texture); loop.texture = NULL; }
	// Fondos en el juego
		// Modo de juego 40
		if (back_colors_m4.texture) { SDL_DestroyTexture(back_colors_m4.texture); back_colors_m4.texture = NULL; }
		// Modo de juego 50
		if (back_colors_m5.texture) { SDL_DestroyTexture(back_colors_m5.texture); back_colors_m5.texture = NULL; }
		// Modo de juego 80
		if (back_colors_m8.texture) { SDL_DestroyTexture(back_colors_m8.texture); back_colors_m8.texture = NULL; }
		
    // Colores M3 ON (3 elementos)
    for (int i = 0; i < 3; i++) {
        if (colorM3_on[i].texture) {
            SDL_DestroyTexture(colorM3_on[i].texture);
            colorM3_on[i].texture = NULL;
        }
    }
    // Colores M3 OFF (3 elementos)
    for (int i = 0; i < 3; i++) {
        if (colorM3_off[i].texture) {
            SDL_DestroyTexture(colorM3_off[i].texture);
            colorM3_off[i].texture = NULL;
        }
    }

    // Colores M4 ON (4 elementos)
    for (int i = 0; i < 4; i++) {
        if (colorM4_on[i].texture) {
            SDL_DestroyTexture(colorM4_on[i].texture);
            colorM4_on[i].texture = NULL;
        }
    }
    // Colores M4 OFF (4 elementos)
    for (int i = 0; i < 4; i++) {
        if (colorM4_off[i].texture) {
            SDL_DestroyTexture(colorM4_off[i].texture);
            colorM4_off[i].texture = NULL;
        }
    }

    // Colores M5 ON (5 elementos)
    for (int i = 0; i < 5; i++) {
        if (colorM5_on[i].texture) {
            SDL_DestroyTexture(colorM5_on[i].texture);
            colorM5_on[i].texture = NULL;
        }
    }
    // Colores M5 OFF (5 elementos)
    for (int i = 0; i < 5; i++) {
        if (colorM5_off[i].texture) {
            SDL_DestroyTexture(colorM5_off[i].texture);
            colorM5_off[i].texture = NULL;
        }
    }

    // Colores M8 ON (8 elementos)
    for (int i = 0; i < 8; i++) {
        if (colorM8_on[i].texture) {
            SDL_DestroyTexture(colorM8_on[i].texture);
            colorM8_on[i].texture = NULL;
        }
    }
    // Colores M8 OFF (8 elementos)
    for (int i = 0; i < 8; i++) {
        if (colorM8_off[i].texture) {
            SDL_DestroyTexture(colorM8_off[i].texture);
            colorM8_off[i].texture = NULL;
        }
    }
}