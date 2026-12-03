#ifndef simon_savegame_H
#define simon_savegame_H

#define SAVEPATH "sdmc:/switch/Simon-NX/"
#define SAVEFILE "simon_save.dat"

extern struct stat s;
extern int err;
extern const char* savepath;
extern char filename[37];
extern char linea[100];

// Ranking activo, utilizado por la logica y la pantalla SCORES.
extern char namePlayer[3][12];
extern u16 highscore[3];

void generaSaveGame(void);
int leeSaveGame(void);
void saveNewHighscore(void);
void setHighscoreMode(int mode);

#endif
