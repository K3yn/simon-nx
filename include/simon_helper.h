#ifndef simon_helper_H
#define simon_helper_H

extern u32 kDown;
extern u32 kHeld;
extern u32 kUp;
extern u32 KEY_L;

extern u8 contMenuMain;// usada en el menu main para controlar la posicion
extern u8 contMenuModos;// usada en el menu selector level para controlar la seleccion y posicion del nivel
extern int contColorM8;

extern int modoAudio;
extern int t;//variable utilizada para debug
extern int bucleSecuencia;
extern int contSecuencia;
extern int contGameOver;// utilizada en game over
extern int numAleatorio;// numero que se genera para seleccionar el color aleatorio
extern int semaforoAleatorio;// Utilizado para controlar la puesta y retirada del color_on del color correspondiente
extern int contSemaforoSecColores; // Se utiliza para entrar o salir de la secuencia de colores
extern int contSemaforoColorOnOff;// Se utiliza en secuencia de colores para apagar o encender el color
extern int vecesAleatorio;// Contando las veces aleatorias, podemos utilizarla para que vaya rellenando el array cada vez que genera un aleatorio
extern int contadorPlayer;// se utilizara para saber las veces que ha pulsado el jugador cuando este en su secuencia de introduccion de colores
extern int puntos;
extern int aumentaPuntos;
extern int incRand;
extern int vecesSecuencia;

extern char arrayColores[99];
extern char color;
extern char chHighscore0[3];
extern char chHighscore1[3];
extern char chHighscore2[3];
extern char intToCharSound[3];

extern bool semaforo;
extern bool modo_menuMain;
extern bool modo_juego;
extern bool selectorModo;
extern bool game;
extern bool game40;
extern bool game50;
extern bool game80;
extern bool modo_color_random;
extern bool modo_secuencia_colores;
extern bool modo_game_over;
extern bool modo_input_player;
extern bool game_over;
extern bool modo_touch;
extern bool modo_highScores;
extern bool modo_blue;
extern bool generaSaveGameFlag;
extern bool button_back;
extern bool activarBoton;
extern bool custom_wait_touch;
extern bool firstTime;
extern bool firstTimeMSC;
extern bool salir;

void key_touch_player(char);
void loadIniVars();
void playSound(char color);
void turnONcolor(char color);
bool comparaStr (char entrada[],char modelo[]);
void secuenciaColores();
void fcGameOver();
void marcador();
void limpiaArrayColores();
#endif