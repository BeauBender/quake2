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
 * The sound backend's choice of audio driver (FIX437, holding FIX407):
 * SDL_BackendInit and SDL_BackendShutdown of src/client/sound/sdl.c,
 * included whole and called in the order S_Shutdown and S_Init call them
 * for snd_restart. SDL is a stand-in here that keeps the hint and notes
 * the driver each start of the audio subsystem was asked for; as in SDL,
 * a value in the environment beats every hint below the override
 * priority. No audio device is opened. What sdl.c does not reach from
 * these two is left out of the test binary by the linker (TEST_LDFLAGS).
 *
 * =======================================================================
 */

#include "test.h"

/* the mixer's entry points, which stub_client_full.c stubs for the rest
   of the suite */
#define SDL_BackendInit Real_BackendInit
#define SDL_BackendShutdown Real_BackendShutdown
#define SDL_Cache Real_Cache
#define SDL_ClearBuffer Real_ClearBuffer
#define SDL_RawSamples Real_RawSamples
#define SDL_SoundInfo Real_SoundInfo
#define SDL_Spatialize Real_Spatialize
#define SDL_Update Real_Update

#include "../../src/client/sound/sdl.c"

/* for test_ogg.c, which puts music and films into the real queue */
void
Real_RawSamplesAt(int speed, int samples, int rate, int width, int channels, const byte *data, float volume)
{
	const int was = sound.speed;

	sound.speed = speed;
	Real_RawSamples(samples, rate, width, channels, data, volume);
	sound.speed = was;
}

static char d_hint[64];                 /* the hint's value */
static bool d_set;                      /* there is a hint, even an empty one */
static char d_asked[64];                /* the driver the last start asked for */
static const char *d_env;               /* SDL_AUDIO_DRIVER in the environment */
static bool d_up;                       /* the audio subsystem runs */

bool
SDL_SetHintWithPriority(const char *name, const char *value, SDL_HintPriority priority)
{
	T_EQ_STR(name, "SDL_AUDIO_DRIVER");

	if (d_env && priority < SDL_HINT_OVERRIDE)
	{
		return false;
	}

	Q_strlcpy(d_hint, value, sizeof(d_hint));
	d_set = true;
	return true;
}

bool
SDL_ResetHint(const char *name)
{
	T_EQ_STR(name, "SDL_AUDIO_DRIVER");
	d_set = false;
	return true;
}

SDL_InitFlags
SDL_WasInit(SDL_InitFlags flags)
{
	return d_up ? flags : 0;
}

bool
SDL_Init(SDL_InitFlags flags)
{
	T_EQ_INT(flags, SDL_INIT_AUDIO);
	Q_strlcpy(d_asked, d_set ? d_hint : (d_env ? d_env : "SDL's own"), sizeof(d_asked));
	d_up = true;
	return true;
}

void
SDL_QuitSubSystem(SDL_InitFlags flags)
{
	T_EQ_INT(flags, SDL_INIT_AUDIO);
	d_up = false;
}

const char *
SDL_GetCurrentAudioDriver(void)
{
	return d_asked;
}

const char *
SDL_GetError(void)
{
	return "";
}

SDL_AudioStream *
SDL_OpenAudioDeviceStream(SDL_AudioDeviceID devid, const SDL_AudioSpec *spec,
		SDL_AudioStreamCallback callback, void *userdata)
{
	return (SDL_AudioStream *)d_asked;
}

SDL_AudioDeviceID
SDL_GetAudioStreamDevice(SDL_AudioStream *s)
{
	return 1;
}

bool
SDL_ResumeAudioDevice(SDL_AudioDeviceID devid)
{
	return true;
}

bool
SDL_PauseAudioDevice(SDL_AudioDeviceID devid)
{
	return true;
}

bool
SDL_PutAudioStreamData(SDL_AudioStream *s, const void *buf, int len)
{
	return true;
}

void
SDL_DestroyAudioStream(SDL_AudioStream *s)
{
}

/* The driver SDL is asked for by a start of the sound with this
   s_sdldriver. */
static const char *
start_with(const char *driver)
{
	Cvar_Set("s_sdldriver", driver);
	d_asked[0] = '\0';

	T_CHECK(SDL_BackendInit());
	SDL_BackendShutdown();
	T_CHECK(!d_up);

	return d_asked;
}

static void
restarts(void *arg)
{
	static cvar_t underwater, gain, volume = { .value = 1 };

	(void)arg;
	s_underwater = &underwater;
	s_underwater_gain_hf = &gain;
	s_volume = &volume;
	Cvar_Get("s_sdldriver", "auto", CVAR_ARCHIVE);

	T_EQ_STR(start_with("auto"), "SDL's own");
	T_EQ_STR(start_with("dummy"), "dummy");
	T_EQ_STR(start_with("disk"), "disk");
	T_EQ_STR(start_with("auto"), "SDL's own");

	/* the player's own environment: the cvar is above it, "auto" is not */
	d_env = "coreaudio";
	T_EQ_STR(start_with("dummy"), "dummy");
	T_EQ_STR(start_with("auto"), "coreaudio");
}

/* in a child, so the backend's state does not reach the other sound tests */
TEST(snd_driver_follows_the_cvar_at_a_restart)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(restarts, NULL, out, sizeof(out)), 0);
}
