#include "simon_acc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Datos de la cuenta seleccionada.
char username[0x21] = {0};
bool userAnonymous = true;
char errorAccount[100] = {0};

AccountUid userID = {0};
AccountProfileBase userProfile = {0};
AccountUserData userData = {0};

u8 *userIconJpeg = NULL;
u32 userIconJpegSize = 0;
Result userIconResult = 0;

void freeUserInfo(void)
{
    free(userIconJpeg);
    userIconJpeg = NULL;
    userIconJpegSize = 0;
    userIconResult = 0;
}

static bool isValidUserId(const AccountUid *uid)
{
    return uid && (uid->uid[0] != 0 || uid->uid[1] != 0);
}

static Result initializeAccountService(bool appletMode)
{
    Result rc = accountInitialize(appletMode ? AccountServiceType_System
                                             : AccountServiceType_Application);
    if (R_FAILED(rc)) {
        snprintf(errorAccount, sizeof(errorAccount),
                 "accountInitialize (%s): 0x%x",
                 appletMode ? "Applet/acc:u1" : "Aplicacion/acc:u0", rc);
    }
    return rc;
}

// Recupera nickname, metadatos e imagen para un UID concreto.
// El servicio de cuentas debe estar inicializado al llamar a esta funcion.
static bool loadUserInfoForUid(const AccountUid *uid)
{
    Result rc;
    AccountProfile profile = {0};

    if (!isValidUserId(uid)) {
        snprintf(errorAccount, sizeof(errorAccount), "UID de usuario no valido");
        return false;
    }

    freeUserInfo();
    memset(username, 0, sizeof(username));
    memset(&userID, 0, sizeof(userID));
    memset(&userProfile, 0, sizeof(userProfile));
    memset(&userData, 0, sizeof(userData));
    userAnonymous = true;
    userID = *uid;

    rc = accountGetProfile(&profile, userID);
    if (R_FAILED(rc)) {
        snprintf(errorAccount, sizeof(errorAccount), "accountGetProfile: 0x%x", rc);
        memset(&userID, 0, sizeof(userID));
        return false;
    }

    rc = accountProfileGet(&profile, &userData, &userProfile);
    if (R_FAILED(rc)) {
        snprintf(errorAccount, sizeof(errorAccount), "accountProfileGet: 0x%x", rc);
        accountProfileClose(&profile);
        memset(&userID, 0, sizeof(userID));
        return false;
    }

    strncpy(username, userProfile.nickname, sizeof(username) - 1);
    username[sizeof(username) - 1] = '\0';
    userAnonymous = (username[0] == '\0');

    // La imagen es opcional: un fallo al leerla no invalida el perfil.
    userIconResult = accountProfileGetImageSize(&profile, &userIconJpegSize);
    if (R_SUCCEEDED(userIconResult) && userIconJpegSize > 0) {
        userIconJpeg = (u8 *)malloc(userIconJpegSize);
        if (userIconJpeg) {
            u32 loadedSize = 0;
            userIconResult = accountProfileLoadImage(&profile, userIconJpeg,
                                                     userIconJpegSize, &loadedSize);
            if (R_SUCCEEDED(userIconResult) && loadedSize > 0) {
                userIconJpegSize = loadedSize;
            } else {
                free(userIconJpeg);
                userIconJpeg = NULL;
                userIconJpegSize = 0;
            }
        } else {
            userIconJpegSize = 0;
        }
    } else {
        userIconJpegSize = 0;
    }

    accountProfileClose(&profile);
    return true;
}

bool getUserList(AccountUid *users, s32 maxUsers, s32 *totalUsers)
{
    if (!users || maxUsers <= 0 || !totalUsers) {
        snprintf(errorAccount, sizeof(errorAccount), "Parametros de lista no validos");
        return false;
    }

    memset(users, 0, sizeof(AccountUid) * (size_t)maxUsers);
    *totalUsers = 0;
    memset(errorAccount, 0, sizeof(errorAccount));

    Result rc = initializeAccountService(true);
    if (R_FAILED(rc))
        return false;

    rc = accountListAllUsers(users, maxUsers, totalUsers);
    accountExit();

    if (R_FAILED(rc)) {
        snprintf(errorAccount, sizeof(errorAccount), "accountListAllUsers: 0x%x", rc);
        *totalUsers = 0;
        return false;
    }

    // Filtramos posibles entradas vacias y compactamos la lista.
    s32 valid = 0;
    s32 limit = *totalUsers < maxUsers ? *totalUsers : maxUsers;
    for (s32 i = 0; i < limit; i++) {
        if (isValidUserId(&users[i])) {
            if (valid != i)
                users[valid] = users[i];
            valid++;
        }
    }
    *totalUsers = valid;
    return true;
}

bool getUserNickname(const AccountUid *uid, char *destination, size_t destinationSize)
{
    if (!destination || destinationSize == 0 || !isValidUserId(uid))
        return false;

    destination[0] = '\0';
    memset(errorAccount, 0, sizeof(errorAccount));

    Result rc = initializeAccountService(true);
    if (R_FAILED(rc))
        return false;

    AccountProfile profile = {0};
    AccountUserData data = {0};
    AccountProfileBase base = {0};
    rc = accountGetProfile(&profile, *uid);
    if (R_SUCCEEDED(rc)) {
        rc = accountProfileGet(&profile, &data, &base);
        accountProfileClose(&profile);
    }
    accountExit();

    if (R_FAILED(rc)) {
        snprintf(errorAccount, sizeof(errorAccount), "No se pudo leer nickname: 0x%x", rc);
        return false;
    }

    strncpy(destination, base.nickname, destinationSize - 1);
    destination[destinationSize - 1] = '\0';
    return true;
}

bool getUserInfoForUid(const AccountUid *uid)
{
    bool appletMode = (appletGetAppletType() == AppletType_LibraryApplet);
    memset(errorAccount, 0, sizeof(errorAccount));

    Result rc = initializeAccountService(appletMode);
    if (R_FAILED(rc))
        return false;

    bool result = loadUserInfoForUid(uid);
    accountExit();
    return result;
}

// Mantiene el comportamiento anterior para Application Mode.
// En Applet Mode solo selecciona automaticamente si hay un unico perfil;
// cuando hay varios, main.c debe mostrar el selector propio.
bool getUserInfo(void)
{
    Result rc;
    bool appletMode = (appletGetAppletType() == AppletType_LibraryApplet);
    AccountUid selectedUid = {0};

    freeUserInfo();
    memset(username, 0, sizeof(username));
    memset(errorAccount, 0, sizeof(errorAccount));
    memset(&userID, 0, sizeof(userID));
    memset(&userProfile, 0, sizeof(userProfile));
    memset(&userData, 0, sizeof(userData));
    userAnonymous = true;

    rc = initializeAccountService(appletMode);
    if (R_FAILED(rc))
        return false;

    rc = accountGetPreselectedUser(&selectedUid);
    if (R_FAILED(rc) || !isValidUserId(&selectedUid)) {
        memset(&selectedUid, 0, sizeof(selectedUid));
        rc = accountGetLastOpenedUser(&selectedUid);
    }

    if (R_FAILED(rc) || !isValidUserId(&selectedUid)) {
        if (appletMode) {
            AccountUid users[ACC_USER_LIST_SIZE] = {0};
            s32 total = 0;
            rc = accountListAllUsers(users, ACC_USER_LIST_SIZE, &total);
            if (R_SUCCEEDED(rc)) {
                s32 valid = 0;
                for (s32 i = 0; i < total && i < ACC_USER_LIST_SIZE; i++) {
                    if (isValidUserId(&users[i])) {
                        selectedUid = users[i];
                        valid++;
                    }
                }
                if (valid != 1) {
                    snprintf(errorAccount, sizeof(errorAccount),
                             "Se requiere selector: %d perfiles", valid);
                    accountExit();
                    return false;
                }
            } else {
                snprintf(errorAccount, sizeof(errorAccount), "accountListAllUsers: 0x%x", rc);
                accountExit();
                return false;
            }
        } else {
            PselUserSelectionSettings settings = {0};
            memset(&selectedUid, 0, sizeof(selectedUid));
            rc = pselShowUserSelector(&selectedUid, &settings);
            if (R_FAILED(rc) || !isValidUserId(&selectedUid)) {
                if (R_FAILED(rc))
                    snprintf(errorAccount, sizeof(errorAccount), "No hay usuario disponible: 0x%x", rc);
                else
                    snprintf(errorAccount, sizeof(errorAccount), "No hay un UID de usuario valido");
                accountExit();
                return false;
            }
        }
    }

    bool result = loadUserInfoForUid(&selectedUid);
    accountExit();
    return result;
}
