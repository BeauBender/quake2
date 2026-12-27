/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * A server with one client for a test of the client (level_server.c): the
 * real netchan and the real server functions, over the loopback. A file
 * that includes client.h cannot include server.h, so what a test needs of
 * it is here.
 *
 * =======================================================================
 */

#ifndef YQ2_TESTS_UNIT_LEVEL_SERVER_H
#define YQ2_TESTS_UNIT_LEVEL_SERVER_H

/* The files the server has, and the client does not. The first is the size
   of a sound, and longer than the exchange for a level's strings. */
#define LS_DIR "sound/f267"
#define LS_FILES 2
extern const char *const ls_names[LS_FILES];
extern const int ls_sizes[LS_FILES];
int ls_byte(int file, int at);

/* a deathmatch server with sv_optimize_mp_loadtime, and its files */
void ls_start(int optimize);
void ls_stop(void);

/* a level change, as SV_Map does it: 59 models, 119 sounds, a status bar of
   382 characters, 100 baselines. SV_Map says "changing" before it loads the
   map and "reconnect" after it: ls_changing is the first by itself, for a
   test that has the client read it before the second, and ls_level the load
   and the second, with the first in the same message if it did not go yet. */
void ls_changing(void);
void ls_level(void);

void ls_read(void); /* the packets that came, as SV_ReadPackets does */
void ls_send(void); /* what is due to the client, but no frame of the game */

/* whether a server gives the file out to a client that asks for it (FIX537);
   needs no ls_start */
int ls_gives(const char *name);

int ls_begun(void);    /* the client has begun the level */
int ls_ignored(void);  /* it has not asked for the level, or for more of it, in
                          1000 sends: nothing will bring it in */
int ls_has_open(void); /* a download is not at its end */
const char *ls_string(int i);
const entity_state_t *ls_baseline(int i);

#endif
