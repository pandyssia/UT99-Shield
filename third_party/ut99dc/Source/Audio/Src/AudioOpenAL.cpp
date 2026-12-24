/*=============================================================================
	AudioOpenAL.cpp: optional OpenAL Soft effects mixer (UT99-Shield trial).

	The menu settings (UGenericAudioSubsystem) drive this. For tests, these system
	properties override them, live:
	  debug.ut99.openal            0 original mixer, 1 OpenAL Soft
	  debug.ut99.openal_mode       0 speakers, 1 headphones, 2 headphones HQ
	  debug.ut99.openal_reverb     0 off, 1 map rooms, 2 always
	  debug.ut99.openal_occlusion  0 off, 1 on
	  debug.ut99.audio_stats       1 logs mixer CPU time every 10 s, tag UT99Audio
=============================================================================*/

// System headers first: the engine defines clock() as a macro.
#if defined(__ANDROID__)
#include <dlfcn.h>
#include <jni.h>
#include <pthread.h>
#include <stdarg.h>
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

void AudioLog( const char* Format, ... )
{
	va_list Args;
	va_start( Args, Format );
	__android_log_vprint( ANDROID_LOG_INFO, "UT99Audio", Format, Args );
	va_end( Args );
}

// Written by the Android UI thread.
static volatile UBOOL HeadphonesConnected = 0;

extern "C" JNIEXPORT void JNICALL Java_com_ast_ut99_GameActivity_nativeAudioHeadphones( JNIEnv*, jclass, jboolean Connected )
{
	HeadphonesConnected = Connected ? 1 : 0;
}

UBOOL AudioHeadphonesConnected()
{
	return HeadphonesConnected;
}

INT AudioOption( const char* Name, INT Default )
{
	char Prop[PROP_VALUE_MAX] = {0};
	if( __system_property_get( Name, Prop ) > 0 && Prop[0] )
		return atoi( Prop );
	return Default;
}

/*------------------------------------------------------------------------------------
	Mixer CPU statistics.
------------------------------------------------------------------------------------*/

static FLOAT  MuffleOf( INT VoiceIndex );
static UBOOL  StatsOn = 0;
static INT    StatsBlocks = 0;
static double StatsStart, StatsMid, StatsEffects, StatsMusic, StatsPeak;
static INT    StatsLate = 0, StatsClipped = 0;
// Written by the game thread; a torn read only spoils one line of statistics.
static volatile INT   GameFrames = 0, GameSlow = 0;
static volatile FLOAT GameUpdate = 0.f, GameUpdatePeak = 0.f, GameFramePeak = 0.f;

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

void AudioStatsLateBlock()
{
	StatsLate++;
}

void AudioStatsClipped( INT Samples )
{
	StatsClipped += Samples;
}

void AudioStatsUpdate( DOUBLE Seconds )
{
	static DOUBLE Last = 0.0;
	const DOUBLE Now = appSeconds();
	const FLOAT Frame = Last > 0.0 ? (FLOAT)(Now - Last) : 0.f;
	Last = Now;
	if( !StatsOn )
		return;
	GameFrames = GameFrames + 1;
	GameUpdate = GameUpdate + (FLOAT)Seconds;
	if( Seconds > GameUpdatePeak )
		GameUpdatePeak = (FLOAT)Seconds;
	if( Frame > GameFramePeak )
		GameFramePeak = Frame;
	if( Frame > 0.025f )
		GameSlow = GameSlow + 1;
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
		INT Playing = 0, Muffled = 0;
		for( INT i=0; i<SampleVoices; i++ )
			if( (Voices[i].State & VOICE_ACTIVE) && !(Voices[i].State & VOICE_FINISHED) )
			{
				Playing++;
				if( MuffleOf( i ) > 0.f )
					Muffled++;
			}
		const double Block = (double)Frames / AudioRate;
		ALLOG( "%s: effects %.2f%% of a core (peak block %.1f%%), music %.2f%%, %i voices now (%i muffled), %i frames/block",
			ALActive() ? "OpenAL" : "original",
			100.0 * StatsEffects / (StatsBlocks * Block), 100.0 * StatsPeak / Block,
			100.0 * StatsMusic / (StatsBlocks * Block), Playing, Muffled, Frames );
		const INT GF = Max( 1, (INT)GameFrames );
		ALLOG( "  late blocks %i, samples over full scale %i; game thread: sound update %.3f ms (peak %.2f), %.1f fps, %i frames over 25 ms, longest %.0f ms",
			StatsLate, StatsClipped, 1000.f * GameUpdate / GF, 1000.f * GameUpdatePeak,
			GF / (StatsBlocks * Block), (INT)GameSlow, 1000.f * GameFramePeak );
	}
	StatsBlocks = 0;
	StatsEffects = StatsMusic = StatsPeak = 0.0;
	StatsLate = StatsClipped = 0;
	GameFrames = GameSlow = 0;
	GameUpdate = GameUpdatePeak = GameFramePeak = 0.f;
	StatsOn = AudioOption( "debug.ut99.audio_stats", 0 ) != 0;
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
	X(LPALGENFILTERS,                alGenFilters) \
	X(LPALDELETEFILTERS,             alDeleteFilters) \
	X(LPALFILTERI,                   alFilteri) \
	X(LPALFILTERF,                   alFilterf) \
	X(LPALEFFECTI,                   alEffecti) \
	X(LPALEFFECTF,                   alEffectf) \
	X(LPALGENAUXILIARYEFFECTSLOTS,   alGenAuxiliaryEffectSlots) \
	X(LPALDELETEAUXILIARYEFFECTSLOTS, alDeleteAuxiliaryEffectSlots) \
	X(LPALAUXILIARYEFFECTSLOTI,      alAuxiliaryEffectSloti) \
	X(LPALAUXILIARYEFFECTSLOTF,      alAuxiliaryEffectSlotf)

#define AL_DECLARE(Type,Name) static Type p##Name = NULL;
AL_FUNCTIONS(AL_DECLARE)
#undef AL_DECLARE

/*------------------------------------------------------------------------------------
	State. Used by the game thread, except where noted.

	The mixer thread renders under RenderLock alone. The game thread holds the audio
	lock while it updates all sounds, and OpenAL Soft allows source and buffer calls
	during rendering, so neither thread waits for the other. RenderLock is for what
	OpenAL Soft does not allow: destroying the device or context while it renders.
------------------------------------------------------------------------------------*/

static pthread_mutex_t RenderLock = PTHREAD_MUTEX_INITIALIZER;

static void*       Library     = NULL;
static ALCdevice*  Device      = NULL;
static ALCcontext* Context     = NULL;
static ALuint      Sources[AUDIO_TOTALVOICES];
static ALuint      ReverbSlot  = 0;
static ALuint      Effect      = 0;
static ALuint      Filter      = 0;			// Copied by a source when it is assigned.
static FLOAT       Muffles[AUDIO_TOTALVOICES];
static UBOOL       ReverbOn    = 0;
static FLOAT       ReverbVolume = 1.f;
static volatile INT Output     = ALOUT_Speakers;	// Changed by the mixer thread.
static volatile INT WantOutput = ALOUT_Speakers;
static INT         ListenerVolume = -1;				// Mixer thread.

// Added to our build of OpenAL Soft (tools/openal-hrtf-mode.patch): "hrtf-mode" and
// "hrtf-size" are otherwise read from the config file only once.
static void (*SetHrtf)( int Order, int Size ) = NULL;

// Both headphone modes filter every sound on its own (order 0). The standard one uses
// half the filter length.
static void ChooseHrtf()
{
	if( SetHrtf )
		SetHrtf( 0, Output == ALOUT_HeadphonesHQ ? 0 : 32 );
}

// Unreal units per metre: a player is 78 units tall.
static const FLOAT UnitsPerMetre = 43.f;

// Matches the original mixer's level for a sound straight ahead: it plays each side
// at 0.5, while OpenAL Soft's stereo decoder gives 0.596.
static const FLOAT LevelMatch = 0.83f;

static FLOAT MuffleOf( INT VoiceIndex )
{
	return Context && Sources[VoiceIndex] ? Muffles[VoiceIndex] : 0.f;
}

UBOOL ALActive()
{
	return Context != NULL;
}

UBOOL ALHeadphones()
{
	return Context != NULL && Output != ALOUT_Speakers;
}

static void FillAttributes( ALCint* Attr )
{
	INT i = 0;
	Attr[i++] = ALC_FORMAT_CHANNELS_SOFT;    Attr[i++] = ALC_STEREO_SOFT;
	Attr[i++] = ALC_FORMAT_TYPE_SOFT;        Attr[i++] = ALC_SHORT_SOFT;
	Attr[i++] = ALC_FREQUENCY;               Attr[i++] = AudioRate;
	Attr[i++] = ALC_OUTPUT_MODE_SOFT;        Attr[i++] = Output != ALOUT_Speakers ? ALC_STEREO_HRTF_SOFT : ALC_STEREO_BASIC_SOFT;
	Attr[i++] = ALC_MAX_AUXILIARY_SENDS;     Attr[i++] = 1;
	Attr[i++] = 0;
}

static void LogOutputMode()
{
	ALCint Mode = 0;
	palcGetIntegerv( Device, ALC_OUTPUT_MODE_SOFT, 1, &Mode );
	ALLOG( "OpenAL output mode: %s", Mode == ALC_STEREO_BASIC_SOFT ? "speakers" : Mode != ALC_STEREO_HRTF_SOFT ? "other" :
		Output == ALOUT_HeadphonesHQ ? "headphones HQ" : "headphones" );
}

// The resampler can only be chosen in OpenAL Soft's own config file, which it reads
// once when first used.
static void WriteConfig( INT OutputMode )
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
	fprintf( File, "[general]\nresampler = %s\nsources = 64\nslots = 2\n",
		(OutputMode & AUDIO_COSINE) ? "spline" : "linear" );
	fclose( File );
	setenv( "ALSOFT_CONF", Path, 1 );
}

static void SetupEffects()
{
	palGenFilters( 1, &Filter );
	palFilteri( Filter, AL_FILTER_TYPE, AL_FILTER_LOWPASS );
	palGenEffects( 1, &Effect );
	palGenAuxiliaryEffectSlots( 1, &ReverbSlot );
	palAuxiliaryEffectSlotf( ReverbSlot, AL_EFFECTSLOT_GAIN, 0.5f*ReverbVolume );
	ReverbOn = 0;
}

// A slot's gain ends at 1, so rooms are set twice as loud and the slot halves them.
void ALSetReverbVolume( FLOAT Volume )
{
	Volume = Clamp( Volume, 0.f, 2.f );
	if( Volume == ReverbVolume )
		return;
	ReverbVolume = Volume;
	if( !Context )
		return;
	ALock;
	palAuxiliaryEffectSlotf( ReverbSlot, AL_EFFECTSLOT_GAIN, 0.5f*Volume );
	AUnlock;
}

void ALSetReverb( const ALReverbRoom* Room )
{
	if( !Context || !ReverbSlot || (!Room && !ReverbOn) )
		return;
	ALock;
	palGetError();
	if( Room )
	{
		palEffecti( Effect, AL_EFFECT_TYPE, AL_EFFECT_EAXREVERB );
		palEffectf( Effect, AL_EAXREVERB_DENSITY,             Clamp( Room->Density, 0.f, 1.f ) );
		palEffectf( Effect, AL_EAXREVERB_DIFFUSION,           Clamp( Room->Diffusion, 0.f, 1.f ) );
		palEffectf( Effect, AL_EAXREVERB_GAIN,                Clamp( 2.f*Room->Gain, 0.f, 1.f ) );	// See ALSetReverbVolume.
		palEffectf( Effect, AL_EAXREVERB_GAINHF,              Clamp( Room->GainHF, 0.f, 1.f ) );
		palEffectf( Effect, AL_EAXREVERB_DECAY_TIME,          Clamp( Room->DecayTime, 0.1f, 20.f ) );
		palEffectf( Effect, AL_EAXREVERB_DECAY_HFRATIO,       Clamp( Room->DecayHFRatio, 0.1f, 2.f ) );
		palEffectf( Effect, AL_EAXREVERB_REFLECTIONS_GAIN,    Clamp( Room->ReflectionsGain, 0.f, 3.16f ) );
		palEffectf( Effect, AL_EAXREVERB_REFLECTIONS_DELAY,   Clamp( Room->ReflectionsDelay, 0.f, 0.3f ) );
		palEffectf( Effect, AL_EAXREVERB_LATE_REVERB_GAIN,    Clamp( Room->LateGain, 0.f, 10.f ) );
		palEffectf( Effect, AL_EAXREVERB_LATE_REVERB_DELAY,   Clamp( Room->LateDelay, 0.f, 0.1f ) );
		palEffectf( Effect, AL_EAXREVERB_AIR_ABSORPTION_GAINHF, Clamp( Room->AirGainHF, 0.892f, 1.f ) );
		palEffecti( Effect, AL_EAXREVERB_DECAY_HFLIMIT,       Room->DecayHFLimit ? AL_TRUE : AL_FALSE );
	}
	else
	{
		palEffecti( Effect, AL_EFFECT_TYPE, AL_EFFECT_NULL );
	}
	palAuxiliaryEffectSloti( ReverbSlot, AL_EFFECTSLOT_EFFECT, (ALint)Effect );
	const ALenum Error = palGetError();
	if( Error != AL_NO_ERROR )
		ALLOG( "OpenAL reverb change failed: 0x%x", Error );
	ReverbOn = Room != NULL;
	AUnlock;
}

void ALSetOutput( INT InOutput )
{
	WantOutput = InOutput;
}

/*------------------------------------------------------------------------------------
	Library control.
------------------------------------------------------------------------------------*/

UBOOL ALStartup( INT OutputMode )
{
	StatsOn = AudioOption( "debug.ut99.audio_stats", 0 ) != 0;
	if( Context )
		return 1;
	if( !(AudioFormat & AUDIO_STEREO) || !(AudioFormat & AUDIO_16BIT) )
	{
		ALLOG( "OpenAL needs 16-bit stereo output; using the original mixer" );
		return 0;
	}

	WriteConfig( OutputMode );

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
	SetHrtf = (void (*)(int,int))dlsym( Library, "ut99SetHrtf" );

	Device = palcLoopbackOpenDeviceSOFT( NULL );
	if( !Device )
	{
		ALLOG( "OpenAL loopback device failed; using the original mixer" );
		return 0;
	}
	Output = WantOutput;
	ChooseHrtf();
	ALCint Attr[16];
	FillAttributes( Attr );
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
	SetupEffects();
	const ALenum Error = palGetError();
	// The mixer thread uses OpenAL from here on.
	pthread_mutex_lock( &RenderLock );
	Context = NewContext;
	pthread_mutex_unlock( &RenderLock );
	ALLOG( "OpenAL Soft active: %s, %i Hz, setup error 0x%x", palGetString( AL_VERSION ), AudioRate, Error );
	LogOutputMode();
	return 1;
}

void ALShutdown()
{
	if( !Context )
		return;
	// The mixer thread checks Context with the lock held.
	pthread_mutex_lock( &RenderLock );
	ALCcontext* OldContext = Context;
	Context = NULL;
	pthread_mutex_unlock( &RenderLock );
	for( INT i=0; i<AUDIO_TOTALVOICES; i++ )
		if( Sources[i] )
			palDeleteSources( 1, &Sources[i] );
	appMemset( Sources, 0, sizeof(Sources) );
	palDeleteAuxiliaryEffectSlots( 1, &ReverbSlot );
	palDeleteEffects( 1, &Effect );
	palDeleteFilters( 1, &Filter );
	ReverbSlot = Effect = Filter = 0;
	palcMakeContextCurrent( NULL );
	palcDestroyContext( OldContext );
	palcCloseDevice( Device );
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

// Walls take away treble first. The echo reaches the listener around the wall, so it
// loses less; that keeps a shot audible when its direct sound is blocked.
static void SetMuffle( INT VoiceIndex, FLOAT Muffle )
{
	Muffle = Clamp( Muffle, 0.f, 1.f );
	FLOAT& Last = Muffles[VoiceIndex];
	if( Muffle == Last || (Abs(Muffle-Last) < 0.02f && Muffle > 0.f && Muffle < 1.f) )
		return;
	Last = Muffle;
	const ALuint Source = Sources[VoiceIndex];
	if( Muffle > 0.f )
	{
		palFilterf( Filter, AL_LOWPASS_GAIN,   1.f - 0.3f * Muffle );
		palFilterf( Filter, AL_LOWPASS_GAINHF, 1.f - 0.7f * Muffle );
		palSourcei( Source, AL_DIRECT_FILTER, (ALint)Filter );
		palFilterf( Filter, AL_LOWPASS_GAIN,   1.f - 0.15f * Muffle );
		palFilterf( Filter, AL_LOWPASS_GAINHF, 1.f - 0.35f * Muffle );
		palSource3i( Source, AL_AUXILIARY_SEND_FILTER, (ALint)ReverbSlot, 0, (ALint)Filter );
	}
	else
	{
		palSourcei( Source, AL_DIRECT_FILTER, AL_FILTER_NULL );
		palSource3i( Source, AL_AUXILIARY_SEND_FILTER, (ALint)ReverbSlot, 0, AL_FILTER_NULL );
	}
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
	palSourcef( Source, AL_SOURCE_RADIUS, Max( P.Spread, 0.f ) );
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
			Muffles[VoiceIndex] = 0.f;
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
		SetMuffle( VoiceIndex, Params.Muffle );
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
	{
		SetParams( Source, Params );
		SetMuffle( InVoice - Voices, Params.Muffle );
	}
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
	if( !Context )
		return;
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
	unsigned int Fpscr;
	__asm__ __volatile__( "vmrs %0, fpscr" : "=r"(Fpscr) );
	Fpscr |= 1u << 24;
	__asm__ __volatile__( "vmsr fpscr, %0" : : "r"(Fpscr) );
#endif
}

// Safe on this thread only: a loopback device has no thread of its own, so a reset
// must not overlap alcRenderSamplesSOFT.
static void ApplyOutput()
{
	Output = WantOutput;
	ChooseHrtf();
	ALCint Attr[16];
	FillAttributes( Attr );
	if( !palcResetDeviceSOFT( Device, Attr ) )
		ALLOG( "OpenAL mode change failed: 0x%x", palcGetError( Device ) );
	LogOutputMode();
}

UBOOL ALRender( void* Buffer, INT Bytes )
{
	const INT Frames = Bytes / (INT)(2 * sizeof(SWORD));
	pthread_mutex_lock( &RenderLock );
	const UBOOL Active = Context != NULL;
	if( Active && Frames > 0 )
	{
		if( Output != WantOutput )
			ApplyOutput();
		if( SampleVolume != ListenerVolume )
		{
			ListenerVolume = SampleVolume;
			palListenerf( AL_GAIN, LevelMatch * SampleVolume / 127.f );
		}
		palcRenderSamplesSOFT( Device, Buffer, Frames );
	}
	pthread_mutex_unlock( &RenderLock );
	return Active;
}

#else

UBOOL	ALStartup( INT ) { return 0; }
void	ALShutdown() {}
UBOOL	ALActive() { return 0; }
void	ALSetSpeedOfSound( FLOAT ) {}
void	ALSetOutput( INT ) {}
void	ALSetReverb( const ALReverbRoom* ) {}
void	ALSetReverbVolume( FLOAT ) {}
INT		AudioOption( const char*, INT Default ) { return Default; }
void	AudioLog( const char*, ... ) {}
UBOOL	AudioHeadphonesConnected() { return 0; }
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
UBOOL	ALRender( void*, INT ) { return 0; }
UBOOL	ALHeadphones() { return 0; }
void	AudioStatsBegin() {}
void	AudioStatsEffectsDone() {}
void	AudioStatsEnd() {}
void	AudioStatsLateBlock() {}
void	AudioStatsClipped( INT ) {}
void	AudioStatsUpdate( DOUBLE ) {}

#endif
