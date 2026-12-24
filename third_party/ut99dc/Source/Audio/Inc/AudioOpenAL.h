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
	FLOAT	Spread;		// Size of the source: closer than this it surrounds the listener.
	FLOAT	Pitch;
	FLOAT	Muffle;		// 0 clear, 1 fully behind a wall.
};

// One room, in the units of AL_EFFECT_EAXREVERB.
struct ALReverbRoom
{
	FLOAT	Gain, GainHF;
	FLOAT	DecayTime, DecayHFRatio;
	FLOAT	ReflectionsGain, ReflectionsDelay;
	FLOAT	LateGain, LateDelay;
	FLOAT	Density, Diffusion;
	FLOAT	AirGainHF;
	UBOOL	DecayHFLimit;
};

// Sound output modes.
enum { ALOUT_Speakers=0, ALOUT_Headphones=1, ALOUT_HeadphonesHQ=2 };

// Reads an Android system property; Default if it is not set.
INT		AudioOption( const char* Name, INT Default );
void	AudioLog( const char* Format, ... );
// Set by the launcher code when audio goes to headphones or Bluetooth.
UBOOL	AudioHeadphonesConnected();

// Library control, game thread only. Both may run while the mixer thread runs, but
// no sample may be loaded: each mixer keeps sample data in its own form.
UBOOL	ALStartup( INT OutputMode );
void	ALShutdown();
void	ALSetOutput( INT Output );					// Applied by the mixer thread.
void	ALSetReverb( const ALReverbRoom* Room );	// NULL: off.
void	ALSetReverbVolume( FLOAT Volume );			// 1: as authored, at most 2.
UBOOL	ALActive();
UBOOL	ALHeadphones();								// OpenAL is on, with a headphone output.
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

// Batches changes made by the game thread. ALBeginUpdates also marks finished voices.
void	ALBeginUpdates();
void	ALEndUpdates();

// Mixer thread only. ALRender must be called without the audio lock: the game thread
// holds that lock while it updates sounds. Returns 0 if OpenAL is off.
void	ALMixerThreadStart();
UBOOL	ALRender( void* Buffer, INT Bytes );

// Mixer CPU statistics (debug.ut99.audio_stats 1), for both mixers.
void	AudioStatsBegin();
void	AudioStatsEffectsDone();
void	AudioStatsEnd();
void	AudioStatsLateBlock();						// The device had run out of queued sound.
void	AudioStatsClipped( INT Samples );
void	AudioStatsUpdate( DOUBLE Seconds );			// Game thread: time spent in Update.

// Rooms (AudioReverb.cpp): System/Reverb.txt, else the reverb set in the map's zones.
void	RoomReset();
UBOOL	RoomFind( ULevel* Level, const FVector& Location, ALReverbRoom& Room, INT& RoomId );
void	RoomGeneric( ALReverbRoom& Room );

#endif
