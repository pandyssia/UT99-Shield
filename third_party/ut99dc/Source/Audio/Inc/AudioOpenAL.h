/*=============================================================================
	AudioOpenAL.h: optional OpenAL Soft effects mixer (UT99-Shield trial).

	OpenAL Soft renders sound effects into MixBuffer in loopback mode. Music,
	the mixer thread and the SDL output are unchanged. The library is opened at
	run time; if it is missing or disabled, every function here is a no-op and
	the original mixer is used. See docs/openal-soft.md.
=============================================================================*/

#ifndef UT99_AUDIO_OPENAL_H
#define UT99_AUDIO_OPENAL_H

// Position and velocity are in view space, as produced by FCoords:
// X right, Y down, Z forward, in Unreal units.
struct ALVoiceParams
{
	FLOAT	X, Y, Z;
	FLOAT	VX, VY, VZ;
	FLOAT	Volume;
	FLOAT	Radius;
	FLOAT	Pitch;
};

// Library control. ALStartup must run after OpenAudio and before samples load.
UBOOL	ALStartup( INT OutputMode );
void	ALShutdown();
UBOOL	ALActive();
void	ALSetSpeedOfSound( FLOAT UnitsPerSecond );

// Samples. ALLoadSample moves the sample data into an OpenAL buffer.
void	ALLoadSample( Sample* InSample );
void	ALUnloadSample( Sample* InSample );

// Voices. VoiceIndex is zero based.
Voice*	ALStartVoice( INT VoiceIndex, Sample* InSample, const ALVoiceParams& Params );
void	ALUpdateVoice( Voice* InVoice, const ALVoiceParams& Params );
void	ALStopVoice( Voice* InVoice );
void	ALStopAllVoices();
void	ALUpdatePlayPosition( Voice* InVoice );

// Batches changes made by the game thread. Call with the audio lock held.
void	ALBeginUpdates();
void	ALEndUpdates();

// Mixer thread only.
void	ALMixerThreadStart();
void	ALRender( void* Buffer, INT Bytes );

// Mixer CPU statistics (debug.ut99.audio_stats 1), for both mixers.
void	AudioStatsBegin();
void	AudioStatsEffectsDone();
void	AudioStatsEnd();

#endif
