#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_ttf.h>
#include "SDL_helper.h"
#include "simon_helper.h"

u32 kDown = false;
u32 kHeld = false;
u32 kUp = false;;
u32 KEY_L = false;

int modoAudio = 0;
int t = 0;//variable utilizada para debug
int bucleSecuencia = 0;
int contSecuencia = 0;
int contGameOver = 0;// utilizada en game over
int numAleatorio = 0;// numero que se genera para seleccionar el color aleatorio
int semaforoAleatorio = 0;// Utilizado para controlar la puesta y retirada del color_on del color correspondiente
int contSemaforoSecColores = 0; // Se utiliza para entrar o salir de la secuencia de colores
int contSemaforoColorOnOff = 0;// Se utiliza en secuencia de colores para apagar o encender el color
int vecesAleatorio = 0;// Contando las veces aleatorias, podemos utilizarla para que vaya rellenando el array cada vez que genera un aleatorio
int contadorPlayer = 0;// se utilizara para saber las veces que ha pulsado el jugador cuando este en su secuencia de introduccion de colores
int puntos = 0;
int aumentaPuntos = 0;
int incRand = 0;
int vecesSecuencia = 0;

char arrayColores[99];
char color;
char chHighscore0[3];
char chHighscore1[3];
char chHighscore2[3];
char intToCharSound[3];

bool semaforo = false;
bool modo_menuMain = false;
bool modo_juego = false;
bool selectorModo = false;
bool game = false;
bool game40 = false;
bool game50 = false;
bool game80 = false;
bool modo_color_random = false;
bool modo_secuencia_colores = false;
bool modo_game_over = false;
bool modo_input_player = false;
bool game_over = false;
bool modo_touch = false;
bool modo_highScores = false;
bool modo_blue = false;
bool generaSaveGameFlag = false;
bool button_back = false;
bool activarBoton = false;
bool custom_wait_touch = false;
bool firstTime = false;
bool firstTimeMSC = false;
bool salir = false;

void loadIniVars(){
	contMenuMain=4;
	contMenuModos=3;
	contColorM8=-1;
	numAleatorio=0;
	contSemaforoSecColores=0;
	contSemaforoColorOnOff=0;
	contGameOver=0;
	t=0;// utilizada para debug
	semaforoAleatorio=0;
	vecesSecuencia=0;
	vecesAleatorio=0;
	contadorPlayer=0;
	incRand=0;
	modoAudio=0;
	puntos=0;
	aumentaPuntos=1;
	contSecuencia=0;
	bucleSecuencia=0;
	vecesSecuencia=0;
	//Modos 
	modo_menuMain=true;
	game=false;
	game40=false;
	game50=false;
	game80=false;
	modo_secuencia_colores=false;
	modo_touch=false;
	modo_color_random=false;
	modo_game_over=false;
	game_over=false;
	custom_wait_touch=true;
	modo_blue=false;
	button_back=false;
	activarBoton=false;
	firstTime=true;
	firstTimeMSC=true;
	generaSaveGameFlag=false;
	modo_input_player=false;
	salir=false;
	semaforo=true;	
}

void key_touch_player(char color)
{
	if(arrayColores[contadorPlayer]==color){
		// Cada color acertado suma un punto, aunque la secuencia no se complete.
		puntos++;

		if(contadorPlayer==strlen(arrayColores)-1){
			modo_secuencia_colores=true;
			modo_input_player=false;
			modo_touch=true;
			firstTimeMSC=true;
		}
		contadorPlayer++;
	}
	else{
		playSound('X');
		modo_game_over=true;
	}
}

void playSound(char color){
	static const char *color_sound;
	if(modoAudio==4 || modoAudio==5)
	{
		switch(color)
		{
			case 'G':
				color_sound = "romfs:/resources/audio/touch colors/00.mp3";
				break;
			case 'R':
				color_sound = "romfs:/resources/audio/touch colors/03.mp3";
				break;				
			case 'B':
				color_sound = "romfs:/resources/audio/touch colors/06.mp3";
				break;
			case 'Y':
				color_sound = "romfs:/resources/audio/touch colors/09.mp3";
				break;
			case 'P':
				color_sound = "romfs:/resources/audio/touch colors/12.mp3";
				break;
			default:
			break;	
		}
	}
	else if(modoAudio==8)
	{
		switch(color)
		{
			case '0':
			case 'G':
				color_sound = "romfs:/resources/audio/touch colors/00.mp3";
				break;
			case '1':	
			case 'Y':
				color_sound = "romfs:/resources/audio/touch colors/02.mp3";
				break;
			case '2':	
			case 'O':
				color_sound = "romfs:/resources/audio/touch colors/04.mp3";
				break;
			case '3':	
			case 'R':
				color_sound = "romfs:/resources/audio/touch colors/06.mp3";
				break;
			case '4':			
			case 'V':
				color_sound = "romfs:/resources/audio/touch colors/08.mp3";
				break;
			case '5':				
			case 'P':
				color_sound = "romfs:/resources/audio/touch colors/10.mp3";
				break;
			case '6':	
			case 'B':
				color_sound = "romfs:/resources/audio/touch colors/12.mp3";
				break;
			case '7':	
			case 'C':
				color_sound = "romfs:/resources/audio/touch colors/14.mp3";
				break;				
			default:
			break;	
		}
	}
	switch(color)
	{
		case 'X':
			color_sound = "romfs:/resources/audio/game/game_over.mp3";
			break;
		case 'N':
			color_sound = "romfs:/resources/audio/sfx/navigate.mp3";
			break;
		case 'A':
			color_sound = "romfs:/resources/audio/sfx/push.mp3";
			break;
		case 'S':
			color_sound = "romfs:/resources/audio/game/start_game.mp3";
			break;				
		default:
			break;
	}
    Mix_OpenAudio(44100, AUDIO_S16SYS, 2, 1280);
    Mix_Music *music = Mix_LoadMUS(color_sound);
	Mix_PlayMusic(music, 1); // Suena el sonido y luego displayea el color	
	if(color=='X')
	{
		SDL_Delay(1000);
	}
	else if(color=='S')
	{
		SDL_Delay(2000);
	}
	else if(color=='N')
	{
		SDL_Delay(100);
	}
	else if(color=='A')
	{
		SDL_Delay(400);
	}
	else if(modoAudio==4 || modoAudio==5 || modoAudio==8)
	{
		SDL_Delay(250);
	}	
	// hacemos la pausa para que suene la musica
    Mix_FreeMusic(music);
}
void turnONcolor(char color){
	
	switch(color){
		case 'G':
			renderTexture(colorM4_on[0].texture, renderer, 0, 0, 415, 35, 437, 202);//green
			break;
		case 'R':
			renderTexture(colorM4_on[1].texture, renderer, 0, 0, 765, 145, 201, 436);//red
			break;
		case 'Y':
			renderTexture(colorM4_on[2].texture, renderer, 0, 0, 302, 145, 201, 436);//Yellow
			break;
		case 'B':
			renderTexture(colorM4_on[3].texture, renderer, 0, 0, 415, 493, 437, 202);//blue
			break;
		default:
			break;	
	}
}
bool comparaStr (char entrada[],char modelo[]){
int ind = 0;

while (entrada[ind]!='\0' && modelo[ind]!='\0' && entrada[ind] == modelo[ind]) ind++;

if (entrada[ind]!='\0' || modelo[ind]!='\0')
   return false;

return true;
}
void secuenciaColores(){
// Secuencia de colores. El contador va de 0 a 3 y se resetea
	if(semaforo)
	{	if(bucleSecuencia%2==0)
		{
			if(contSecuencia==0)
			{
				color='G';
			}
			else if(contSecuencia==1)
			{
				color='R';
			}
			else if(contSecuencia==2)
			{
				color='B';
			}
			else if(contSecuencia==3)
			{
				color='Y';
			}

			if(bucleSecuencia==10)
			{
				bucleSecuencia=0;
			}
			contSecuencia++;
		}else{color=' ';}
		
	}
	bucleSecuencia++;
	if(contSecuencia==20)
	{
		semaforo=false;
	}
}
void fcGameOver(){

	modo_color_random=false;
	modo_menuMain=true;
	modo_juego=false;
	modo_touch=false;
	modo_game_over=false;
	game_over=false;
	firstTime=true;
	firstTimeMSC=true;
	game=false;
	game40=false;
	game50=false;
	modo_secuencia_colores=false;
	custom_wait_touch=true;
	modo_input_player=false;
	semaforo=true;
	
	vecesAleatorio=0;
	contadorPlayer=0;
	contSemaforoColorOnOff=0;
	semaforoAleatorio=0;
	contGameOver=0;
	puntos=0;
}
void marcador(){
		char cadena[3];
		int digito1;
		int digito0;
		if(puntos<10){
			renderTexture(numerosColoresTxt.texture, renderer, 0, 0, 1020, 50, 100, 100);//0
			renderTexture(numerosColoresTxt.texture, renderer, 0+puntos*95, 0, 1120, 50, 95, 100);//
		}else{
			itoa(puntos, cadena, 10);
			digito0=cadena[1]-48;
			digito1=cadena[0]-48;
			renderTexture(numerosColoresTxt.texture, renderer, 0+digito0*95, 0, 1120, 50, 95, 100);//
			renderTexture(numerosColoresTxt.texture, renderer, 0+digito1*95, 0, 1020, 50, 95, 100);//
		}
}
void limpiaArrayColores(){				
	for (t=0;t<99;t++){
		arrayColores[t]='\0';	
	}
}				