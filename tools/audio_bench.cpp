/*
	audio_bench.cpp: times OpenAL Soft on the tablet without the game.

	Renders the same moving mono sources in every output mode and prints CPU time per
	512-frame block. How to build and run it: docs/openal-soft.md, "Bench".
	Usage: audio_bench <libopenal.so> [voices] [seconds of audio per case]
*/
#include <algorithm>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <vector>

#define AL_NO_PROTOTYPES
#define ALC_NO_PROTOTYPES
#include "AL/al.h"
#include "AL/alc.h"
#include "AL/alext.h"
#include "AL/efx.h"

static void* Lib;
template<class T> static T Sym( const char* Name )
{
	void* P = dlsym( Lib, Name );
	if( !P )
		P = ((LPALCGETPROCADDRESS)dlsym( Lib, "alcGetProcAddress" ))( NULL, Name );
	if( !P ) { printf( "missing %s\n", Name ); exit( 1 ); }
	return (T)P;
}
#define F(Type,Name) static Type p##Name;
#define FUNCS(X) \
	X(LPALCCREATECONTEXT,alcCreateContext) X(LPALCMAKECONTEXTCURRENT,alcMakeContextCurrent) \
	X(LPALCDESTROYCONTEXT,alcDestroyContext) X(LPALCCLOSEDEVICE,alcCloseDevice) \
	X(LPALCLOOPBACKOPENDEVICESOFT,alcLoopbackOpenDeviceSOFT) X(LPALCRENDERSAMPLESSOFT,alcRenderSamplesSOFT) \
	X(LPALGENSOURCES,alGenSources) X(LPALSOURCEF,alSourcef) X(LPALSOURCE3F,alSource3f) X(LPALSOURCEI,alSourcei) \
	X(LPALSOURCE3I,alSource3i) X(LPALSOURCEPLAY,alSourcePlay) X(LPALGENBUFFERS,alGenBuffers) \
	X(LPALBUFFERDATA,alBufferData) X(LPALGENEFFECTS,alGenEffects) X(LPALEFFECTI,alEffecti) \
	X(LPALGENAUXILIARYEFFECTSLOTS,alGenAuxiliaryEffectSlots) X(LPALAUXILIARYEFFECTSLOTI,alAuxiliaryEffectSloti)
FUNCS(F)

static double Cpu()
{
	timespec T;
	clock_gettime( CLOCK_THREAD_CPUTIME_ID, &T );
	return T.tv_sec + T.tv_nsec * 1e-9;
}

static void Case( const char* Name, int Order, int Size, bool Hrtf, bool Reverb, int Voices, double Seconds )
{
	static auto SetHrtf = (void(*)(int,int))dlsym( Lib, "ut99SetHrtf" );
	if( SetHrtf )
		SetHrtf( Order, Size );
	ALCdevice* Dev = palcLoopbackOpenDeviceSOFT( NULL );
	ALCint Attr[] = { ALC_FORMAT_CHANNELS_SOFT, ALC_STEREO_SOFT, ALC_FORMAT_TYPE_SOFT, ALC_SHORT_SOFT, ALC_FREQUENCY, 48000,
		ALC_OUTPUT_MODE_SOFT, Hrtf ? ALC_STEREO_HRTF_SOFT : ALC_STEREO_BASIC_SOFT, ALC_MAX_AUXILIARY_SENDS, 1, 0 };
	ALCcontext* Ctx = palcCreateContext( Dev, Attr );
	palcMakeContextCurrent( Ctx );

	std::vector<short> Noise( 22050 );
	srand( 1 );
	for( short& S : Noise )
		S = (short)((rand() & 0x3fff) - 0x2000);
	ALuint Buffer, Slot = 0, Effect;
	palGenBuffers( 1, &Buffer );
	palBufferData( Buffer, AL_FORMAT_MONO16, Noise.data(), Noise.size()*2, 22050 );
	if( Reverb )
	{
		palGenEffects( 1, &Effect );
		palEffecti( Effect, AL_EFFECT_TYPE, AL_EFFECT_EAXREVERB );
		palGenAuxiliaryEffectSlots( 1, &Slot );
		palAuxiliaryEffectSloti( Slot, AL_EFFECTSLOT_EFFECT, Effect );
	}
	std::vector<ALuint> Src( Voices );
	palGenSources( Voices, Src.data() );
	for( ALuint S : Src )
	{
		palSourcei( S, AL_BUFFER, Buffer );
		palSourcei( S, AL_LOOPING, 1 );
		palSourcef( S, AL_GAIN, 0.05f );
		if( Reverb )
			palSource3i( S, AL_AUXILIARY_SEND_FILTER, Slot, 0, 0 );
		palSourcePlay( S );
	}

	short Out[1024];
	const int Blocks = (int)(Seconds * 48000 / 512);
	std::vector<double> Times;
	for( int B=0; B<Blocks; B++ )
	{
		// The game moves every sound once per frame, about every second block.
		if( !(B & 1) )
			for( int i=0; i<Voices; i++ )
			{
				const float A = i*0.7f + B*0.01f;
				palSource3f( Src[i], AL_POSITION, 3.f*sinf(A), 0.3f*i - 2.f, 3.f*cosf(A) );
			}
		const double T = Cpu();
		palcRenderSamplesSOFT( Dev, Out, 512 );
		if( B > 20 )
			Times.push_back( Cpu() - T );
	}
	std::sort( Times.begin(), Times.end() );
	double Sum = 0;
	for( double T : Times )
		Sum += T;
	printf( "%-26s mean %6.3f ms  median %6.3f  p99 %6.3f  = %5.1f%% of a block\n", Name, 1e3*Sum/Times.size(),
		1e3*Times[Times.size()/2], 1e3*Times[Times.size()*99/100], 100*Sum/Times.size()/(512/48000.) );
	fflush( stdout );
	palcMakeContextCurrent( NULL );
	palcDestroyContext( Ctx );
	palcCloseDevice( Dev );
}

int main( int Argc, char** Argv )
{
	Lib = dlopen( Argc > 1 ? Argv[1] : "./libopenal.so", RTLD_NOW );
	if( !Lib ) { printf( "%s\n", dlerror() ); return 1; }
	#define L(Type,Name) p##Name = Sym<Type>( #Name );
	FUNCS(L)
	const int    V = Argc > 2 ? atoi( Argv[2] ) : 12;
	const double S = Argc > 3 ? atof( Argv[3] ) : 6;
	// Flush denormals to zero, as the game's mixer thread does.
	unsigned Fpscr;
	__asm__ __volatile__( "vmrs %0, fpscr" : "=r"(Fpscr) );
	__asm__ __volatile__( "vmsr fpscr, %0" : : "r"(Fpscr | 1u<<24) );

	Case( "warm-up",              0,  0, false, false, V, S );
	Case( "speakers",             0,  0, false, false, V, S );
	Case( "speakers + reverb",    0,  0, false, true,  V, S );
	Case( "ambi1 64",             1,  0, true,  false, V, S );
	Case( "ambi2 64",             2,  0, true,  false, V, S );
	Case( "ambi2 32",             2, 32, true,  false, V, S );
	Case( "ambi3 64",             3,  0, true,  false, V, S );
	Case( "ambi3 32",             3, 32, true,  false, V, S );
	Case( "full 64",              0,  0, true,  false, V, S );
	Case( "full 32",              0, 32, true,  false, V, S );
	Case( "ambi2 64 + reverb",    2,  0, true,  true,  V, S );
	Case( "full 64 + reverb",     0,  0, true,  true,  V, S );
	Case( "full 32 + reverb",     0, 32, true,  true,  V, S );
	return 0;
}
