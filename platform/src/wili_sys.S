/* Import records for the wili_sys kernel helper library, exported alongside
 * me_lab by the loaded kernel bridge PRX. */
.set noreorder
#include "pspimport.s"
IMPORT_START "wili_sys",0x40090000
IMPORT_FUNC "wili_sys",0xE3096BA9,wiliSysGetVolume
IMPORT_FUNC "wili_sys",0x60273486,wiliSysCheckTvCable
IMPORT_FUNC "wili_sys",0x2713AA52,wiliSysSetTvOut
IMPORT_FUNC "wili_sys",0x6E6B2C5B,wiliSysSetTvTracePath
