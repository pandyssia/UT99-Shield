/*=============================================================================
	AudioOpenAL.cpp: optional OpenAL Soft effects mixer (UT99-Shield trial).

	Switches (setprop, then restart the game unless marked live):
	  debug.ut99.openal         0 original mixer (default), 1 OpenAL Soft
	  debug.ut99.openal_mode    0 speakers, 1 headphones (full HRTF),
	                            2 headphones light (ambi1; needs a restart).
	                            0 <-> 1 is live.
	  debug.ut99.openal_reverb  0 off, 1 medium room, 2 large hall,
	                            3 alternate 1 and 2 every 2 s (room changes). Live.
	  debug.ut99.audio_stats    1 logs mixer CPU time every 10 s, tag UT99Audio. Live.
=============================================================================*/

// System headers first: the engine defines clock() as a macro.
#if defined(__ANDROID__)
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/system_properties.h>
#include <android/log.h>
#endif

#include "AudioPrivate.h"
#include "AudioOpenAL.h"

#if defined(__ANDROID__)

#include "SDL.h"

#define AL_NO_PROTOTYPES
#define ALC_NO_PROTOTYPES
#include "AL/al.h"
#include "AL/alc.h"
#include "AL/alext.h"
#include "AL/efx.h"

#define ALLOG(...) __android_log_print( ANDROID_LOG_INFO, "UT99Audio", __VA_ARGS__ )

static INT AudioProp( const char* Name, INT Default )
{
	char Prop[PROP_VALUE_MAX] = {0};
	if( __system_property_get( Name, Prop ) > 0 && Prop[0] )
		return atoi( Prop );
	return Default;
}

/*------------------------------------------------------------------------------------
	Mixer CPU statistics.
------------------------------------------------------------------------------------*/

static UBOOL  StatsOn = 0;
static INT    StatsBlocks = 0;
static double StatsStart, StatsMid, StatsEffects, StatsMusic, StatsPeak;

static double ThreadCpuSeconds()
{
	timespec Ts;
	clock_gettime( CLOCK_THREAD_CPUTIME_ID, &Ts );
	return Ts.tv_sec + Ts.tv_nsec * 1e-9;
}

static INT BlockFrames()
{
	return BufferSize / (INT)( ((AudioFormat & AUDIO_STEREO) ? 2 : 1) * sizeof(SWORD) );
}

void AudioStatsBegin()
{
	if( StatsOn )
		StatsStart = ThreadCpuSeconds();
}

void AudioStatsEffectsDone()
{
	if( StatsOn )
		StatsMid = ThreadCpuSeconds();
}

void AudioStatsEnd()
{
	const INT Frames = BlockFrames();
	if( AudioRate <= 0 || Frames <= 0 )
		return;
	if( StatsOn )
	{
		const double Effects = StatsMid - StatsStart;
		StatsEffects += Effects;
		StatsMusic   += ThreadCpuSeconds() - StatsMid;
		StatsPeak     = Effects > StatsPeak ? Effects : StatsPeak;
	}
	const INT BlocksPer10s = Max( 1, AudioRate * 10 / Frames );
	if( ++StatsBlocks < BlocksPer10s )
		return;

	if( StatsOn )
	{
		INT Playing = 0;
		for( INT i=0; i<SampleVoices; i++ )
			if( (Voices[i].State & VOICE_ACTIVE) && !(Voices[i].State & VOICE_FINISHED) )
				Playing++;
		const double Block = (double)Frames / AudioRate;
		ALLOG( "%s: effects %.2f%% of a core (peak block %.1f%%), music %.2f%%, %i voices now, %i frames/block",
			ALActive() ? "OpenAL" : "original",
			100.0 * StatsEffects / (StatsBlocks * Block), 100.0 * StatsPeak / Block,
			100.0 * StatsMusic / (StatsBlocks * Block), Playing, Frames );
	}
	StatsBlocks = 0;
	StatsEffects = StatsMusic = StatsPeak = 0.0;
	StatsOn = AudioProp( "debug.ut99.audio_stats", 0 ) != 0;
}

/*------------------------------------------------------------------------------------
	Library entry points.
------------------------------------------------------------------------------------*/

#define AL_FUNCTIONS(X) \
	X(LPALCCREATECONTEXT,            alcCreateContext) \
	X(LPALCMAKECONTEXTCURRENT,       alcMakeContextCurrent) \
	X(LPALCDESTROYCONTEXT,           alcDestroyContext) \
	X(LPALCCLOSEDEVICE,              alcCloseDevice) \
	X(LPALCGETERROR,                 alcGetError) \
	X(LPALCGETINTEGERV,              alcGetIntegerv) \
	X(LPALCLOOPBACKOPENDEVICESOFT,   alcLoopbackOpenDeviceSOFT) \
	X(LPALCISRENDERFORMATSUPPORTEDSOFT, alcIsRenderFormatSupportedSOFT) \
	X(LPALCRENDERSAMPLESSOFT,        alcRenderSamplesSOFT) \
	X(LPALCRESETDEVICESOFT,          alcResetDeviceSOFT) \
	X(LPALGETERROR,                  alGetError) \
	X(LPALGETSTRING,                 alGetString) \
	X(LPALDISTANCEMODEL,             alDistanceModel) \
	X(LPALSPEEDOFSOUND,              alSpeedOfSound) \
	X(LPALLISTENERF,                 alListenerf) \
	X(LPALGENSOURCES,                alGenSources) \
	X(LPALDELETESOURCES,             alDeleteSources) \
	X(LPALSOURCEF,                   alSourcef) \
	X(LPALSOURCE3F,                  alSource3f) \
	X(LPALSOURCEI,                   alSourcei) \
	X(LPALSOURCE3I,                  alSource3i) \
	X(LPALGETSOURCEI,                alGetSourcei) \
	X(LPALSOURCEPLAY,                alSourcePlay) \
	X(LPALSOURCESTOP,                alSourceStop) \
	X(LPALGENBUFFERS,                alGenBuffers) \
	X(LPALDELETEBUFFERS,             alDeleteBuffers) \
	X(LPALBUFFERDATA,                alBufferData) \
	X(LPALDEFERUPDATESSOFT,          alDeferUpdatesSOFT) \
	X(LPALPROCESSUPDATESSOFT,        alProcessUpdatesSOFT) \
	X(LPALGENEFFECTS,                alGenEffects) \
	X(LPALDELETEEFFECTS,             alDeleteEffects) \
	X(LPALEFFECTI,                   alEffecti) \
	X(LPALEFFECTF,                   alEffectf) \
	X(LPALGENAUXILIARYEFFECTSLOTS,   alGenAuxiliaryEffectSlots) \
	X(LPALDELETEAUXILIARYEFFECTSLOTS, alDeleteAuxiliaryEffectSlots) \
	X(LPALAUXILIARYEFFECTSLOTI,      alAuxiliaryEffectSloti)

#define AL_DECLARE(Type,Name) static Type p##Name = NULL;
AL_FUNCTIONS(AL_DECLARE)
#undef AL_DECLARE

/*------------------------------------------------------------------------------------
	State. Guarded by the audio lock.
------------------------------------------------------------------------------------*/

static void*       Library     = NULL;
static ALCdevice*  Device      = NULL;
static ALCcontext* Context     = NULL;
static ALuint      Sources[AUDIO_TOTALVOICES];
static ALuint      ReverbSlot  = 0;
static ALuint      Effects[3];			// None, medium room, large hall.
static INT         ReverbIndex = 0;
static UBOOL       Headphones  = 0;
static INT         ListenerVolume = -1;
static INT         PollBlocks  = 0;
static INT         PollCount   = 0;

// Unreal units per metre: a player is 78 units tall.
static const FLOAT UnitsPerMetre = 43.f;

// Matches the original mixer's level for a sound straight ahead: it plays each side
// at 0.5, while OpenAL Soft's stereo decoder gives 0.596.
static const FLOAT LevelMatch = 0.83f;

UBOOL ALActive()
{
	return Context != NULL;
}

static void FillAttributes( ALCint* Attr, UBOOL InHeadphones )
{
	INT i = 0;
	Attr[i++] = ALC_FORMAT_CHANNELS_SOFT;    Attr[i++] = ALC_STEREO_SOFT;
	Attr[i++] = ALC_FORMAT_TYPE_SOFT;        Attr[i++] = ALC_SHORT_SOFT;
	Attr[i++] = ALC_FREQUENCY;               Attr[i++] = AudioRate;
	Attr[i++] = ALC_OUTPUT_MODE_SOFT;        Attr[i++] = InHeadphones ? ALC_STEREO_HRTF_SOFT : ALC_STEREO_BASIC_SOFT;
	Attr[i++] = ALC_MAX_AUXILIARY_SENDS;     Attr[i++] = 1;
	Attr[i++] = 0;
}

static void LogOutputMode()
{
	ALCint Mode = 0;
	palcGetIntegerv( Device, ALC_OUTPUT_MODE_SOFT, 1, &Mode );
	ALLOG( "OpenAL output mode: %s", Mode == ALC_STEREO_HRTF_SOFT ? "headphones (HRTF)" :
		Mode == ALC_STEREO_BASIC_SOFT ? "speakers" : "other" );
}

// The resampler and the HRTF method can only be chosen in OpenAL Soft's own
// config file, which it reads once when first used.
static void WriteConfig( INT OutputMode, INT Mode )
{
	const char* Dir = SDL_AndroidGetInternalStoragePath();
	if( !Dir )
		return;
	char Path[512];
	snprintf( Path, sizeof(Path), "%s/openal-soft.conf", Dir );
	FILE* File = fopen( Path, "w" );
	if( !File )
	{
		ALLOG( "Cannot write %s; using OpenAL Soft defaults", Path );
		return;
	}
	fprintf( File, "[general]\nresampler = %s\nhrtf-mode = %s\nsources = 64\nslots = 2\n",
		(OutputMode & AUDIO_COSINE) ? "spline" : "linear", Mode == 2 ? "ambi1" : "full" );
	fclose( File );
	setenv( "ALSOFT_CONF", Path, 1 );
}

static void SetupReverb()
{
	palGenEffects( 3, Effects );
	palEffecti( Effects[0], AL_EFFECT_TYPE, AL_EFFECT_NULL );
	for( INT i=1; i<3; i++ )
	{
		const UBOOL Large = i==2;
		palEffecti( Effects[i], AL_EFFECT_TYPE, AL_EFFECT_EAXREVERB );
		palEffectf( Effects[i], AL_EAXREVERB_DENSITY,           1.0f );
		palEffectf( Effects[i], AL_EAXREVERB_DIFFUSION,         Large ? 1.0f  : 0.9f );
		palEffectf( Effects[i], AL_EAXREVERB_GAIN,              0.32f );
		palEffectf( Effects[i], AL_EAXREVERB_GAINHF,            Large ? 0.5f  : 0.6f );
		palEffectf( Effects[i], AL_EAXREVERB_DECAY_TIME,        Large ? 4.0f  : 1.5f );
		palEffectf( Effects[i], AL_EAXREVERB_DECAY_HFRATIO,     Large ? 0.5f  : 0.7f );
		palEffectf( Effects[i], AL_EAXREVERB_REFLECTIONS_GAIN,  Large ? 0.1f  : 0.25f );
		palEffectf( Effects[i], AL_EAXREVERB_REFLECTIONS_DELAY, Large ? 0.03f : 0.01f );
		palEffectf( Effects[i], AL_EAXREVERB_LATE_REVERB_GAIN,  Large ? 1.0f  : 0.8f );
		palEffectf( Effects[i], AL_EAXREVERB_LATE_REVERB_DELAY, Large ? 0.04f : 0.015f );
	}
	palGenAuxiliaryEffectSlots( 1, &ReverbSlot );
	ReverbIndex = 0;
}

static void ApplyReverb( INT Index )
{
	if( Index == ReverbIndex || !ReverbSlot )
		return;
	palAuxiliaryEffectSloti( ReverbSlot, AL_EFFECTSLOT_EFFECT, (ALint)Effects[Index] );
	ReverbIndex = Index;
}

/*------------------------------------------------------------------------------------
	Library control.
------------------------------------------------------------------------------------*/

UBOOL ALStartup( INT OutputMode )
{
	StatsOn = AudioProp( "debug.ut99.audio_stats", 0 ) != 0;
	if( Context )
		return 1;
	if( !AudioProp( "debug.ut99.openal", 0 ) )
		return 0;
	if( !(AudioFormat & AUDIO_STEREO) || !(AudioFormat & AUDIO_16BIT) )
	{
		ALLOG( "OpenAL needs 16-bit stereo output; using the original mixer" );
		return 0;
	}

	const INT Mode = AudioProp( "debug.ut99.openal_mode", 0 );
	WriteConfig( OutputMode, Mode );

	if( !Library )
		Library = dlopen( "libopenal.so", RTLD_NOW | RTLD_LOCAL );
	if( !Library )
	{
		ALLOG( "libopenal.so not loaded (%s); using the original mixer", dlerror() );
		return 0;
	}

	// Extension functions may only be reachable through alcGetProcAddress.
	LPALCGETPROCADDRESS GetProc = (LPALCGETPROCADDRESS)dlsym( Library, "alcGetProcAddress" );
	UBOOL Ok = 1;
	#define AL_LOAD(Type,Name) \
		p##Name = (Type)dlsym( Library, #Name ); \
		if( !p##Name && GetProc ) \
			p##Name = (Type)GetProc( NULL, #Name ); \
		if( !p##Name ) \
		{ \
			ALLOG( "OpenAL function missing: %s", #Name ); \
			Ok = 0; \
		}
	AL_FUNCTIONS(AL_LOAD)
	#undef AL_LOAD
	if( !Ok )
		return 0;

	Device = palcLoopbackOpenDeviceSOFT( NULL );
	if( !Device )
	{
		ALLOG( "OpenAL loopback device failed; using the original mixer" );
		return 0;
	}
	Headphones = Mode != 0;
	ALCint Attr[16];
	FillAttributes( Attr, Headphones );
	ALCcontext* NewContext = NULL;
	if( palcIsRenderFormatSupportedSOFT( Device, AudioRate, ALC_STEREO_SOFT, ALC_SHORT_SOFT ) )
		NewContext = palcCreateContext( Device, Attr );
	if( !NewContext || !palcMakeContextCurrent( NewContext ) )
	{
		ALLOG( "OpenAL context failed (0x%x) at %i Hz; using the original mixer", palcGetError( Device ), AudioRate );
		if( NewContext )
			palcDestroyContext( NewContext );
		palcCloseDevice( Device );
		Device = NULL;
		return 0;
	}

	appMemset( Sources, 0, sizeof(Sources) );
	palDistanceModel( AL_LINEAR_DISTANCE_CLAMPED );
	palListenerf( AL_METERS_PER_UNIT, 1.f / UnitsPerMetre );
	ListenerVolume = -1;
	PollBlocks = PollCount = 0;
	SetupReverb();
	const ALenum Error = palGetError();
	Context = NewContext;
	ALLOG( "OpenAL Soft active: %s, %i Hz, setup error 0x%x", palGetString( AL_VERSION ), AudioRate, Error );
	LogOutputMode();
	return 1;
}

// The mixer thread must have ended.
void ALShutdown()
{
	if( !Context )
		return;
	for( INT i=0; i<AUDIO_TOTALVOICES; i++ )
		if( Sources[i] )
			palDeleteSources( 1, &Sources[i] );
	appMemset( Sources, 0, sizeof(Sources) );
	palDeleteAuxiliaryEffectSlots( 1, &ReverbSlot );
	palDeleteEffects( 3, Effects );
	ReverbSlot = 0;
	palcMakeContextCurrent( NULL );
	palcDestroyContext( Context );
	palcCloseDevice( Device );
	Context = NULL;
	Device = NULL;
}

void ALSetSpeedOfSound( FLOAT UnitsPerSecond )
{
	if( Context )
		palSpeedOfSound( UnitsPerSecond );
}

/*------------------------------------------------------------------------------------
	Samples.
------------------------------------------------------------------------------------*/

void ALLoadSample( Sample* InSample )
{
	if( !Context || !InSample || !InSample->Data )
		return;
	const UBOOL Is16   = (InSample->Type & SAMPLE_16BIT) != 0;
	const UBOOL Stereo = (InSample->Type & SAMPLE_STEREO) != 0;
	const ALenum Format = Stereo ? (Is16 ? AL_FORMAT_STEREO16 : AL_FORMAT_STEREO8)
	                             : (Is16 ? AL_FORMAT_MONO16   : AL_FORMAT_MONO8);
	const INT Bytes = InSample->Length * (Is16 ? 2 : 1) * (Stereo ? 2 : 1);

	ALock;
	palGetError();
	ALuint Buffer = 0;
	palGenBuffers( 1, &Buffer );
	palBufferData( Buffer, Format, InSample->Data, Bytes, InSample->SamplesPerSec );
	const ALenum Error = palGetError();
	if( Error != AL_NO_ERROR )
	{
		ALLOG( "OpenAL buffer failed (0x%x): %i bytes, %i Hz; sound muted", Error, Bytes, (INT)InSample->SamplesPerSec );
		if( Buffer )
			palDeleteBuffers( 1, &Buffer );
		Buffer = 0;
	}
	InSample->ALBuffer = Buffer;
	AUnlock;

	// OpenAL has its own copy.
	appFree( InSample->Data );
	InSample->Data = NULL;
}

// Call with the audio lock held.
void ALUnloadSample( Sample* InSample )
{
	if( !Context || !InSample || !InSample->ALBuffer )
		return;
	for( INT i=0; i<AUDIO_TOTALVOICES; i++ )
	{
		if( Sources[i] && Voices[i].pSample == InSample )
		{
			palSourceStop( Sources[i] );
			palSourcei( Sources[i], AL_BUFFER, 0 );
			Voices[i].State &= ~VOICE_ACTIVE;
			Voices[i].pSample = NULL;
		}
	}
	ALuint Buffer = InSample->ALBuffer;
	palDeleteBuffers( 1, &Buffer );
	InSample->ALBuffer = 0;
}

/*------------------------------------------------------------------------------------
	Voices.
------------------------------------------------------------------------------------*/

static ALuint SourceOf( Voice* InVoice )
{
	return Context && InVoice ? Sources[InVoice - Voices] : 0;
}

static void SetParams( ALuint Source, const ALVoiceParams& P )
{
	const FLOAT Radius = Max( P.Radius, 1.f );
	// View space to OpenAL's default listener: X right, Y up, -Z forward.
	palSource3f( Source, AL_POSITION, P.X, -P.Y, -P.Z );
	palSource3f( Source, AL_VELOCITY, P.VX, -P.VY, -P.VZ );
	palSourcef( Source, AL_GAIN, Max( P.Volume, 0.f ) );
	palSourcef( Source, AL_MAX_DISTANCE, Radius );
	palSourcef( Source, AL_PITCH, Clamp( P.Pitch, 0.05f, 8.f ) );
	// Sounds closer than a tenth of their range spread out instead of jumping sides.
	palSourcef( Source, AL_SOURCE_RADIUS, 0.1f * Radius );
}

Voice* ALStartVoice( INT VoiceIndex, Sample* InSample, const ALVoiceParams& Params )
{
	if( !Context || VoiceIndex < 0 || VoiceIndex >= AUDIO_TOTALVOICES || !InSample )
		return NULL;

	ALock;
	Voice* V = &Voices[VoiceIndex];
	ALuint& Source = Sources[VoiceIndex];
	if( !Source )
	{
		palGetError();
		palGenSources( 1, &Source );
		if( palGetError() != AL_NO_ERROR )
			Source = 0;
		if( Source )
		{
			palSourcef( Source, AL_REFERENCE_DISTANCE, 0.f );
			palSourcef( Source, AL_ROLLOFF_FACTOR, 1.f );
			// Reverb fades with distance like the sound itself.
			palSourcef( Source, AL_ROOM_ROLLOFF_FACTOR, 1.f );
			palSource3i( Source, AL_AUXILIARY_SEND_FILTER, (ALint)ReverbSlot, 0, AL_FILTER_NULL );
		}
	}

	V->State |= VOICE_ACTIVE;
	V->State &= ~VOICE_FINISHED;
	V->pSample = InSample;
	V->StereoVoice = NULL;
	V->PlayPosition = 0;
	V->StartTime = V->LastTime = appSeconds();
	if( Source && InSample->ALBuffer )
	{
		palSourceStop( Source );
		palSourcei( Source, AL_BUFFER, (ALint)InSample->ALBuffer );
		palSourcei( Source, AL_LOOPING, (InSample->Type & SAMPLE_LOOPED) ? AL_TRUE : AL_FALSE );
		SetParams( Source, Params );
		palSourcePlay( Source );
	}
	else
	{
		V->State |= VOICE_FINISHED;
	}
	AUnlock;
	return V;
}

void ALUpdateVoice( Voice* InVoice, const ALVoiceParams& Params )
{
	ALock;
	if( ALuint Source = SourceOf( InVoice ) )
		SetParams( Source, Params );
	AUnlock;
}

void ALStopVoice( Voice* InVoice )
{
	if( ALuint Source = SourceOf( InVoice ) )
		palSourceStop( Source );
}

void ALStopAllVoices()
{
	if( !Context )
		return;
	for( INT i=0; i<AUDIO_TOTALVOICES; i++ )
		if( Sources[i] )
			palSourceStop( Sources[i] );
}

void ALUpdatePlayPosition( Voice* InVoice )
{
	if( ALuint Source = SourceOf( InVoice ) )
	{
		ALint Offset = 0;
		palGetSourcei( Source, AL_SAMPLE_OFFSET, &Offset );
		InVoice->PlayPosition = Offset;
	}
}

void ALBeginUpdates()
{
	if( Context )
		palDeferUpdatesSOFT();
}

void ALEndUpdates()
{
	if( Context )
		palProcessUpdatesSOFT();
}

/*------------------------------------------------------------------------------------
	Mixer thread.
------------------------------------------------------------------------------------*/

void ALMixerThreadStart()
{
#if defined(__arm__)
	// OpenAL Soft enables flush-to-zero on x86 only. Without it, fading reverb
	// tails can run into slow denormal numbers.
	if( Context )
	{
		unsigned int Fpscr;
		__asm__ __volatile__( "vmrs %0, fpscr" : "=r"(Fpscr) );
		Fpscr |= 1u << 24;
		__asm__ __volatile__( "vmsr fpscr, %0" : : "r"(Fpscr) );
	}
#endif
}

// Reads the live switches about once a second.
static void PollSwitches( INT Frames )
{
	if( ++PollBlocks < Max( 1, AudioRate / Frames ) )
		return;
	PollBlocks = 0;
	PollCount++;

	INT Reverb = Clamp( AudioProp( "debug.ut99.openal_reverb", 0 ), 0, 3 );
	if( Reverb == 3 )
		Reverb = 1 + ((PollCount / 2) & 1);
	ApplyReverb( Reverb );

	const UBOOL WantHeadphones = AudioProp( "debug.ut99.openal_mode", 0 ) != 0;
	if( WantHeadphones != Headphones )
	{
		// Safe here only: a loopback device has no thread of its own, so this must
		// not overlap alcRenderSamplesSOFT.
		Headphones = WantHeadphones;
		ALCint Attr[16];
		FillAttributes( Attr, Headphones );
		if( !palcResetDeviceSOFT( Device, Attr ) )
			ALLOG( "OpenAL mode change failed: 0x%x", palcGetError( Device ) );
		LogOutputMode();
	}
}

// Call with the audio lock held.
void ALRender( void* Buffer, INT Bytes )
{
	const INT Frames = Bytes / (INT)(2 * sizeof(SWORD));
	if( !Context || Frames <= 0 )
		return;

	PollSwitches( Frames );
	if( SampleVolume != ListenerVolume )
	{
		ListenerVolume = SampleVolume;
		palListenerf( AL_GAIN, LevelMatch * SampleVolume / 127.f );
	}

	palcRenderSamplesSOFT( Device, Buffer, Frames );

	for( INT i=0; i<SampleVoices; i++ )
	{
		Voice& V = Voices[i];
		if( Sources[i] && (V.State & VOICE_ACTIVE) && !(V.State & VOICE_FINISHED) )
		{
			ALint State = AL_STOPPED;
			palGetSourcei( Sources[i], AL_SOURCE_STATE, &State );
			if( State == AL_STOPPED )
			{
				V.State |= VOICE_FINISHED;
				V.State &= ~VOICE_ACTIVE;
			}
		}
	}
}

#else

UBOOL	ALStartup( INT ) { return 0; }
void	ALShutdown() {}
UBOOL	ALActive() { return 0; }
void	ALSetSpeedOfSound( FLOAT ) {}
void	ALLoadSample( Sample* ) {}
void	ALUnloadSample( Sample* ) {}
Voice*	ALStartVoice( INT, Sample*, const ALVoiceParams& ) { return NULL; }
void	ALUpdateVoice( Voice*, const ALVoiceParams& ) {}
void	ALStopVoice( Voice* ) {}
void	ALStopAllVoices() {}
void	ALUpdatePlayPosition( Voice* ) {}
void	ALBeginUpdates() {}
void	ALEndUpdates() {}
void	ALMixerThreadStart() {}
void	ALRender( void*, INT ) {}
void	AudioStatsBegin() {}
void	AudioStatsEffectsDone() {}
void	AudioStatsEnd() {}

#endif
