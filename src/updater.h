#pragma once
#include <windows.h>
#include <stdbool.h>
#define WM_APP_UPDATE_READY (WM_APP + 2)
/* Starts the background checker. When a new version has been downloaded,
   verified and swapped in, it posts WM_APP_UPDATE_READY to `notify` with
   wParam = pointer to a static wide string holding the new version. */
void updater_start(HWND notify);
void updater_check_now(void);
void updater_cleanup_old_files(void);
/* True once a new version is on disk and only a restart is needed. */
bool updater_update_ready(void);
/* What the updater is doing right now, for the main window. */
typedef enum { UPD_IDLE, UPD_CHECKING, UPD_DOWNLOADING, UPD_INSTALLING, UPD_READY, UPD_UPTODATE, UPD_FAILED } UpdPhase;
UpdPhase updater_phase(void);
int updater_progress(void);   /* 0..100 while downloading */
const wchar_t *updater_status(void);
