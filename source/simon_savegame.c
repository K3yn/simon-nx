#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <sys/stat.h>
#include "simon_savegame.h"

#define HIGHSCORE_MODE_COUNT 3
#define HIGHSCORE_PLAYER_COUNT 3
#define HIGHSCORE_NAME_SIZE 12

// El identificador permite distinguir el formato nuevo del archivo antiguo.
static const char SAVE_MAGIC[8] = {'S','I','M','O','N','N','X','5'};

struct stat s;
int err;
const char* savepath;
char filename[37];
char linea[100];

// Ranking activo: Easy=0, Medium=1, Hard=2.
char namePlayer[3][12];
u16 highscore[3];

// Los tres rankings persistentes se guardan juntos en simon_save.dat.
static char allNames[HIGHSCORE_MODE_COUNT][HIGHSCORE_PLAYER_COUNT][HIGHSCORE_NAME_SIZE];
static u16 allScores[HIGHSCORE_MODE_COUNT][HIGHSCORE_PLAYER_COUNT];
static int activeMode = 0;

static int preparaRutaSaveGame(void)
{
    savepath = SAVEPATH;
    err = stat(SAVEPATH, &s);

    if (err == -1 || !S_ISDIR(s.st_mode))
        savepath = "./";

    int length = snprintf(filename, sizeof(filename), "%s%s", savepath, SAVEFILE);
    if (length < 0 || (size_t)length >= sizeof(filename))
    {
        filename[0] = '\0';
        return 1;
    }
    return 0;
}

static void guardaRankingActivoEnMemoria(void)
{
    memcpy(allNames[activeMode], namePlayer, sizeof(namePlayer));
    memcpy(allScores[activeMode], highscore, sizeof(highscore));
}

static void cargaRankingActivoDesdeMemoria(void)
{
    memcpy(namePlayer, allNames[activeMode], sizeof(namePlayer));
    memcpy(highscore, allScores[activeMode], sizeof(highscore));
}

void setHighscoreMode(int mode)
{
    if (mode < 0 || mode >= HIGHSCORE_MODE_COUNT)
        return;

    // Conserva cualquier cambio del modo anterior antes de cambiar de pestaña.
    guardaRankingActivoEnMemoria();
    activeMode = mode;
    cargaRankingActivoDesdeMemoria();
}

static int escribeSaveGame(void)
{
    if (preparaRutaSaveGame() != 0)
        return 1;

    guardaRankingActivoEnMemoria();

    FILE* save = fopen(filename, "wb");
    if (!save)
        return 1;

    int ok = 1;
    if (fwrite(SAVE_MAGIC, sizeof(SAVE_MAGIC), 1, save) != 1)
        ok = 0;
    if (ok && fwrite(allScores, sizeof(allScores), 1, save) != 1)
        ok = 0;
    if (ok && fwrite(allNames, sizeof(allNames), 1, save) != 1)
        ok = 0;
    if (fclose(save) != 0)
        ok = 0;

    return ok ? 0 : 1;
}

static void inicializaRankingsDeDemostracion(void)
{
    // Cada dificultad comienza con jugadores ficticios diferentes.
    static const char* demoNames[HIGHSCORE_MODE_COUNT][HIGHSCORE_PLAYER_COUNT] = {
        {"Alex", "Luna", "Max"},
        {"Mario", "Pauline", "Browser"},
        {"Yoshi", "Peach", "Toad"}
    };
    static const u16 demoScores[HIGHSCORE_PLAYER_COUNT] = {5, 4, 3};

    for (int mode = 0; mode < HIGHSCORE_MODE_COUNT; mode++)
    {
        for (int player = 0; player < HIGHSCORE_PLAYER_COUNT; player++)
        {
            snprintf(allNames[mode][player], HIGHSCORE_NAME_SIZE, "%s", demoNames[mode][player]);
            allScores[mode][player] = demoScores[player];
        }
    }
}

void generaSaveGame(void)
{
    inicializaRankingsDeDemostracion();

    activeMode = 0;
    cargaRankingActivoDesdeMemoria();
    escribeSaveGame();
}

int leeSaveGame(void)
{
    if (preparaRutaSaveGame() != 0)
        return 1;

    FILE* save = fopen(filename, "rb");
    if (!save)
        return 1;

    char magic[sizeof(SAVE_MAGIC)] = {0};
    size_t magicRead = fread(magic, 1, sizeof(magic), save);
    int ok = 1;

    if (magicRead == sizeof(magic) && memcmp(magic, SAVE_MAGIC, sizeof(magic)) == 0)
    {
        // Formato actual: tres dificultades independientes (version 5).
        u16 loadedScores[HIGHSCORE_MODE_COUNT][HIGHSCORE_PLAYER_COUNT] = {{0}};
        char loadedNames[HIGHSCORE_MODE_COUNT][HIGHSCORE_PLAYER_COUNT][HIGHSCORE_NAME_SIZE] = {{{0}}};

        if (fread(loadedScores, sizeof(loadedScores), 1, save) != 1)
            ok = 0;
        if (ok && fread(loadedNames, sizeof(loadedNames), 1, save) != 1)
            ok = 0;

        if (ok)
        {
            memcpy(allScores, loadedScores, sizeof(allScores));
            memcpy(allNames, loadedNames, sizeof(allNames));
        }
    }
    else
    {
        // Cualquier formato anterior se sustituye por los rankings ficticios
        // de demostracion. No se migra el ranking antiguo ni los datos V3 vacios.
        inicializaRankingsDeDemostracion();
    }

    if (fclose(save) != 0)
        ok = 0;

    if (!ok)
        return 1;

    // Evita nombres sin terminador si el archivo estuviera dañado.
    for (int mode = 0; mode < HIGHSCORE_MODE_COUNT; mode++)
        for (int player = 0; player < HIGHSCORE_PLAYER_COUNT; player++)
            allNames[mode][player][HIGHSCORE_NAME_SIZE - 1] = '\0';

    activeMode = 0;
    cargaRankingActivoDesdeMemoria();

    // Escribe el formato actual; los archivos anteriores quedan sustituidos
    // por los tres rankings de demostracion. Los archivos actuales conservan sus datos.
    return escribeSaveGame();
}

void saveNewHighscore(void)
{
    escribeSaveGame();
}
