/* FGX: forced into every OpenTyrian TU (fcc -include) by the FGX build only.
 *
 * A program's globals all live in one 64 KB data bank, and OpenTyrian's come
 * to 451 KB.  The big tables move to banks of their own, allocated before
 * anything else runs (fgx_far_init, fgx_far.c): each name below stands for
 * the whole object reached through a pointer, so every use -- weapons[i].x,
 * sizeof(weapons), &megaData1.mainmap[y][x] -- keeps its meaning, and the
 * declaration `JE_WeaponType weapons[N];' declares the pointer. */
#ifndef FGX_PORT_H
#define FGX_PORT_H

#define weapons      (*weapons_p)
#define enemyDat     (*enemyDat_p)
#define megaData1    (*megaData1_p)
#define megaData2    (*megaData2_p)
#define megaData3    (*megaData3_p)
#define sprite_table (*sprite_table_p)
#define eventRec     (*eventRec_p)
#define weaponPort   (*weaponPort_p)
#define playerShotData (*playerShotData_p)
#define saveFiles    (*saveFiles_p)
#define explosions   (*explosions_p)
#define enemyShot    (*enemyShot_p)
#define mt_global    (*mt_global_p)
/* palettes (palette.h) and the helptext tables (helptext.h) are row pointers
 * under __FGX__; game_menu.c's cube and
 * starlib.c's star are file statics, moved by their own files' hooks. */

/* JE_loadMap's two big locals (tyrian2.c) */
extern unsigned char (*fgx_mapBuf_p)[15 * 600];
extern unsigned char (*fgx_picbuf_p)[320 * 200];

void fgx_far_init(void);
/* Zeroed storage from the far banks, for an object that cannot be named here
 * (a file static); called from fgx_far_init by the file's own hook. */
void *fgx_far_alloc(unsigned long size);

/* abs() in line: libc's is a far call into the shared library, and the
 * collision tests make dozens a tick.  The argument is converted to int as a
 * call would convert it; no call site has side effects (checked: 57 uses).
 * <stdlib.h> comes first so that its prototype is read before the macro. */
#include <stdlib.h>
#define abs(n) (((int)(n)) < 0 ? -((int)(n)) : ((int)(n)))

/* A whole screen is 64,000 bytes, and FGX's memcpy before December 2026
 * copied two of anything over 32 KB. */
#include <string.h>
void *fgx_memcpy(void *to, const void *from, unsigned int n);   /* fgx_far.c */
int fgx_cube_step(int by, int into);                            /* fgx_sdl.c */
#define memcpy fgx_memcpy

#endif
