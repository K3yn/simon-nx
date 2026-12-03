#ifndef SIMON_ACC_H
#define SIMON_ACC_H

#include <switch.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

// Datos recuperados del perfil de Nintendo Switch.
extern char username[0x21];
extern bool userAnonymous;
extern char errorAccount[100];

extern AccountUid userID;
extern AccountProfileBase userProfile;
extern AccountUserData userData;

// Imagen de perfil original en formato JPEG. La memoria pertenece a este
// modulo y se libera con freeUserInfo().
extern u8 *userIconJpeg;
extern u32 userIconJpegSize;
extern Result userIconResult;

// Recupera el usuario preseleccionado/ultimo abierto. En Applet Mode, si hay
// varios perfiles y no existe usuario predeterminado, devuelve false.
bool getUserInfo(void);

// Lista los perfiles registrados (usa acc:u1). maxUsers es la capacidad de
// users; totalUsers devuelve el numero de UID validos encontrados.
bool getUserList(AccountUid *users, s32 maxUsers, s32 *totalUsers);

// Lee el nickname de un UID sin cambiar el perfil global seleccionado.
bool getUserNickname(const AccountUid *uid, char *destination, size_t destinationSize);

// Carga nickname, datos e imagen de un UID concreto.
bool getUserInfoForUid(const AccountUid *uid);

void freeUserInfo(void);

#endif
