/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307,
 * USA.
 *
 * =======================================================================
 *
 * This file implements an interface to stb_vorbis.c for decoding
 * OGG/Vorbis files. Strongly spoken this file isn't part of the sound
 * system but part of the main client. It justs converts Vorbis streams
 * into normal, raw Wave stream which are injected into the backends as
 * if they were normal "raw" samples. At this moment only background
 * music playback and in theory .cin movie file playback is supported.
 *
 * =======================================================================
 */

#ifndef _WIN32
#include <sys/time.h>
#endif

#include <errno.h>

#include "../header/client.h"
#include "header/local.h"
#include "header/vorbis.h"

#define STB_VORBIS_NO_PUSHDATA_API
#include "header/stb_vorbis.h"

static cvar_t *ogg_pausewithgame;       /* Pause music when the game is paused */
static cvar_t *ogg_enabled;       /* Backend is enabled */
static cvar_t *ogg_shuffle;       /* Shuffle playback */
static cvar_t *ogg_ignoretrack0;  /* Toggle track 0 playing */
static cvar_t *ogg_volume;        /* Music volume. */
static int ogg_curfile;           /* Index of currently played file. */
static int ogg_numsamples;        /* Number of sambles read from the current file */
static int ogg_silent;            /* Files in a row that ended without a sample, in one OGG_Stream() */
static int ogg_mapcdtrack;        /* Index of current map cdtrack */
static ogg_status_t ogg_status;   /* Status indicator. */
static stb_vorbis *ogg_file;      /* Ogg Vorbis file. */
static qboolean ogg_started;      /* Initialization flag. */
static qboolean ogg_mutemusic;    /* Mute music */

enum { MAX_NUM_OGGTRACKS = 128 };
static char* ogg_tracks[MAX_NUM_OGGTRACKS];
static int ogg_maxfileindex;

enum GameType {
	other, // incl. baseq2
	xatrix,
	rogue
};

static struct {
	qboolean saved;
	int curfile;
	int numsamples;
} ogg_saved_state;

static void
OGG_TogglePlayback(void);

// --------

/*
 * The GOG version of Quake2 has the music tracks in music/TrackXX.ogg
 * That music/ dir is next to baseq2/ (not in it) and contains Track02.ogg to Track21.ogg
 * There
 * - Track02 to Track11 correspond to Quake2 (baseq2) CD tracks 2-11
 * - Track12 to Track21 correspond to the Ground Zero (rogue) addon's CD tracks 2-11
 * - The "The Reckoning" (xatrix) addon also had 11 tracks, that were a mix of the ones
 *   from the main game (baseq2) and the rogue addon.
 *   See below how the CD track is mapped to GOG track numbers
 */
static int getMappedGOGtrack(int track, enum GameType gameType)
{
	if(track <= 0)
	{
		return 0;
	}

	if(track == 1)
	{
		return 0; // 1 is illegal (=> data track on CD), 0 means "no track"
	}

	if(gameType == other)
	{
		return track;
	}

	if(gameType == rogue)
	{
		return track + 10;
	}

	// apparently it's xatrix => map the track to the corresponding TrackXX.ogg from GOG
	switch(track)
	{
		case  2: return 9;  // baseq2 9
		case  3: return 13; // rogue  3
		case  4: return 14; // rogue  4
		case  5: return 7;  // baseq2 7
		case  6: return 16; // rogue  6
		case  7: return 2;  // baseq2 2
		case  8: return 15; // rogue  5
		case  9: return 3;  // baseq2 3
		case 10: return 4;  // baseq2 4
		case 11: return 18; // rogue  8
		default:
			return track;
	}
}

/*
 * Load list of Ogg Vorbis files in "music/".
 */
void
OGG_InitTrackList(void)
{
	for (int i=0; i<MAX_NUM_OGGTRACKS; ++i)
	{
		if (ogg_tracks[i] != NULL)
		{
			free(ogg_tracks[i]);
			ogg_tracks[i] = NULL;
		}
	}

	ogg_maxfileindex = 0;

	const char* potMusicDirs[3] = {0};
	char gameMusicDir[MAX_QPATH] = {0}; // e.g. "xatrix/music"
	cvar_t* gameCvar = Cvar_Get("game", "", CVAR_LATCH | CVAR_SERVERINFO);

	if (gameCvar->string[0] == '\0' || strcmp(BASEDIRNAME, gameCvar->string) == 0)
	{
		// baseq2 => only 2 dirs in searchPath
		potMusicDirs[0] = BASEDIRNAME "/music/"; // baseq2/music/
		potMusicDirs[1] = "music/"; // global music dir (GOG)
		potMusicDirs[2] = NULL;
	}
	else
	{
		// some other mod/addon
		snprintf(gameMusicDir, MAX_QPATH, "%s/music/", gameCvar->string);
		potMusicDirs[0] = gameMusicDir; // $mod/music/
		potMusicDirs[1] = "music/"; // global music dir (GOG)
		potMusicDirs[2] = BASEDIRNAME "/music/"; // baseq2/music/
	}

	enum GameType gameType = other;

	if (strcmp("xatrix", gameCvar->string) == 0)
	{
		gameType = xatrix;
	}
	else if (strcmp("rogue", gameCvar->string) == 0)
	{
		gameType = rogue;
	}

	for (int potMusicDirIdx = 0; potMusicDirIdx < ARRLEN(potMusicDirs); ++potMusicDirIdx)
	{
		const char* musicDir = potMusicDirs[potMusicDirIdx];

		if (musicDir == NULL)
		{
			break;
		}

		for (const char* rawPath = FS_GetNextRawPath(NULL); rawPath != NULL; rawPath = FS_GetNextRawPath(rawPath))
		{
			char fullMusicPath[MAX_OSPATH] = {0};
			snprintf(fullMusicPath, MAX_OSPATH, "%s/%s", rawPath, musicDir);

			if(!Sys_IsDir(fullMusicPath))
			{
				continue;
			}

			char testFileName[MAX_OSPATH];

			/* the simple case (like before: $mod/music/02.ogg - 11.ogg or whatever) */
			snprintf(testFileName, MAX_OSPATH, "%s02.ogg", fullMusicPath);

			if(Sys_IsFile(testFileName))
			{
				int i;

				ogg_tracks[2] = strdup(testFileName);

				for(i = 3; i < MAX_NUM_OGGTRACKS; ++i)
				{
					snprintf(testFileName, MAX_OSPATH, "%s%02i.ogg", fullMusicPath, i);

					if(Sys_IsFile(testFileName))
					{
						ogg_tracks[i] = strdup(testFileName);
						ogg_maxfileindex = i;
					}
				}

				return;
			}

			/* the GOG case: music/Track02.ogg to Track21.ogg */
			snprintf(testFileName, MAX_OSPATH, "%sTrack%02i.ogg",
				fullMusicPath, getMappedGOGtrack(8, gameType));

			if(Sys_IsFile(testFileName))
			{
				int i;

				for(i = 2; i < MAX_NUM_OGGTRACKS; ++i)
				{
					int gogTrack = getMappedGOGtrack(i, gameType);

					snprintf(testFileName, MAX_OSPATH, "%sTrack%02i.ogg", fullMusicPath, gogTrack);

					if(Sys_IsFile(testFileName))
					{
						ogg_tracks[i] = strdup(testFileName);
						ogg_maxfileindex = i;
					}
				}

				return;
			}

			/* the ReRelease case: music/track02.ogg to track79.ogg */
			snprintf(testFileName, MAX_OSPATH, "%strack%02i.ogg",
				fullMusicPath, getMappedGOGtrack(8, gameType));

			if(Sys_IsFile(testFileName))
			{
				int i;

				for(i = 2; i < MAX_NUM_OGGTRACKS; ++i)
				{
					int gogTrack = getMappedGOGtrack(i, gameType);

					snprintf(testFileName, MAX_OSPATH, "%strack%02i.ogg", fullMusicPath, gogTrack);

					if(Sys_IsFile(testFileName))
					{
						ogg_tracks[i] = strdup(testFileName);
						ogg_maxfileindex = i;
					}
				}

				return;
			}
		}
	}

	/* if tracks have been found above, we would've returned there */
	Com_Printf("No Ogg Vorbis music tracks have been found, so there will be no music.\n");
}

// --------

/*
 * Closes the current file. ogg_file is NULL
 * wherever no track plays or is paused.
 */
static void
OGG_CloseFile(void)
{
	stb_vorbis_close(ogg_file);
	ogg_file = NULL;
	ogg_status = STOP;
}

/*
 * Opens a music file and starts it. curfile is its number in the
 * list, or 0. Any other music was stopped before.
 */
static void
OGG_OpenFile(FILE *f, const char *name, int curfile)
{
	int res = 0;

	// fclose is not required on error with close_on_free=true
	ogg_file = stb_vorbis_open_file(f, true, &res, NULL);

	if (ogg_file == NULL)
	{
		Com_Printf("OGG_PlayTrack: '%s' is not a valid Ogg Vorbis file (error %i).\n",
			name, res);
		return;
	}

	/* It counts as a file with no sound in it: OGG_Read()
	   ends it, and the music goes on as after any other. */
	if (!S_StreamPlayable(ogg_file->sample_rate, ogg_file->channels))
	{
		Com_Printf("OGG_PlayTrack: '%s' cannot be played (%u Hz, %i channels).\n",
			name, ogg_file->sample_rate, ogg_file->channels);
	}

	/* Play file. */
	ogg_curfile = curfile;
	ogg_numsamples = 0;
	ogg_status = PLAY;
}

/*
 * How many files in a row may end without a sample before the music
 * stops: none where the same file would follow, or no file; one after a
 * file played by its name; else as many as the list can hold, so that
 * each track had its turn.
 */
static int
OGG_MaxSilent(void)
{
	const int playback = ogg_shuffle->value;

	if (playback != 2 && playback != 3)
	{
		return 0;
	}

	return (ogg_curfile > 0) ? ogg_maxfileindex : 1;
}

/*
 * Play a portion of the currently opened file.
 */
void
static OGG_Read(void)
{
	short samples[4096];
	float volume = (ogg_mutemusic == true) ? 0.0f : ogg_volume->value;

	int read_samples = 0;

	if (S_StreamPlayable(ogg_file->sample_rate, ogg_file->channels))
	{
		read_samples = stb_vorbis_get_samples_short_interleaved(ogg_file, ogg_file->channels, samples,
			ARRLEN(samples));
	}

	if (read_samples > 0)
	{
		ogg_numsamples += read_samples;

		S_RawSamples(read_samples, ogg_file->sample_rate, sizeof(short), ogg_file->channels,
			(byte *)samples, volume);
	}
	else
	{
		// We cannot call OGG_Stop() here. It flushes the sample
		// queue. Instead we
		// just set the OGG state to stop and open a new file. The new
		// files content is added to the sample queue after the remaining
		// samples from the old file.
		OGG_CloseFile();
		ogg_silent = (ogg_numsamples == 0) ? ogg_silent + 1 : 0;
		ogg_numsamples = 0;

		if (ogg_silent > OGG_MaxSilent())
		{
			Com_Printf("No music: no sound in the files.\n");
			return;
		}

		OGG_PlayTrack(va("%d", ogg_curfile), false, false);
	}
}

/*
 * Stream music.
 */
void
OGG_Stream(void)
{
	if (!ogg_started)
	{
		return;
	}

	/* OGG playback was disabled since the last package frame.
	   Shutdown the backend to stop all playing tracks and to
	   prevend OGG_PLayTrack() from starting new ones. */
	if (ogg_enabled->value != 1)
	{
		OGG_Shutdown();
		return;
	}

	if (ogg_pausewithgame->modified)
	{
		if ((ogg_pausewithgame->value == 0 && ogg_status == PAUSE) ||
		    (ogg_pausewithgame->value == 1 && ogg_status == PLAY))
		{
			OGG_TogglePlayback();
		}

		ogg_pausewithgame->modified = false;
	}

	if (ogg_status == PLAY)
	{
		{
			if (sound_started == SS_SDL)
			{
				/* Read that number samples into the buffer, that
				   were played since the last call to this function.
				   This keeps the buffer at all times at an "optimal"
				   fill level. A track that ends with none to
				   follow stops the music (TASK379), and so
				   do files with no sound in them (FIX540). */
				ogg_silent = 0;

				while (ogg_status == PLAY &&
					paintedtime + MAX_RAW_SAMPLES - 2048 > s_rawend)
				{
					OGG_Read();
				}

				ogg_silent = 0;
			}
		}
	}

	if (ogg_status == PLAY && ogg_shuffle->modified)
	{
		// Shuffle was modified before last track finished.
		ogg_shuffle->modified = false;
	}
	else if (ogg_status == STOP && ogg_shuffle->modified)
	{
		// If fullscreen console, clear the map cdtrack.
		if (cls.state == ca_disconnected)
		{
			ogg_mapcdtrack = 0;			// Track 0 means "stop music".
		}

		// Ogg playback has stopped and shuffle was modified, play the map cdtrack.
		ogg_shuffle->modified = false;
		OGG_PlayTrack(va("%d", ogg_mapcdtrack), true, true);
	}
}

// --------

/*
 * play the ogg file that corresponds to the CD track with the given number
 */
void
OGG_PlayTrack(const char *track, qboolean cdtrack, qboolean immediate)
{
	const char *path = NULL;
	char name[MAX_OSPATH];
	int trackNo;

	if (sound_started == SS_NOT)
	{
		return; // sound is not initialized
	}

	if (ogg_started == false)
	{
		return;
	}

	/* A track is a bare file name under music/. The name can come from
	   the server (CS_CDTRACK), so it must not leave that directory. A
	   refused name skips only the open below; the track number handling
	   after the loop (track 0 stops the music) still runs, as for a
	   track that was not found. */
	qboolean trackValid = FS_TrackNameValid(track);

	if (!trackValid && track != NULL && track[0] != '\0')
	{
		Com_DPrintf("%s: refusing track name: %.64s\n", __func__, track);
	}

	while (trackValid)
	{
		FILE* f;

		path = FS_NextPath(path);

		if (!path)
		{
			break;
		}

		Com_sprintf(name, sizeof(name), "%s/music/%s", path, track);

		/* Open ogg vorbis file. */
		f = Q_fopen(name, "rb");
		if (f == NULL)
		{
			continue;
		}

		/* Stop running or paused music. */
		OGG_Stop();

		OGG_OpenFile(f, name, 0);
		return;
	}

	trackNo = (int)strtol(track, (char **)NULL, 10);

	// Track 0 means "stop music".
	if (trackNo == 0)
	{
		if(ogg_ignoretrack0->value == 0)
		{
			OGG_Stop();
			return;
		}

		// Special case: If ogg_ignoretrack0 is 0 we stopped the music (see above)
		// and ogg_curfile is still holding the last track played (track >1). So
		// this triggers and we return. If ogg_ignoretrack is 1 we didn't stop the
		// music, as soon as the tracks ends OGG_Read() starts it over. Until here
		// everything's okay.
		// But if ogg_ignoretrack0 is 1, the game was just restarted and a save game
		// load send us trackNo 0, we would end up without music. Since we have no
		// way to get the last track before trackNo 0 was set just fall through and
		// shuffle a random track (see below).
		if (ogg_curfile > 0)
		{
			return;
		}
	}

	if (cdtrack == true)			// the map cdtrack.
	{
		ogg_mapcdtrack = trackNo;
	}

	int playback = ogg_shuffle->value;
	int curtrack = 0;

	// If loading a map, restarting sound or video, the ogg backend or console issued
	// a playtrack or no tracks have been played, apply shuffle parameters to the next
	// track.
	if ((immediate == false && (cls.state == ca_connecting || cls.state == ca_connected)) ||
		 immediate == true || ogg_curfile == -1)
	{
		curtrack = trackNo;
		playback = 0;
	}
	else
	{
		curtrack = ogg_curfile;
	}

	int newtrack = 0;

	// A random track had no sound in it: go through the list from
	// there, so that every other track has its turn.
	if (playback == 3 && ogg_silent > 0 && curtrack > 0)
	{
		playback = 2;
	}

	// These must match those in menu.c - Options_MenuInit().
	switch (playback)
	{
	case 0:			// default
	{
		newtrack = curtrack;
	} break;
	case 1:			// play once
	{
		return;
	} break;
	case 2:			// sequential
	{
		newtrack = (curtrack + 1) % (ogg_maxfileindex + 1) != 0 ? (curtrack + 1) : 2;
	} break;
	case 3:			// random
	{
		newtrack = (randk() % (ogg_maxfileindex - 1) + 2);
		newtrack = (newtrack == curtrack) ? newtrack + 1 : newtrack;
		newtrack = (newtrack > ogg_maxfileindex) ? 2 : newtrack;
	} break;
	}

	trackNo = newtrack;

	if (ogg_maxfileindex == -1)
	{
		return; // no ogg files at all, ignore this silently instead of printing warnings all the time
	}

	if ((trackNo < 2) || (trackNo > ogg_maxfileindex))
	{
		Com_Printf("%s: %d out of range.\n", __func__, trackNo);
		return;
	}

	if (ogg_tracks[trackNo] == NULL)
	{
		Com_Printf("%s: Don't have a .ogg file for track %d\n",
			__func__, trackNo);
	}

	/* Check running music. */
	if (ogg_status == PLAY)
	{
		if (ogg_curfile == trackNo)
		{
			return;
		}
		else
		{
			OGG_Stop();
		}
	}

	if (ogg_tracks[trackNo] == NULL)
	{
		Com_Printf("%s: I don't have a file for track %d!\n",
			__func__, trackNo);

		return;
	}

	/* Open ogg vorbis file. */
	FILE* f = Q_fopen(ogg_tracks[trackNo], "rb");

	if (f == NULL)
	{
		Com_Printf("%s: could not open file %s for track %d: %s.\n",
			__func__, ogg_tracks[trackNo], trackNo, strerror(errno));
		ogg_tracks[trackNo] = NULL;

		return;
	}

	/* Paused music is still open. */
	OGG_Stop();

	OGG_OpenFile(f, ogg_tracks[trackNo], trackNo);
}

// ----

/*
 * List Ogg Vorbis files and print current playback state.
 */
static void
OGG_Info(void)
{
	Com_Printf("Tracks:\n");

	for (int i = 2; i <= ogg_maxfileindex; i++)
	{
		if(ogg_tracks[i])
		{
			Com_Printf(" - %02d %s\n", i, ogg_tracks[i]);
		}
		else
		{
			Com_Printf(" - %02d <none>\n", i);
		}
	}

	Com_Printf("Total: %d Ogg/Vorbis files.\n", ogg_maxfileindex+1);

	switch (ogg_status)
	{
		case PLAY:
			Com_Printf("State: Playing file %d (%s) at %i samples.\n",
			           ogg_curfile, ogg_tracks[ogg_curfile], stb_vorbis_get_sample_offset(ogg_file));
			break;

		case PAUSE:
			Com_Printf("State: Paused file %d (%s) at %i samples.\n",
			           ogg_curfile, ogg_tracks[ogg_curfile], stb_vorbis_get_sample_offset(ogg_file));
			break;

		case STOP:
			if (ogg_curfile == -1)
			{
				Com_Printf("State: Stopped.\n");
			}
			else
			{
				Com_Printf("State: Stopped file %d (%s).\n", ogg_curfile, ogg_tracks[ogg_curfile]);
			}

			break;
	}
}

/*
 * Stop playing the current file.
 */
void
OGG_Stop(void)
{
	if (ogg_status == STOP)
	{
		return;
	}

	OGG_CloseFile();
}

/*
 * Pause or resume playback.
 */
static void
OGG_TogglePlayback(void)
{
	if (ogg_status == PLAY)
	{
		ogg_status = PAUSE;
	}
	else if (ogg_status == PAUSE)
	{
		ogg_status = PLAY;
	}
}

/*
 * Prints a help message for the 'ogg' cmd.
 */
static void
OGG_HelpMsg(void)
{
	Com_Printf("Unknown sub command %s\n\n", Cmd_Argv(1));
	Com_Printf("Commands:\n");
	Com_Printf(" - info: Print information about playback state and tracks\n");
	Com_Printf(" - play <track>: Play track number <track>\n");
	Com_Printf(" - stop: Stop playback\n");
	Com_Printf(" - toggle: Toggle pause\n");
	Com_Printf(" - mute: Mute playback\n");
}

/*
 * The 'ogg' cmd. Gives some control and information about the playback state.
 */
static void
OGG_Cmd(void)
{
	if (Cmd_Argc() < 2)
	{
		OGG_HelpMsg();
		return;
	}

	if (Q_stricmp(Cmd_Argv(1), "info") == 0)
	{
		OGG_Info();
	}
	else if (Q_stricmp(Cmd_Argv(1), "mute") == 0)
	{
	    ogg_mutemusic = !ogg_mutemusic;
	}
	else if (Q_stricmp(Cmd_Argv(1), "play") == 0)
	{
		if (Cmd_Argc() != 3)
		{
			Com_Printf("ogg play <track> : Play <track>");
			return;
		}

		OGG_PlayTrack(Cmd_Argv(2), false, true);
	}
	else if (Q_stricmp(Cmd_Argv(1), "skip") == 0)
	{
		char curtrack[4];
		snprintf(curtrack, sizeof(curtrack), "%i", ogg_curfile);
		OGG_Stop();
		OGG_PlayTrack(curtrack, false, false);
	}
	else if (Q_stricmp(Cmd_Argv(1), "stop") == 0)
	{
		OGG_Stop();
	}
	else if (Q_stricmp(Cmd_Argv(1), "toggle") == 0)
	{
		OGG_TogglePlayback();
	}
	else
	{
		OGG_HelpMsg();
	}
}

/*
 * Saves the current state of the subsystem.
 */
void
OGG_SaveState(void)
{
	if (ogg_enabled->value != 1 || ogg_status != PLAY)
	{
		ogg_saved_state.saved = false;
		return;
	}

	ogg_saved_state.saved = true;
	ogg_saved_state.curfile = ogg_curfile;
	ogg_saved_state.numsamples = ogg_numsamples;
}

/*
 * Recover the previously saved state.
 */
void
OGG_RecoverState(void)
{
	if (ogg_enabled->value != 1 || ogg_saved_state.saved != true)
	{
		return;
	}

	// The track is asked for at once (immediate), so OGG_PlayTrack()
	// does no shuffling, and ogg_shuffle stays as it is (TASK379).
	OGG_PlayTrack(va("%d", ogg_saved_state.curfile), false, true);

	// No track was opened: ogg_file is NULL.
	if (ogg_status != PLAY)
	{
		return;
	}

	stb_vorbis_seek_frame(ogg_file, ogg_saved_state.numsamples);
	ogg_numsamples = ogg_saved_state.numsamples;
}

/*
 * Returns ogg status.
 */
int
OGG_Status(void)
{
	return ogg_status;
}
// --------

/*
 * Initialize the Ogg Vorbis subsystem.
 */
void
OGG_Init(void)
{
	// Cvars
	ogg_pausewithgame = Cvar_Get("ogg_pausewithgame", "0", CVAR_ARCHIVE);
	ogg_shuffle = Cvar_Get("ogg_shuffle", "0", CVAR_ARCHIVE);
	ogg_ignoretrack0 = Cvar_Get("ogg_ignoretrack0", "0", CVAR_ARCHIVE);
	ogg_volume = Cvar_Get("ogg_volume", "0.7", CVAR_ARCHIVE);
	ogg_enabled = Cvar_Get("ogg_enable", "1", CVAR_ARCHIVE);

	if (ogg_enabled->value != 1)
	{
		return;
	}

	// Commands
	Cmd_AddCommand("ogg", OGG_Cmd);

	// Global variables
	ogg_curfile = -1;
	ogg_numsamples = 0;
	ogg_status = STOP;

	ogg_mapcdtrack = 0;

	ogg_mutemusic = false;
	ogg_started = true;
}

/*
 * Shutdown the Ogg Vorbis subsystem.
 */
void
OGG_Shutdown(void)
{
	if (!ogg_started)
	{
		return;
	}

	// Music must be stopped.
	OGG_Stop();

	// Free file list.
	for(int i=0; i<MAX_NUM_OGGTRACKS; ++i)
	{
		if(ogg_tracks[i] != NULL)
		{
			free(ogg_tracks[i]);
			ogg_tracks[i] = NULL;
		}
	}
	ogg_maxfileindex = 0;

	// Remove console commands
	Cmd_RemoveCommand("ogg");

	ogg_started = false;
}

void
OGG_LoadAsWav(char *filename, wavinfo_t *info, void **buffer)
{
	void * temp_buffer = NULL;
	int size = FS_LoadFile(filename, &temp_buffer);
	short *final_buffer = NULL;
	stb_vorbis * ogg2wav_file = NULL;
	int res = 0;

	if (!temp_buffer)
	{
		/* no such file */
		return;
	}

	/* load vorbis file from memory */
	ogg2wav_file = stb_vorbis_open_memory(temp_buffer, size, &res, NULL);
	if (ogg2wav_file != NULL)
	{
		int read_samples = 0;
		int read_frames = 0;

		/* The length is an unsigned value from the file header, and
		   the sound is cached whole, so it is bounded in 64 bit, with
		   the rate and channels, before anything is allocated. */
		if (!S_VorbisWavinfo(stb_vorbis_stream_length_in_samples(ogg2wav_file),
				ogg2wav_file->sample_rate, ogg2wav_file->channels, info))
		{
			Com_Printf("%s: unusable or too long Vorbis stream\n", filename);
			stb_vorbis_close(ogg2wav_file);
			FS_FreeFile(temp_buffer);
			return;
		}

		/* alloc memory for uncompressed wav */
		final_buffer = Z_Malloc(info->samples * sizeof(short));

		/* load sampleas to buffer */
		read_samples = stb_vorbis_get_samples_short_interleaved(
			ogg2wav_file, info->channels, final_buffer,
			info->samples);

		if (read_samples > 0)
		{
			read_frames = read_samples;

			/* fix sample list size*/
			if ((read_samples * info->channels) != info->samples)
			{
				Com_DPrintf("%s: incorrect size: %d != %d\n",
					filename, info->samples, read_samples * info->channels);
			}

			/* the decoded info must describe the buffer */
			if (!S_VorbisDecoded(info, read_frames))
			{
				Com_Printf("%s: bad decoded Vorbis stream\n", filename);
				Z_Free(final_buffer);
				final_buffer = NULL;
				memset(info, 0, sizeof(*info));
				stb_vorbis_close(ogg2wav_file);
				FS_FreeFile(temp_buffer);
				return;
			}

			/* copy to final result */
			*buffer = final_buffer;
		}
		else
		{
			/* something is going wrong */
			Z_Free(final_buffer);
			final_buffer = NULL;
		}

	}

	if (ogg2wav_file)
	{
		stb_vorbis_close(ogg2wav_file);
	}

	FS_FreeFile(temp_buffer);
}
