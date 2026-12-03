#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <sys/types.h>
#include <switch.h>
#include <errno.h>
#include <time.h>
#include <sys/stat.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_events.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>

#include "mydebug.h"
#include "SDL_helper.h"
#include "simon_touch.h"
#include "simon_helper.h"
#include "simon_savegame.h"
#include "simon_textures.h"
#include "simon_acc.h"
#include "simon_fonts.h"


// 1 = Debug activado | 0 = Debug desactivado
#define ENABLE_DEBUG_VISUAL 0
// Macro de compatibilidad para el evento táctil unificado
#define KEY_TOUCH (1U << 30)

//  Intervalo en Easy, Medium y Hard.
#define COLOR_DISPLAY_INTERVAL 50
#define COLOR_DISPLAY_FRAMES ((COLOR_DISPLAY_INTERVAL + 15) / 16)

SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;
SDL_Surface *surface = NULL;
SDL_Texture *texture = NULL;
SDL_Event event;

u64 posicionX;
u64 posicionY;

int playerColorFrames = 0; // Fotogramas restantes con el color del jugador encendido
int contColorM4 = -1;     // Contador para Easy (4 colores)
int contColorM5 = -1;     // Contador para Medium (5 colores), inicializado en -1 para que no marque nada por defecto
u32 lastInputTick = 0;    // Temporizador para controlar la velocidad de cambio de color

// Contador por fotogramas para las pausas y colores de la secuencia de la máquina.
static int secuenciaColorFrames = 0;
static u32 gameOverStartTick = 0;
static bool gameOverTimerStarted = false;

#if ENABLE_DEBUG_VISUAL
static bool modo_debugPantalla = false; // Pantalla de prueba visual accesible desde el menu
#endif

static int selectedScoreMode = 0; // 0=Easy/game40, 1=Medium/game50, 2=Hard/game80
static int selectedScoreItem = 0; // 0=Easy, 1=Medium, 2=Hard, 3=Back
bool modo_confirmar_salida = false; // Bandera para el menú de confirmación de salida
bool cerrar_aplicacion = false;     // Bandera para cerrar la app desde el menú principal con '-' o EXIT

// Textura del avatar de la cuenta Nintendo Switch.
static SDL_Texture *userAvatarTexture = NULL;

static void loadUserAvatarTexture(void);

// Selector de perfiles propio para Applet Mode. La consola admite hasta
// ocho usuarios locales.
#define SIMON_MAX_USERS 8
static bool userSelectorActive = false;
static AccountUid appletUsers[SIMON_MAX_USERS];
static char appletUserNames[SIMON_MAX_USERS][0x21];
static SDL_Texture *appletUserAvatars[SIMON_MAX_USERS] = { NULL };
static s32 appletUserCount = 0;
static s32 appletUserSelection = 0;

static SDL_Texture *createUserAvatarTexture(void)
{
    if (userIconJpeg == NULL || userIconJpegSize == 0 ||
        userIconJpegSize > 0x7FFFFFFF)
        return NULL;

    SDL_RWops *avatarRW = SDL_RWFromConstMem(userIconJpeg, (int)userIconJpegSize);
    if (avatarRW == NULL)
        return NULL;

    SDL_Surface *avatarSurface = IMG_Load_RW(avatarRW, 1);
    if (avatarSurface == NULL)
        return NULL;

    SDL_Texture *avatar = SDL_CreateTextureFromSurface(renderer, avatarSurface);
    SDL_FreeSurface(avatarSurface);
    return avatar;
}

static void cleanupAppletUserAvatars(void)
{
    for (s32 i = 0; i < SIMON_MAX_USERS; i++) {
        if (appletUserAvatars[i] != NULL) {
            SDL_DestroyTexture(appletUserAvatars[i]);
            appletUserAvatars[i] = NULL;
        }
    }
}

static void loadSelectedUserAvatar(void)
{
    if (userAvatarTexture != NULL) {
        SDL_DestroyTexture(userAvatarTexture);
        userAvatarTexture = NULL;
    }

    loadUserAvatarTexture();
}

// Prepara la cuenta sin alterar el flujo que ya funciona en Application Mode.
static void initializeSimonUser(void)
{
    bool appletMode = (appletGetAppletType() == AppletType_LibraryApplet);

    if (!appletMode) {
        if (getUserInfo())
            loadUserAvatarTexture();
        return;
    }

    s32 totalUsers = 0;
    memset(appletUsers, 0, sizeof(appletUsers));
    memset(appletUserNames, 0, sizeof(appletUserNames));

    if (getUserList(appletUsers, SIMON_MAX_USERS, &totalUsers)) {
        if (totalUsers > 1) {
            appletUserCount = totalUsers;
            appletUserSelection = 0;

            cleanupAppletUserAvatars();
            for (s32 i = 0; i < appletUserCount; i++) {
                if (getUserInfoForUid(&appletUsers[i])) {
                    snprintf(appletUserNames[i], sizeof(appletUserNames[i]),
                             "%s", username[0] != '\0' ? username : "Usuario");
                    appletUserAvatars[i] = createUserAvatarTexture();
                } else {
                    snprintf(appletUserNames[i], sizeof(appletUserNames[i]),
                             "Perfil %d", (int)(i + 1));
                }
                if (appletUserNames[i][0] == '\0')
                    snprintf(appletUserNames[i], sizeof(appletUserNames[i]),
                             "Perfil %d", (int)(i + 1));
            }
            freeUserInfo();
            errorAccount[0] = '\0';
            userSelectorActive = true;
            return;
        }

        if (totalUsers == 1) {
            if (getUserInfoForUid(&appletUsers[0]))
                loadUserAvatarTexture();
            return;
        }
    }

    // Si la enumeracion no esta disponible, conservamos el mecanismo anterior.
    if (getUserInfo())
        loadUserAvatarTexture();
}

static void processAppletUserSelector(u64 kDown)
{
    if (!userSelectorActive || appletUserCount <= 0)
        return;

    if ((kDown & HidNpadButton_Down) || (kDown & HidNpadButton_StickLDown)) {
        appletUserSelection = (appletUserSelection + 1) % appletUserCount;
        playSound('N');
    }
    else if ((kDown & HidNpadButton_Up) || (kDown & HidNpadButton_StickLUp)) {
        appletUserSelection = (appletUserSelection - 1 + appletUserCount) % appletUserCount;
        playSound('N');
    }

    if (kDown & HidNpadButton_A) {
        if (getUserInfoForUid(&appletUsers[appletUserSelection])) {
            loadSelectedUserAvatar();
            cleanupAppletUserAvatars();
            userSelectorActive = false;
            playSound('A');
        } else {
            playSound('N');
        }
    }
}

static void displayAppletUserSelector(void)
{
    SDL_SetRenderDrawColor(renderer, 12, 16, 28, 255);
    SDL_RenderClear(renderer);

    SDL_Rect panel = { 250, 85, 780, 650 };
    SDL_SetRenderDrawColor(renderer, 32, 40, 58, 255);
    SDL_RenderFillRect(renderer, &panel);

    // Titulos centrados horizontalmente en la resolucion logica 1280x768.
    drawSimonTextBold(renderer, "SELECT A USER PROFILE", 390, 135, 42, WHITE);
    drawSimonTextRegular(renderer, "Use UP / DOWN and press A to continue",
                         400, 195, 25, WHITE);

    // Separa claramente los perfiles; con dos cuentas deja un espacio amplio.
    int profileSpacing = (appletUserCount == 2) ? 85 : 70;
    for (s32 i = 0; i < appletUserCount; i++) {
        int y = 280 + (int)i * profileSpacing;
        SDL_Color textColor = (i == appletUserSelection)
            ? (SDL_Color){ 0, 255, 120, 255 }
            : WHITE;

        if (i == appletUserSelection) {
            // El resaltado es mas alto y queda centrado verticalmente respecto al avatar.
            SDL_Rect selected = { 305, y - 17, 670, 82 };
            SDL_SetRenderDrawColor(renderer, 55, 75, 92, 255);
            SDL_RenderFillRect(renderer, &selected);
        }

        SDL_Rect avatarRect = { 325, y - 5, 58, 58 };
        if (appletUserAvatars[i] != NULL)
            SDL_RenderCopy(renderer, appletUserAvatars[i], NULL, &avatarRect);
        else
            SDL_DrawImageScale(icon.texture, avatarRect.x, avatarRect.y,
                               avatarRect.w, avatarRect.h);
        SDL_DrawImageScale(iconframe.texture, avatarRect.x, avatarRect.y,
                           avatarRect.w, avatarRect.h);

        drawSimonTextRegular(renderer, appletUserNames[i], 405, y + 3, 38, textColor);
    }

    if (errorAccount[0] != '\0')
        drawSimonTextRegular(renderer, errorAccount, 300, 710, 22, (SDL_Color){255, 100, 100, 255});

    SDL_RenderPresent(renderer);
}

// Convierte el JPEG recuperado por simon_acc.c en una textura SDL.
static void loadUserAvatarTexture(void)
{
    if (userAvatarTexture != NULL) {
        SDL_DestroyTexture(userAvatarTexture);
        userAvatarTexture = NULL;
    }
    userAvatarTexture = createUserAvatarTexture();
}

u32 kDownOld = 0, kHeldOld = 0, kUpOld = 0;

// Copia un nombre respetando siempre el tamaño del destino.
static void copiaNombre(char *destino, size_t tamDestino, const char *origen)
{
    if (tamDestino == 0)
        return;

    size_t i = 0;
    while (i + 1 < tamDestino && origen[i] != '\0') {
        destino[i] = origen[i];
        i++;
    }
    destino[i] = '\0';
}

// Inserta el récord del jugador en el ranking, sin duplicar su nombre.
static void actualizaHighscoreJugador(void)
{
    if (game40) setHighscoreMode(0);
    else if (game50) setHighscoreMode(1);
    else if (game80) setHighscoreMode(2);

    if (userAnonymous || username[0] == '\0' || puntos <= 0)
        return;

    char nombreActual[sizeof(namePlayer[0])];
    copiaNombre(nombreActual, sizeof(nombreActual), username);

    char nombres[4][sizeof(namePlayer[0])] = {{0}};
    u16 puntuaciones[4] = {0};
    int cantidad = 0;
    int indiceJugador = -1;

    for (int i = 0; i < 3; i++) {
        if (namePlayer[i][0] != '\0' &&
            strcmp(namePlayer[i], nombreActual) == 0) {
            indiceJugador = i;
            break;
        }
    }

    if (indiceJugador >= 0 && puntos <= highscore[indiceJugador])
        return;

    for (int i = 0; i < 3; i++) {
        if (i == indiceJugador)
            continue;

        copiaNombre(nombres[cantidad], sizeof(nombres[cantidad]), namePlayer[i]);
        puntuaciones[cantidad] = highscore[i];
        cantidad++;
    }

    copiaNombre(nombres[cantidad], sizeof(nombres[cantidad]), nombreActual);
    puntuaciones[cantidad] = (puntos > 0xFFFF) ? 0xFFFF : (u16)puntos;
    cantidad++;

    for (int i = 1; i < cantidad; i++) {
        char nombreTemp[sizeof(namePlayer[0])];
        u16 puntuacionTemp = puntuaciones[i];
        copiaNombre(nombreTemp, sizeof(nombreTemp), nombres[i]);

        int j = i - 1;
        while (j >= 0 && puntuaciones[j] < puntuacionTemp) {
            copiaNombre(nombres[j + 1], sizeof(nombres[j + 1]), nombres[j]);
            puntuaciones[j + 1] = puntuaciones[j];
            j--;
        }

        copiaNombre(nombres[j + 1], sizeof(nombres[j + 1]), nombreTemp);
        puntuaciones[j + 1] = puntuacionTemp;
    }

    bool cambio = false;
    for (int i = 0; i < 3; i++) {
        if (strcmp(namePlayer[i], nombres[i]) != 0 ||
            highscore[i] != puntuaciones[i]) {
            cambio = true;
            break;
        }
    }

    if (!cambio)
        return;

    for (int i = 0; i < 3; i++) {
        copiaNombre(namePlayer[i], sizeof(namePlayer[i]), nombres[i]);
        highscore[i] = puntuaciones[i];
    }

    saveNewHighscore();
}

void displayJuego(u64 x, u64 y){
    SDL_RenderClear(renderer);
    #if ENABLE_DEBUG_VISUAL
    if(modo_debugPantalla){
        displayDebugVisual(renderer);
        return;
    }
    #endif
    SDL_DrawRect(renderer,0,0,1280,768,WHITE);
    drawSimonTextBold(renderer, "SIMON - ", 40, 1055, 60, GRAY);
    drawSimonTextBold(renderer, "NX", 275, 1055, 60, RED);

    if (userAvatarTexture != NULL) {
        SDL_Rect avatarRect = {20, 600, 96, 96};
        SDL_RenderCopy(renderer, userAvatarTexture, NULL, &avatarRect);
    } else {
        SDL_DrawImageScale(icon.texture, 20, 600, 96, 96);
    }
    SDL_DrawImageScale(iconframe.texture, 20, 600, 96, 96);

    drawSimonTextRegular(renderer, (username[0] != '\0') ? username : "Usuario", 130, 630, 35, BLACK);
    renderTexture(bgCircle.texture, renderer, 0, 0, 285, 20, 696, 696);

    if(modo_menuMain){
        renderTexture(colorM4_off[0].texture, renderer, 0, 0, 415, 35, 437, 202);
        drawSimonTextBold(renderer, "PLAY", 585, 100, 35, GRAY);
        renderTexture(colorM4_off[1].texture, renderer, 0, 0, 765, 145, 201, 436);
        drawSimonTextBold(renderer, "EXIT", 845, 360, 35, GRAY);
        renderTexture(colorM4_off[2].texture, renderer, 0, 0, 302, 145, 201, 436);
        drawSimonTextBold(renderer, "SCORES", 320, 360, 35, GRAY);
        renderTexture(colorM4_off[3].texture, renderer, 0, 0, 415, 493, 437, 202);
        drawSimonTextBold(renderer, "CREDITS", 555, 600, 35, GRAY);

        switch(contMenuMain){
            case 0:
                renderTexture(colorM4_on[0].texture, renderer, 0, 0, 415, 35, 437, 202);
                drawSimonTextRegular(renderer, "PLAY", 585, 100, 35, WHITE);
                break;
            case 1:
                renderTexture(colorM4_on[1].texture, renderer, 0, 0, 765, 145, 201, 436);
                drawSimonTextRegular(renderer, "EXIT", 845, 360, 35, WHITE);
                break;
            case 2:
                renderTexture(colorM4_on[2].texture, renderer, 0, 0, 302, 145, 201, 436);
                drawSimonTextRegular(renderer, "SCORES", 320, 360, 35, WHITE);
                break;
            case 3:
                renderTexture(colorM4_on[3].texture, renderer, 0, 0, 415, 493, 437, 202);
                drawSimonTextRegular(renderer, "CREDITS", 555, 600, 35, WHITE);
                break;
            default:
                break;
        }
        if (errorAccount[0] != '\0') {
            drawSimonTextRegular(renderer, errorAccount, 130, 700, 25, BLACK);
        }
    }
    else if(modo_juego)
    {
        if(selectorModo)
        {
            renderTexture(colorM3_off[0].texture, renderer, 0, 0, 415, 35, 437, 202);
            renderTexture(colorM3_off[1].texture, renderer, 0, 0, 692, 293, 276, 386);
            renderTexture(colorM3_off[2].texture, renderer, 0, 0, 300, 293, 276, 386);
            drawSimonTextRegular(renderer, "EASY", 585, 100, 35, GRAY);
            drawSimonTextRegular(renderer, "HARD", 810, 440, 35, GRAY);
            drawSimonTextRegular(renderer, "MEDIUM", 340, 440, 35, GRAY);

            switch(contMenuModos){
                case 0:
                    renderTexture(colorM3_on[0].texture, renderer, 0, 0, 415, 35, 437, 202);
                    drawSimonTextRegular(renderer, "EASY", 585, 100, 35, WHITE);
                    break;
                case 1:
                    renderTexture(colorM3_on[1].texture, renderer, 0, 0, 692, 293, 276, 386);
                    drawSimonTextRegular(renderer, "HARD", 810, 440, 35, WHITE);
                    break;
                case 2:
                    renderTexture(colorM3_on[2].texture, renderer, 0, 0, 300, 293, 276, 386);
                    drawSimonTextRegular(renderer, "MEDIUM", 340, 440, 35, WHITE);
                    break;
                default:
                    break;
            }
        }
        else if(game)
        {
            if(game40)
            {
                renderTexture(back_colors_m4.texture, renderer, 0, 0, 285, 20, 696, 696);

                switch(color)
                {
                    case 'G': renderTexture(colorM4_on[0].texture, renderer, 0, 0, 415, 35, 437, 202); break;
                    case 'R': renderTexture(colorM4_on[1].texture, renderer, 0, 0, 765, 145, 201, 436); break;
                    case 'Y': renderTexture(colorM4_on[2].texture, renderer, 0, 0, 302, 145, 201, 436); break;
                    case 'B': renderTexture(colorM4_on[3].texture, renderer, 0, 0, 415, 493, 437, 202); break;
                    default: break;
                }
            }
            else if(game50)
            {
                renderTexture(back_colors_m5.texture, renderer, 0, 0, 285, 20, 696, 696);
                switch(color)
                {
                    case 'G': renderTexture(colorM5_on[0].texture, renderer, 0, 0, 459, 35, 349, 162); break;
                    case 'R': renderTexture(colorM5_on[1].texture, renderer, 0, 0, 767, 115, 196, 337); break;
                    case 'Y': renderTexture(colorM5_on[2].texture, renderer, 0, 0, 305, 115, 196, 337); break;
                    case 'B': renderTexture(colorM5_on[3].texture, renderer, 0, 0, 325, 443, 296, 234); break;
                    case 'P': renderTexture(colorM5_on[4].texture, renderer, 0, 0, 645, 443, 296, 234); break;
                    default: break;
                }
            }
            else if(game80)
            {
                renderTexture(back_colors_m8.texture, renderer, 0, 0, 285, 20, 696, 696);
                switch(color)
                {
                    case 'G': renderTexture(colorM8_on[0].texture, renderer, 0, 0, 410, 35, 204, 202); break;
                    case 'Y': renderTexture(colorM8_on[1].texture, renderer, 0, 0, 645, 35, 204, 202); break;
                    case 'O': renderTexture(colorM8_on[2].texture, renderer, 0, 0, 760, 145, 202, 204); break;
                    case 'R': renderTexture(colorM8_on[3].texture, renderer, 0, 0, 760, 380, 204, 202); break;
                    case 'V': renderTexture(colorM8_on[4].texture, renderer, 0, 0, 645, 495, 204, 202); break;
                    case 'P': renderTexture(colorM8_on[5].texture, renderer, 0, 0, 410, 495, 204, 202); break;
                    case 'B': renderTexture(colorM8_on[6].texture, renderer, 0, 0, 300, 380, 204, 204); break;
                    case 'C': renderTexture(colorM8_on[7].texture, renderer, 0, 0, 300, 145, 204, 202); break;
                    default: break;
                }
            }
            marcador();

            if(modo_input_player)
            {
                renderTexture(joyconTxt.texture, renderer, 0, 0, 980, 400, 256, 256);
            }

            if(modo_secuencia_colores || modo_color_random)
            {
                renderTexture(loop.texture, renderer, 0, 0, 980, 400, 256, 256);
            }
            if(modo_game_over)
            {
                drawSimonTextRegular(renderer, "GAME OVER", 530, 330, 35, WHITE);
            }
            if(modo_confirmar_salida)
            {
                drawSimonTextRegular(renderer, "REALLY WANT EXIT", 480, 310, 35, WHITE);
                drawSimonTextRegular(renderer, "A = Confirm", 540, 370, 25, WHITE);
                drawSimonTextRegular(renderer, "B = Cancel", 540, 405, 25, WHITE);
            }
        }
    }
    else if(modo_highScores)
    {
        renderTexture(bgSquare.texture, renderer, 0, 0, 130, 143, 1012, 436);
        renderTexture(bgCircle.texture, renderer, 0, 0, 285, 20, 696, 696);
        renderTexture(colorM4_off[0].texture, renderer, 0, 0, 415, 35, 437, 202);
        renderTexture(colorM4_off[1].texture, renderer, 0, 0, 940, 145, 201, 436);
        renderTexture(colorM4_off[2].texture, renderer, 0, 0, 130, 145, 201, 436);
        drawSimonTextRegular(renderer, "SCORES", 540, 100, 50, WHITE);

        drawSimonTextRegular(renderer, "BACK", 1010, 360, 35, GRAY);
        if(button_back)
        {
            renderTexture(colorM4_on[1].texture, renderer, 0, 0, 940, 145, 201, 436);
            drawSimonTextRegular(renderer, "BACK", 1010, 360, 35, WHITE);
        }

        SDL_Color scoreTabGreen = {0, 255, 0, 255};
        drawSimonTextRegular(renderer, "Easy", 390, 225, 35, selectedScoreMode == 0 ? scoreTabGreen : WHITE);
        drawSimonTextRegular(renderer, "Medium", 570, 225, 35, selectedScoreMode == 1 ? scoreTabGreen : WHITE);
        drawSimonTextRegular(renderer, "Hard", 805, 225, 35, selectedScoreMode == 2 ? scoreTabGreen : WHITE);

        drawSimonTextRegular(renderer, namePlayer[0], 470, 315, 35, WHITE);
        drawSimonTextRegular(renderer, chHighscore0, 760, 315, 35, WHITE);
        drawSimonTextRegular(renderer, namePlayer[1], 470, 395, 35, WHITE);
        drawSimonTextRegular(renderer, chHighscore1, 760, 395, 35, WHITE);
        drawSimonTextRegular(renderer, namePlayer[2], 470, 475, 35, WHITE);
        drawSimonTextRegular(renderer, chHighscore2, 760, 475, 35, WHITE);
    }
    else if(modo_blue)
    {
        renderTexture(bgSquare.texture, renderer, 0, 0, 130, 143, 1012, 436);
        renderTexture(colorM4_off[2].texture, renderer, 0, 0, 130, 145, 201, 436);
        renderTexture(colorM4_off[1].texture, renderer, 0, 0, 940, 145, 201, 436);
        drawSimonTextRegular(renderer, "BACK", 1010, 360, 35, GRAY);
        if(button_back)
        {
            renderTexture(colorM4_on[1].texture, renderer, 0, 0, 940, 145, 201, 436);
            drawSimonTextRegular(renderer, "BACK", 1010, 360, 35, WHITE);
        }
        renderTexture(bgCircle.texture, renderer, 0, 0, 285, 20, 696, 696);
        renderTexture(colorM4_off[0].texture, renderer, 0, 0, 415, 35, 437, 202);
        renderTexture(colorM4_off[3].texture, renderer, 0, 0, 415, 493, 437, 202);
        drawSimonTextRegular(renderer, "CREDITS", 540, 100, 50, WHITE);

        switch(color)
        {
            case 'G': renderTexture(colorM4_on[0].texture, renderer, 0, 0, 415, 35, 437, 202); break;
            case 'R': renderTexture(colorM4_on[1].texture, renderer, 0, 0, 765, 145, 201, 436); break;
            case 'Y': renderTexture(colorM4_on[2].texture, renderer, 0, 0, 302, 145, 201, 436); break;
            case 'B': renderTexture(colorM4_on[3].texture, renderer, 0, 0, 415, 493, 437, 202); break;
            default: break;
        }
    }
    SDL_RenderPresent(renderer);
}

void manejaControles(u64 kDown, u64 kHeld, u64 kUp, u64 x, u64 y){
    Stylus.x = x;
    Stylus.y = y;

    // La duración de cada pulsación del jugador se mide en fotogramas,
    // igual que los colores que muestra la máquina.
    if (playerColorFrames > 0) {
        playerColorFrames--;
        if (playerColorFrames == 0)
            color = ' ';
    }

    #if ENABLE_DEBUG_VISUAL
    if(modo_debugPantalla){
        if((kDown & HidNpadButton_B) || (kDown & HidNpadButton_Y)){
            modo_debugPantalla = false;
            playSound('A');
        }
        return;
    }
    #endif

    if(modo_menuMain && (kDown & HidNpadButton_Minus))
    {
        cerrar_aplicacion = true;
        return;
    }

    if(modo_juego && (kDown & HidNpadButton_Minus) && !modo_confirmar_salida && !modo_game_over)
    {
        modo_confirmar_salida = true;
        playSound('N');
        return;
    }

    if(modo_confirmar_salida)
    {
        if(kDown & HidNpadButton_A)
        {
            modo_confirmar_salida = false;
            modo_juego = false;
            selectorModo = false;
            game = false;
            game40 = false;
            game50 = false;
            game80 = false;
            modo_input_player = false;
            modo_menuMain = true;

            puntos = 0;
            vecesAleatorio = 0;
            semaforoAleatorio = 0;
            firstTime = true;
            firstTimeMSC = true;
            color = ' ';
            limpiaArrayColores();

            playSound('X');
        }
        else if(kDown & HidNpadButton_B)
        {
            modo_confirmar_salida = false;
            playSound('A');
        }
        return;
    }

    // GAME OVER tiene prioridad absoluta: se detiene el procesamiento del juego.
    if (modo_juego && modo_game_over)
    {
        color = ' ';
        playerColorFrames = 0;

        if (contGameOver == 0)
        {
            game_over = false;
            gameOverTimerStarted = false;
            contGameOver = 1;
        }
        else if (contGameOver == 1)
        {
            // Esta transición activa el estado/sonido de GAME OVER.
            game_over = true;
            gameOverStartTick = SDL_GetTicks();
            gameOverTimerStarted = true;
            contGameOver = 2;
        }
        else if (contGameOver >= 2 && gameOverTimerStarted &&
                 (SDL_GetTicks() - gameOverStartTick >= 2000))
        {
            // Guardamos el récord antes de cerrar la partida.
            limpiaArrayColores();
            actualizaHighscoreJugador();

            // Restablecemos todos los estados de juego y volvemos al menú.
            modo_game_over = false;
            game_over = false;
            modo_confirmar_salida = false;
            modo_highScores = false;
            modo_blue = false;
            modo_menuMain = true;
            modo_juego = false;
            selectorModo = false;
            game = false;
            game40 = false;
            game50 = false;
            game80 = false;
            modo_input_player = false;
            modo_color_random = false;
            modo_secuencia_colores = false;
            modo_touch = false;
            contGameOver = 0;
            gameOverTimerStarted = false;
            gameOverStartTick = 0;
            semaforoAleatorio = 0;
            vecesAleatorio = 0;
            contSemaforoSecColores = 0;
            contSemaforoColorOnOff = 0;
            secuenciaColorFrames = 0;
            firstTime = true;
            firstTimeMSC = true;
            playerColorFrames = 0;
            contColorM4 = -1;
            contColorM5 = -1;
            contColorM8 = -1;
            puntos = 0;
            color = ' ';
            return;
        }
        return;
    }

    if(modo_menuMain)
    {
        #if ENABLE_DEBUG_VISUAL
        if(kDown & HidNpadButton_Y){
            modo_debugPantalla = true;
            color = ' ';
            playSound('N');
            return;
        }
        #endif

        if ((kDown & HidNpadButton_Down) || (kDown & HidNpadButton_StickLDown)) { contMenuMain = 3; playSound('N'); }
        else if ((kDown & HidNpadButton_Up) || (kDown & HidNpadButton_StickLUp)) { contMenuMain = 0; playSound('N'); }
        else if ((kDown & HidNpadButton_Right) || (kDown & HidNpadButton_StickLRight)) { contMenuMain = 1; playSound('N'); }
        else if ((kDown & HidNpadButton_Left) || (kDown & HidNpadButton_StickLLeft)) { contMenuMain = 2; playSound('N'); }

        if (kDown & KEY_TOUCH)
        {
            if (inBox(Stylus, 505, 65, 785, 200)) { contMenuMain = 0; playSound('N'); }
            else if (inBox(Stylus, 800, 220, 940, 500)) { contMenuMain = 1; playSound('N'); }
            else if (inBox(Stylus, 340, 220, 480, 500)) { contMenuMain = 2; playSound('N'); }
            else if (inBox(Stylus, 526, 520, 753, 655)) { contMenuMain = 3; playSound('N'); }
        }

        if ((kDown & HidNpadButton_A) || (kDown & KEY_TOUCH))
        {
            switch(contMenuMain)
            {
                case 0: // PLAY
                    modo_menuMain = false;
                    modo_juego = true;
                    selectorModo = true;
                    playSound('A');
                    break;
                case 1: // EXIT
                    cerrar_aplicacion = true;
                    break;
                case 2: // SCORES
                    modo_menuMain = false;
                    modo_highScores = true;
                    button_back = false;
                    activarBoton = false;
                    selectedScoreMode = 0;
                    selectedScoreItem = 0;
                    setHighscoreMode(selectedScoreMode);
                    playSound('A');
                    break;
                case 3: // CREDITS
                    modo_blue = true;
                    modo_menuMain = false;
                    playSound('A');
                    break;
            }
        }
    }
    else if(modo_juego)
    {
        if(selectorModo)
        {
            if ((kDown & HidNpadButton_Up) || (kDown & HidNpadButton_StickLUp)) { contMenuModos = 0; playSound('N'); }
            else if ((kDown & HidNpadButton_Left) || (kDown & HidNpadButton_StickLLeft)) { contMenuModos = 2; playSound('N'); }
            else if ((kDown & HidNpadButton_Right) || (kDown & HidNpadButton_StickLRight)) { contMenuModos = 1; playSound('N'); }

            if (kDown & KEY_TOUCH)
            {
                if (inBox(Stylus, 505, 65, 785, 200)) { contMenuModos = 0; playSound('N'); }
                else if (inBox(Stylus, 780, 260, 920, 560)) { contMenuModos = 1; playSound('N'); }
                else if (inBox(Stylus, 340, 220, 480, 500)) { contMenuModos = 2; playSound('N'); }
            }

            if ((kDown & HidNpadButton_A) || (kDown & KEY_TOUCH))
            {
                switch(contMenuModos)
                {
                    case 0: // EASY
                        selectorModo = false;
                        modo_juego = true;
                        game = true;
                        game40 = true;
                        modoAudio = 4;
                        modo_color_random = true;
                        playSound('A');
                        break;
                    case 1: // HARD
                        selectorModo = false;
                        modo_juego = true;
                        game = true;
                        game80 = true;
                        modoAudio = 8;
                        modo_color_random = true;
                        playSound('A');
                        break;
                    case 2: // MEDIUM
                        selectorModo = false;
                        modo_juego = true;
                        game = true;
                        game50 = true;
                        modoAudio = 5;
                        modo_color_random = true;
                        playSound('A');
                        break;
                }
            }
        }

        if(modo_input_player)
        {
            if (kDown & KEY_TOUCH)
            {
                if (inBox(Stylus, green[0], green[1], green[2], green[3])) { key_touch_player('G'); color='G'; if (!modo_game_over) playSound('G'); playerColorFrames = COLOR_DISPLAY_FRAMES; }
                else if (inBox(Stylus, blue[0], blue[1], blue[2], blue[3])) { key_touch_player('B'); color='B'; if (!modo_game_over) playSound('B'); playerColorFrames = COLOR_DISPLAY_FRAMES; }
                else if (inBox(Stylus, yellow[0], yellow[1], yellow[2], yellow[3])) { key_touch_player('Y'); color='Y'; if (!modo_game_over) playSound('Y'); playerColorFrames = COLOR_DISPLAY_FRAMES; }
                else if (inBox(Stylus, red[0], red[1], red[2], red[3])) { key_touch_player('R'); color='R'; if (!modo_game_over) playSound('R'); playerColorFrames = COLOR_DISPLAY_FRAMES; }
            }

            if(game40)
            {
                load_vars_touch_colors(0);

                if (kDown & HidNpadButton_X) {
                    key_touch_player('G');
                    color = 'G';
                    if (!modo_game_over) playSound('G');
                    playerColorFrames = COLOR_DISPLAY_FRAMES;
                }
                else if (kDown & HidNpadButton_A) {
                    key_touch_player('R');
                    color = 'R';
                    if (!modo_game_over) playSound('R');
                    playerColorFrames = COLOR_DISPLAY_FRAMES;
                }
                else if (kDown & HidNpadButton_Y) {
                    key_touch_player('Y');
                    color = 'Y';
                    if (!modo_game_over) playSound('Y');
                    playerColorFrames = COLOR_DISPLAY_FRAMES;
                }
                else if (kDown & HidNpadButton_B) {
                    key_touch_player('B');
                    color = 'B';
                    if (!modo_game_over) playSound('B');
                    playerColorFrames = COLOR_DISPLAY_FRAMES;
                }
            }
            else if(game50)
            {
                load_vars_touch_colors(1);
                if (kDown & KEY_TOUCH)
                {
                    if (inBox(Stylus, pink[0], pink[1], pink[2], pink[3])) { key_touch_player('P'); color='P'; if (!modo_game_over) playSound('P'); playerColorFrames = COLOR_DISPLAY_FRAMES; }
                }

                u32 currentTick = SDL_GetTicks();
                if (currentTick - lastInputTick > 250) {
                    if ((kHeld & HidNpadButton_Right) || (kHeld & HidNpadButton_StickLRight) || (kHeld & HidNpadButton_Up) || (kHeld & HidNpadButton_StickLUp)) {
                        if (contColorM5 == -1) contColorM5 = 0;
                        else contColorM5 = (contColorM5 + 1) % 5;
                        lastInputTick = currentTick;
                        playerColorFrames = 0;
                    }
                    else if ((kHeld & HidNpadButton_Left) || (kHeld & HidNpadButton_StickLLeft) || (kHeld & HidNpadButton_Down) || (kHeld & HidNpadButton_StickLDown)) {
                        if (contColorM5 == -1) contColorM5 = 4;
                        else contColorM5 = (contColorM5 - 1 + 5) % 5;
                        lastInputTick = currentTick;
                        playerColorFrames = 0;
                    }
                }

                if (contColorM5 != -1) {
                    switch(contColorM5){
                        case 0: color='G'; break;
                        case 1: color='R'; break;
                        case 2: color='P'; break;
                        case 3: color='B'; break;
                        case 4: color='Y'; break;
                        default: break;
                    }
                } else if (playerColorFrames == 0) {
                    color = ' ';
                }

                if(kDown & HidNpadButton_A){
                    if(contColorM5 != -1){
                        char soundChar = ' ';
                        switch(contColorM5){
                            case 0: soundChar = 'G'; key_touch_player('G'); break;
                            case 1: soundChar = 'R'; key_touch_player('R'); break;
                            case 2: soundChar = 'P'; key_touch_player('P'); break;
                            case 3: soundChar = 'B'; key_touch_player('B'); break;
                            case 4: soundChar = 'Y'; key_touch_player('Y'); break;
                            default: break;
                        }
                        if (!modo_game_over) playSound(soundChar);
                        playerColorFrames = COLOR_DISPLAY_FRAMES;
                        contColorM5 = -1;
                    }
                }
            }
            else if(game80)
            {
                load_vars_touch_colors(2);
                if (kDown & KEY_TOUCH)
                {
                    if (inBox(Stylus, pink[0], pink[1], pink[2], pink[3])) { key_touch_player('P'); color='P'; if (!modo_game_over) playSound('P'); playerColorFrames = COLOR_DISPLAY_FRAMES; }
                    if (inBox(Stylus, orange[0], orange[1], orange[2], orange[3])) { key_touch_player('O'); color='O'; if (!modo_game_over) playSound('O'); playerColorFrames = COLOR_DISPLAY_FRAMES; }
                    if (inBox(Stylus, violet[0], violet[1], violet[2], violet[3])) { key_touch_player('V'); color='V'; if (!modo_game_over) playSound('V'); playerColorFrames = COLOR_DISPLAY_FRAMES; }
                    if (inBox(Stylus, cyan[0], cyan[1], cyan[2], cyan[3])) { key_touch_player('C'); color='C'; if (!modo_game_over) playSound('C'); playerColorFrames = COLOR_DISPLAY_FRAMES; }
                }

                u32 currentTick = SDL_GetTicks();
                if (currentTick - lastInputTick > 250) {
                    if ((kHeld & HidNpadButton_Right) || (kHeld & HidNpadButton_StickLRight) || (kHeld & HidNpadButton_Up) || (kHeld & HidNpadButton_StickLUp)) {
                        if (contColorM8 == -1) contColorM8 = 0;
                        else contColorM8 = (contColorM8 + 1) % 8;
                        lastInputTick = currentTick;
                        playerColorFrames = 0;
                    }
                    else if ((kHeld & HidNpadButton_Left) || (kHeld & HidNpadButton_StickLLeft) || (kHeld & HidNpadButton_Down) || (kHeld & HidNpadButton_StickLDown)) {
                        if (contColorM8 == -1) contColorM8 = 7;
                        else contColorM8 = (contColorM8 - 1 + 8) % 8;
                        lastInputTick = currentTick;
                        playerColorFrames = 0;
                    }
                }

                if (contColorM8 != -1) {
                    switch(contColorM8){
                        case 0: color='G'; break; case 1: color='Y'; break; case 2: color='O'; break; case 3: color='R'; break;
                        case 4: color='V'; break; case 5: color='P'; break; case 6: color='B'; break; case 7: color='C'; break;
                        default: break;
                    }
                } else if (playerColorFrames == 0) {
                    color = ' ';
                }

                if(kDown & HidNpadButton_A){
                    if(contColorM8 != -1){
                        itoa(contColorM8, intToCharSound, 10);
                        playSound(intToCharSound[0]);
                        switch(contColorM8){
                            case 0: key_touch_player('G'); break; case 1: key_touch_player('Y'); break; case 2: key_touch_player('O'); break; case 3: key_touch_player('R'); break;
                            case 4: key_touch_player('V'); break; case 5: key_touch_player('P'); break; case 6: key_touch_player('B'); break; case 7: key_touch_player('C'); break;
                            default: break;
                        }
                        playerColorFrames = COLOR_DISPLAY_FRAMES;
                        contColorM8 = -1;
                    }
                }
            }

            if(kUp & HidNpadButton_L){ fcGameOver(); }
        }

        // El fallo puede activarse al procesar la ultima pulsacion del jugador.
        // Cortamos aqui para que este mismo frame no inicie otra secuencia.
        if (modo_game_over) {
            color = ' ';
            return;
        }

        if(game)
        {
            if(modo_color_random){
                if(semaforoAleatorio==0){
                    semaforoAleatorio++;
                }
                else if(semaforoAleatorio==1)
                {
                    if(firstTime){ playSound('S'); firstTime=false; }
                    if(game40){incRand=4;} else if(game50){incRand=5;} else if(game80){incRand=8;}
                    numAleatorio = rand() % incRand;
                    switch(numAleatorio){
                        case 0: color='G'; arrayColores[vecesAleatorio]='G'; break;
                        case 1: color='Y'; arrayColores[vecesAleatorio]='Y'; break;
                        case 2: color='R'; arrayColores[vecesAleatorio]='R'; break;
                        case 3: color='B'; arrayColores[vecesAleatorio]='B'; break;
                        case 4: color='P'; arrayColores[vecesAleatorio]='P'; break;
                        case 5: color='O'; arrayColores[vecesAleatorio]='O'; break;
                        case 6: color='V'; arrayColores[vecesAleatorio]='V'; break;
                        case 7: color='C'; arrayColores[vecesAleatorio]='C'; break;
                        default: break;
                    }
                    vecesAleatorio++;
                    secuenciaColorFrames = COLOR_DISPLAY_FRAMES;
                    semaforoAleatorio = 2;
                    playSound(color);
                }
                else if(semaforoAleatorio==2)
                {
                    // Mantener el color encendido durante el intervalo común.
                    if (secuenciaColorFrames > 0)
                        secuenciaColorFrames--;
                    if (secuenciaColorFrames <= 0) {
                        color = ' ';
                        secuenciaColorFrames = COLOR_DISPLAY_FRAMES;
                        semaforoAleatorio = 3;
                    }
                }
                else if(semaforoAleatorio==3)
                {
                    // Pausa entre colores con exactamente el mismo intervalo.
                    if (secuenciaColorFrames > 0)
                        secuenciaColorFrames--;
                    if (secuenciaColorFrames <= 0) {
                        modo_input_player = true;
                        semaforoAleatorio = 0;
                        modo_color_random = false;
                        contadorPlayer = 0;
                        contColorM5 = -1;
                        contColorM8 = -1;
                    }
                }
            }
            else if(modo_secuencia_colores)
            {
                // La maquina no puede pisar el color de la ultima pulsacion del jugador.
                if (playerColorFrames > 0) {
                    // Esperar a que termine el encendido del jugador.
                }
                else if(!modo_touch){
                    if(contSemaforoSecColores < vecesAleatorio){
                        if(contSemaforoSecColores==0 && contSemaforoColorOnOff==0){
                            color=' ';
                        }

                        if(contSemaforoColorOnOff==0){
                            contSemaforoColorOnOff=1;
                            secuenciaColorFrames=0;
                        }
                        else if(contSemaforoColorOnOff==1){
                            // Pequeña espera inicial antes de comenzar a reproducir la serie.
                            if(firstTimeMSC){
                                if(secuenciaColorFrames == 0)
                                    secuenciaColorFrames = 18; // 300 ms a 60 FPS
                                secuenciaColorFrames--;
                                if(secuenciaColorFrames <= 0)
                                    firstTimeMSC = false;
                            }
                            if(!firstTimeMSC){
                                color=arrayColores[contSemaforoSecColores];
                                playSound(color);
                                secuenciaColorFrames=COLOR_DISPLAY_FRAMES;
                                contSemaforoColorOnOff=2;
                            }
                        }
                        else if(contSemaforoColorOnOff==2){
                            if(secuenciaColorFrames > 0)
                                secuenciaColorFrames--;
                            if(secuenciaColorFrames <= 0){
                                color=' ';
                                secuenciaColorFrames=COLOR_DISPLAY_FRAMES;
                                contSemaforoColorOnOff=3;
                            }
                        }
                        else if(contSemaforoColorOnOff==3){
                            if(secuenciaColorFrames > 0)
                                secuenciaColorFrames--;
                            if(secuenciaColorFrames <= 0){
                                contSemaforoColorOnOff=0;
                                contSemaforoSecColores++;
                                if(contSemaforoSecColores >= vecesAleatorio){
                                    contSemaforoSecColores=0;
                                    modo_secuencia_colores=false;
                                    modo_color_random=true;
                                }
                            }
                        }
                    }
                }
                modo_touch=false;
            }
        }
    }
    else if(modo_highScores)
    {
        if ((kDown & HidNpadButton_B) || (kDown & HidNpadButton_Plus))
        {
            button_back = false;
            activarBoton = false;
            modo_highScores = false;
            modo_menuMain = true;
            playSound('A');
            return;
        }

        // Navegacion horizontal continua: EASY -> MEDIUM -> HARD -> BACK.
        if ((kDown & HidNpadButton_Left) || (kDown & HidNpadButton_StickLLeft))
        {
            selectedScoreItem = (selectedScoreItem + 3) % 4;
            button_back = (selectedScoreItem == 3);
            if (!button_back) {
                selectedScoreMode = selectedScoreItem;
                setHighscoreMode(selectedScoreMode);
            }
            activarBoton = false;
            playSound('N');
        }
        else if ((kDown & HidNpadButton_Right) || (kDown & HidNpadButton_StickLRight))
        {
            selectedScoreItem = (selectedScoreItem + 1) % 4;
            button_back = (selectedScoreItem == 3);
            if (!button_back) {
                selectedScoreMode = selectedScoreItem;
                setHighscoreMode(selectedScoreMode);
            }
            activarBoton = false;
            playSound('N');
        }

        // Se conserva el acceso vertical anterior: abajo selecciona BACK;
        // arriba vuelve al modo de puntuacion que estuviera seleccionado.
        if ((kDown & HidNpadButton_Down) || (kDown & HidNpadButton_StickLDown))
        {
            selectedScoreItem = 3;
            button_back = true;
            activarBoton = false;
            playSound('N');
        }
        else if ((kDown & HidNpadButton_Up) || (kDown & HidNpadButton_StickLUp))
        {
            selectedScoreItem = selectedScoreMode;
            button_back = false;
            activarBoton = false;
            playSound('N');
        }

        if ((kDown & HidNpadButton_A) && button_back)
        {
            button_back = false;
            activarBoton = false;
            modo_highScores = false;
            modo_menuMain = true;
            playSound('A');
            return;
        }

        if (kDown & KEY_TOUCH)
        {
            if (inBox(Stylus, 350, 170, 535, 255))
            {
                selectedScoreMode = 0;
                selectedScoreItem = 0;
                setHighscoreMode(selectedScoreMode);
                button_back = false;
                playSound('N');
            }
            else if (inBox(Stylus, 535, 170, 770, 255))
            {
                selectedScoreMode = 1;
                selectedScoreItem = 1;
                setHighscoreMode(selectedScoreMode);
                button_back = false;
                playSound('N');
            }
            else if (inBox(Stylus, 770, 170, 930, 255))
            {
                selectedScoreMode = 2;
                selectedScoreItem = 2;
                setHighscoreMode(selectedScoreMode);
                button_back = false;
                playSound('N');
            }
            else if (inBox(Stylus, 900, 220, 1101, 500))
            {
                if (!button_back || !activarBoton)
                {
                    selectedScoreItem = 3;
                    button_back = true;
                    activarBoton = true;
                    playSound('N');
                }
                else
                {
                    button_back = false;
                    activarBoton = false;
                    modo_highScores = false;
                    modo_menuMain = true;
                    playSound('A');
                    return;
                }
            }
        }

        itoa(highscore[0], chHighscore0, 10);
        itoa(highscore[1], chHighscore1, 10);
        itoa(highscore[2], chHighscore2, 10);
        secuenciaColores();
    }

    else if(modo_blue) // CREDITS
    {
        if((kDown & HidNpadButton_B) || (kDown & HidNpadButton_A) || (kDown & HidNpadButton_Plus)){
            button_back = false;
            activarBoton = false;
            modo_blue = false;
            modo_menuMain = true;
            playSound('A');
        }

        if((kDown & HidNpadButton_Left) || (kDown & HidNpadButton_Right) || (kDown & HidNpadButton_StickLLeft) || (kDown & HidNpadButton_StickLRight)) {
            button_back = !button_back;
            playSound('N');
        }

        if((kDown & HidNpadButton_A) && button_back) {
            button_back = false;
            activarBoton = false;
            modo_blue = false;
            modo_menuMain = true;
            playSound('A');
        }

        if ((kDown & KEY_TOUCH && inBox(Stylus, 900, 220, 1101, 500)))
        {
            if (!activarBoton) { button_back=true; activarBoton=true; playSound('N'); }
            else { activarBoton=false; button_back=false; modo_blue=false; modo_menuMain=true; contSecuencia=0; semaforo=true; playSound('A'); }
        }
        secuenciaColores();
    }
}

int main(int argc, char **argv){
    socketInitializeDefault();
    nxlinkStdio();
    romfsInit();

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0) {
    }
    IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
    TTF_Init();
    srand(time(NULL));

    window = SDL_CreateWindow("Main-Window", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 0, 0, SDL_WINDOW_FULLSCREEN_DESKTOP);
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);

    SDL_RenderSetLogicalSize(renderer, 1280, 768);

    loadIniVars();
    load_textures();

    // Inicializamos las fuentes dinámicas nuevas
    if (!initSimonFonts()) {
        // Manejar error si fuese necesario
    }

    initializeSimonUser();

    if(leeSaveGame()){
        generaSaveGame();
        leeSaveGame();
    }

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    hidInitializeTouchScreen();

    while(appletMainLoop())
    {
        // Los contadores se miden en fotogramas visibles; mantenemos una cadencia estable.
        Uint32 frameStartTick = SDL_GetTicks();
        padUpdate(&pad);

        u64 kDown = padGetButtonsDown(&pad);
        u64 kHeld = padGetButtons(&pad);
        u64 kUp = padGetButtonsUp(&pad);

        if ((kDown & HidNpadButton_Plus) || cerrar_aplicacion) {
            break;
        }

        HidTouchScreenState state = {0};
        static bool touchWasActive = false;

        if (hidGetTouchScreenStates(&state, 1) && state.count > 0) {
            posicionX = state.touches[0].x;
            posicionY = state.touches[0].y;

            if (!touchWasActive) {
                kDown |= KEY_TOUCH;
                touchWasActive = true;
            }
        } else {
            touchWasActive = false;
        }

        if (userSelectorActive) {
            processAppletUserSelector(kDown);
            if (userSelectorActive)
                displayAppletUserSelector();
            else
                displayJuego(posicionX, posicionY);
        } else {
            manejaControles(kDown, kHeld, kUp, posicionX, posicionY);
            displayJuego(posicionX, posicionY);
        }

        kDownOld = kDown;
        kHeldOld = kHeld;
        kUpOld = kUp;

        // Limita el bucle a unos 62 FPS. No pausa el juego: solo fija la cadencia.
        Uint32 frameElapsed = SDL_GetTicks() - frameStartTick;
        if (frameElapsed < 16)
            SDL_Delay(16 - frameElapsed);
    }

    if (userAvatarTexture != NULL) {
        SDL_DestroyTexture(userAvatarTexture);
        userAvatarTexture = NULL;
    }
    cleanupAppletUserAvatars();
    freeUserInfo();

    free_textures();

    // Limpiamos las fuentes dinámicas nuevas
    cleanupSimonFonts();

    if (renderer != NULL) {
        SDL_DestroyRenderer(renderer);
        renderer = NULL;
    }
    if (window != NULL) {
        SDL_DestroyWindow(window);
        window = NULL;
    }

    TTF_Quit();
    IMG_Quit();
    SDL_Quit();

    romfsExit();
    socketExit();

    return 0;
}