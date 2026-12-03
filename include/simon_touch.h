#ifndef simon_touch_H
#define simon_touch_H

#include <switch.h>  // Incluye la cabecera para definir touchPosition

// Declaración de variables

extern u16 green[4];
extern u16 red[4];
extern u16 yellow[4];
extern u16 blue[4];
extern u16 pink[4];
extern u16 orange[4];
extern u16 violet[4];
extern u16 cyan[4];

// Suponiendo que touchPosition está definido como:

typedef struct {
    int x;  // Coordenada X
    int y;  // Coordenada Y
} touchPosition;

touchPosition extern Stylus;

// Declaración de funciones
bool inBox(touchPosition touch, int x1, int y1, int x2, int y2);
void load_vars_touch_colors(int modo);

#endif // simon_touch_H
