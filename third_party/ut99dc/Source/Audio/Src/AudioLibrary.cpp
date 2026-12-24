/*=============================================================================
	AudioLibrary.cpp: Unreal audio interface object.
	Copyright 1999 Epic Games, Inc. All Rights Reserved.

Revision history:
	* Created by Brandon Reinhart.
=============================================================================*/

/*------------------------------------------------------------------------------------
	Audio includes.
------------------------------------------------------------------------------------*/

#include "AudioPrivate.h"

#if defined(GENERIC_AUDIO_DIRECT_LIBXMP)
#include "xmp.h"
#define GENERIC_AUDIO_WITH_LIBXMP 1
#else
#define GENERIC_AUDIO_WITH_LIBXMP 0
#endif

/*------------------------------------------------------------------------------------
	Globals
------------------------------------------------------------------------------------*/

// Raw Buffer
void* 	AudioBuffer=NULL;
void*	MixBuffer=NULL;
INT   	BufferSize=0;
INT		AudioFormat;
INT		AudioRate;

// State
INT   	AudioInitialized=0;
INT		AudioPaused=0;

// Audio
INT		MusicVoices;
INT		SampleVoices;
Voice 	Voices[AUDIO_TOTALVOICES];

// Volume
INT		SampleVolume;
INT		MusicVolume;

// Threads
AudioThread		MixingThread;
AudioMutex		Mutex;
AudioMutex		MusicMutex;

/*------------------------------------------------------------------------------------
	Library control.
------------------------------------------------------------------------------------*/

// Start the audio system.
UBOOL AudioInit( DWORD Rate, INT OutputMode, INT Latency )
{
	if (AudioInitialized)
		appErrorf( TEXT("Soundsystem already initialized!") );
	
	// Open the audio subsystem.
	if (OpenAudio( Rate, OutputMode, Latency ) == 0)
		return 0;

	// Initialize defaults.
	SampleVoices = 0;
	MusicVoices = 0;
	for (INT i=0; i<AUDIO_TOTALVOICES; i++)
		Voices[i].State = VOICE_DISABLED;

	// Create the thread sync mutex.
	CreateAudioMutex(&Mutex);
	CreateAudioMutex(&MusicMutex);

	// Create the mixing thread.
	AudioPaused = 1;
	CreateAudioThread(&MixingThread, DoSound);
	
	AudioInitialized = 1;
	return 1;
}

// Restart the audio system.
UBOOL AudioReinit( DWORD Rate, INT OutputMode, INT Latency )
{
	AudioInitialized = 0;
	INT Result = ReopenAudioDevice( Rate, OutputMode, Latency );
	AudioInitialized = 1;

	return Result;
}

// Stop the audio system.
UBOOL AudioShutdown()
{
	AudioInitialized = 0;
	DestroyAudioThread(&MixingThread);	
	ALShutdown();
	CloseAudio();
	DestroyAudioMutex(&Mutex);
	DestroyAudioMutex(&MusicMutex);
	return 1;
}

// Allocate memory.
UBOOL AllocateVoices( INT RequestedChannels )
{
	CheckAudioLib(0);

	ALock;
	if (RequestedChannels + MusicVoices <= AUDIO_TOTALVOICES)
	{
		SampleVoices = RequestedChannels;
		for (INT i=0; i<RequestedChannels; i++)
			Voices[i].State |= VOICE_ENABLED;
		AUnlock;
		return 1;
	}
	AUnlock;
	return 0;
}

/*------------------------------------------------------------------------------------
	Master control.
------------------------------------------------------------------------------------*/

// Start [Unpause] all playing audio.
UBOOL AudioStartOutput( DWORD Rate, INT OutputMode, INT Latency )
{
	CheckAudioLib(0);

	ALock;	
	UBOOL Result = AudioReinit( Rate, OutputMode, Latency );
	AudioPaused = Result ? 0 : 1;
	AUnlock;
	return Result;
}

// Stop [Pause] all playing audio.
UBOOL AudioStopOutput()
{
	ALock;
	AudioPaused = 1;
	ALStopAllVoices();
	for (INT i=0; i<AUDIO_TOTALVOICES; i++)
	{
		if (Voices[i].State & VOICE_ACTIVE)
		{
			Voices[i].PlayPosition = 0;
			Voices[i].State &= ~VOICE_ACTIVE;
		}
	}
	AUnlock;
	return 1;
}

/*------------------------------------------------------------------------------------
	Sample control.
------------------------------------------------------------------------------------*/

// Load a sound image from memory.
Sample* LoadSample( MemChunk* LoadChunk, const TCHAR* SampleName )
{
	CheckAudioLib(NULL);

	if (LoadChunk == NULL)
		return NULL;

	Sample* lSample = (Sample*) appMalloc( sizeof(Sample), SampleName );
	if (lSample == NULL)
		return NULL;

	appMemset( lSample, 0, sizeof(Sample) );
	if (LoadChunk->DataLength >= 12 && !appMemcmp( LoadChunk->Data + 8, "WAVE", 4 ))
	{
		Sample* Loaded = LoadWAV(lSample, LoadChunk);
		if (!Loaded)
		{
			// Sounds are loaded with the map, so a bad one must not stop the game.
			// Play one sample of silence instead.
			debugf( NAME_Warning, TEXT("Malformed or unsupported WAV, muted: %s"), SampleName );
			appMemset( lSample, 0, sizeof(Sample) );
			lSample->Size = sizeof(lSample);
			lSample->Panning = AUDIO_MIDPAN;
			lSample->Volume = AUDIO_MAXVOLUME;
			lSample->Type = SAMPLE_MONO | SAMPLE_8BIT;
			lSample->Length = 1;
			lSample->SamplesPerSec = 22050;
			lSample->Data = appMalloc( 1, TEXT("Sample data.") );
			*(BYTE*)lSample->Data = 128;
			Loaded = lSample;
		}

		// OpenAL keeps the original rate and resamples while playing.
		if( ALActive() )
		{
			ALLoadSample( Loaded );
			return Loaded;
		}

		// Resample now: the mixer would otherwise do it at first play, under the audio lock.
		if( Loaded && Loaded->Data && AudioRate > 0 && (INT)Loaded->SamplesPerSec != AudioRate )
		{
			Voice Temp;
			appMemset( &Temp, 0, sizeof(Temp) );
			Temp.pSample = Loaded;
			if( Loaded->Type & SAMPLE_16BIT )
				ConvertVoice16( &Temp );
			else
				ConvertVoice8( &Temp );
		}
		return Loaded;
	}

	return NULL;
}

// Unload a sound image from memory.
UBOOL UnloadSample( Sample* UnloadSample )
{
	CheckAudioLib(0);

	ALock;
	if (UnloadSample)
	{
		// Set length to zero stopping the sound.
		UnloadSample->Length = 0;
		ALUnloadSample( UnloadSample );

		if (UnloadSample->Data)
		{
			appFree(UnloadSample->Data);
			UnloadSample->Data = NULL;
		}
		appFree(UnloadSample);
	}
	AUnlock;

	return 1;
}

// Add sample to set of playing sounds.
Voice* StartSample( INT VoiceNum, Sample* Sample, INT Freq, INT Volume, INT Panning )
{
	CheckAudioLib(NULL);

	if (SampleVoices == 0)
		return NULL;
	if (Sample == NULL)
		return NULL;

	ALock;
	INT Layers;
	if (Sample->Type & SAMPLE_STEREO)
	{
		Layers = 2;
		VoiceNum = VOICE_AUTO;
	} else
		Layers = 1;
	Voice* CurrentVoice = NULL;
	Voice* StereoVoice = NULL;
	for (INT i=0; i<Layers; i++)
	{
		if (VoiceNum == VOICE_AUTO)
			CurrentVoice = AcquireVoice();
		else
			CurrentVoice = &Voices[VoiceNum-1];
		if (CurrentVoice)
		{
			CurrentVoice->State &= ~VOICE_ACTIVE;
			if (Sample->Data)
			{
				CurrentVoice->State |= VOICE_ACTIVE;
				CurrentVoice->State &= ~VOICE_FINISHED;
				CurrentVoice->pSample = Sample;
				if (Layers > 1)
					CurrentVoice->Panning = (i&1) ? AUDIO_MINPAN : AUDIO_MAXPAN;
				else
					CurrentVoice->Panning = Panning;
				CurrentVoice->BasePanning = Panning;
				CurrentVoice->StartTime = CurrentVoice->LastTime = appSeconds();
				CurrentVoice->StereoVoice = StereoVoice;
				CurrentVoice->PlayPosition = 0;
				CurrentVoice->Volume = Volume;
				StereoVoice = CurrentVoice;
			}
		}
	}
	AUnlock;

	return CurrentVoice;
}

// Stop a playing sample.
UBOOL StopSample( Voice* StopVoice )
{
	ALock;
	if (StopVoice)
	{
		StopVoice->State &= ~VOICE_ACTIVE;
		ALStopVoice( StopVoice );
		if (StopVoice->StereoVoice)
			StopVoice->StereoVoice->State &= ~VOICE_ACTIVE;
	}
	AUnlock;
	return 1;
}

// Check status of a sample.
UBOOL SampleFinished( Voice* Sample )
{
	return Sample->State & VOICE_FINISHED;
}

// Change a sample.
void UpdateSample( Voice* InVoice, INT Freq, INT Volume, INT Panning )
{
	ALock;
	InVoice->Volume = Volume;
	InVoice->Panning = InVoice->Panning + ((Panning - InVoice->Panning)/2);
	InVoice->BasePanning = InVoice->Panning;
	AUnlock;
}

/*------------------------------------------------------------------------------------
	Voice control.
------------------------------------------------------------------------------------*/

// Acquire an active voice.
Voice* AcquireVoice()
{
	ALock;
	Voice* OpenVoice = NULL;
	INT FoundVoice = 0, OldestVoice = -1;
	DOUBLE LastTime = 0xfffffffe;
	for (INT i=0; i<SampleVoices && !FoundVoice; i++)
	{
		if (Voices[i].State & VOICE_ENABLED)
		{
			if ((~Voices[i].State) & VOICE_ACTIVE)
			{
				OpenVoice = &Voices[i];
				FoundVoice = 1;
			}
			else if (Voices[i].StartTime < LastTime)
			{
				LastTime = Voices[i].StartTime;
				OldestVoice = i;
			}
		}
	}
	if (OldestVoice > -1)
		OpenVoice = &Voices[OldestVoice];
	AUnlock;
	
	return OpenVoice;
}

// Get some info on a voice.
void GetVoiceStats( VoiceStats* InStats, Voice* InVoice )
{
	ALock;

	ALUpdatePlayPosition( InVoice );

	// % complete.
	if (InVoice->PlayPosition == 0)
		InStats->Completion = 0;
	else if (InVoice->pSample != NULL)
	{
		FLOAT SoundSamples = InVoice->pSample->Length;
		FLOAT Position = InVoice->PlayPosition;
		InStats->Completion = Position / SoundSamples;
	}

	// Completion string.
	FString CompletionString;
	INT NumStars = (INT) (InStats->Completion * 10);
	INT i;
	for (i=0; i<NumStars; i++)
		CompletionString = CompletionString + FString::Printf( TEXT("*") );
	for (i=NumStars; i<10; i++)
		CompletionString = CompletionString + FString::Printf( TEXT("-") );
	InStats->CompletionString = CompletionString;
	
	AUnlock;
}

/*------------------------------------------------------------------------------------
	Volume control.
------------------------------------------------------------------------------------*/

UBOOL SetSampleVolume( FLOAT Volume )
{
	ALock;
	SampleVolume = (INT) Volume;
	AUnlock;
	return 1;
}

UBOOL SetMusicVolume( FLOAT Volume )
{
	ALock;
	MusicVolume = Clamp( (INT)Volume, AUDIO_MINVOLUME, AUDIO_MAXVOLUME );
	AUnlock;
	return 1;
}

UBOOL SetCDAudioVolume( FLOAT Volume )
{
	return 1;
}


/*------------------------------------------------------------------------------------
	Digital music control.
------------------------------------------------------------------------------------*/


#if GENERIC_AUDIO_WITH_LIBXMP

static xmp_context MusicContext = NULL;
static UBOOL       MusicPlayerStarted = 0;
static SWORD*      MusicDecodeBuffer = NULL;
static INT         MusicDecodeBufferBytes = 0;

static void FreeMusicDecodeBuffer()
{
    if( MusicDecodeBuffer )
    {
        appFree( MusicDecodeBuffer );
        MusicDecodeBuffer = NULL;
        MusicDecodeBufferBytes = 0;
    }
}

static SWORD ClampMusicSample( INT Value )
{
    if( Value > AUDIO_MAXSAMPLE16 )
        return AUDIO_MAXSAMPLE16;
    if( Value < AUDIO_MINSAMPLE16 )
        return AUDIO_MINSAMPLE16;
    return (SWORD)Value;
}

#endif


UBOOL LoadMusic( MemChunk* LoadChunk, const TCHAR* MusicName )
{
#if GENERIC_AUDIO_WITH_LIBXMP
    CheckAudioLib(0);
    if( !LoadChunk || !LoadChunk->Data || !LoadChunk->DataLength )
        return 0;

    // Load first, then swap: the mixer thread must not wait for the parser.
    xmp_context NewContext = xmp_create_context();
    if( !NewContext )
    {
        debugf( NAME_Warning, TEXT("Generic audio: failed to create libxmp context for %s."), MusicName ? MusicName : TEXT("<unknown>") );
        return 0;
    }
    INT Result = xmp_load_module_from_memory( NewContext, LoadChunk->Data, LoadChunk->DataLength );
    if( Result != 0 )
    {
        xmp_free_context( NewContext );
        NewContext = NULL;
        debugf( NAME_Warning, TEXT("Generic audio: libxmp failed to load music %s (err=%i)."), MusicName ? MusicName : TEXT("<unknown>"), Result );
    }

    AudioLock(&MusicMutex);
    if( MusicContext )
    {
        if( MusicPlayerStarted )
        {
            xmp_end_player( MusicContext );
            MusicPlayerStarted = 0;
        }
        xmp_release_module( MusicContext );
        xmp_free_context( MusicContext );
    }
    MusicContext = NewContext;
    AudioUnlock(&MusicMutex);
    if( !NewContext )
        return 0;

    debugf( NAME_DevMusic, TEXT("Generic audio: loaded music %s (%i bytes)."), MusicName ? MusicName : TEXT("<unknown>"), LoadChunk->DataLength );
    return 1;
#else
    debugf( NAME_Warning, TEXT("Generic audio: this build has no linked libxmp music support; cannot load %s."), MusicName ? MusicName : TEXT("<unknown>") );
    return 0;
#endif
}

UBOOL UnloadMusic()
{
#if GENERIC_AUDIO_WITH_LIBXMP
    AudioLock(&MusicMutex);
    if( MusicContext )
    {
        if( MusicPlayerStarted )
        {
            xmp_end_player( MusicContext );
            MusicPlayerStarted = 0;
        }
        xmp_release_module( MusicContext );
        xmp_free_context( MusicContext );
        MusicContext = NULL;
    }
    FreeMusicDecodeBuffer();
    AudioUnlock(&MusicMutex);
#endif
    return 1;
}

UBOOL StartMusic( INT Section )
{
#if GENERIC_AUDIO_WITH_LIBXMP
    CheckAudioLib(0);
    AudioLock(&MusicMutex);
    if( !MusicContext )
    {
        AudioUnlock(&MusicMutex);
        return 0;
    }
    if( MusicPlayerStarted )
    {
        xmp_end_player( MusicContext );
        MusicPlayerStarted = 0;
    }
    INT Result = xmp_start_player( MusicContext, AudioRate, 0 );
    if( Result != 0 )
    {
        AudioUnlock(&MusicMutex);
        debugf( NAME_Warning, TEXT("Generic audio: libxmp failed to start player (err=%i)."), Result );
        return 0;
    }
    MusicPlayerStarted = 1;
    if( Section != 255 )
        xmp_set_position( MusicContext, Section );
    AudioUnlock(&MusicMutex);
    return 1;
#else
    return 0;
#endif
}

UBOOL StopMusic()
{
#if GENERIC_AUDIO_WITH_LIBXMP
    AudioLock(&MusicMutex);
    if( MusicContext && MusicPlayerStarted )
    {
        xmp_end_player( MusicContext );
        MusicPlayerStarted = 0;
    }
    AudioUnlock(&MusicMutex);
#endif
    return 1;
}

UBOOL SetMusicPosition( INT Section )
{
#if GENERIC_AUDIO_WITH_LIBXMP
    AudioLock(&MusicMutex);
    if( MusicContext && MusicPlayerStarted && Section != 255 )
        xmp_set_position( MusicContext, Section );
    AudioUnlock(&MusicMutex);
#endif
    return 1;
}

UBOOL IsMusicPlaying()
{
#if GENERIC_AUDIO_WITH_LIBXMP
    return MusicContext && MusicPlayerStarted;
#else
    return 0;
#endif
}

#if GENERIC_AUDIO_WITH_LIBXMP
// Lets each ear hear some of the other side's bass and midrange, as with speakers, so
// instruments panned hard to one side are less tiring on headphones. Bauer's circuit
// with 700 Hz and 6 dB, the usual middle setting; mono sound keeps its level.
static void CrossfeedMusic( SWORD* Samples, INT Frames )
{
    static INT   Rate = 0;
    static FLOAT LowIn, LowBack, HighIn, HighPrev, HighBack, Gain;
    static FLOAT Low[2], High[2], Prev[2];
    if( Rate != AudioRate )
    {
        Rate = AudioRate;
        const FLOAT Feed   = 6.f, Cut = 700.f;
        const FLOAT LowDb  = Feed * -5.f/6.f - 3.f;
        const FLOAT LowG   = appPow( 10.f, LowDb/20.f );
        const FLOAT HighG  = 1.f - appPow( 10.f, (Feed/6.f - 3.f)/20.f );
        const FLOAT HighCut = Cut * appPow( 2.f, (LowDb - 20.f*appLoge(HighG)/appLoge(10.f))/12.f );
        LowBack  = appExp( -2.f*PI*Cut/Rate );
        LowIn    = LowG * (1.f - LowBack);
        HighBack = appExp( -2.f*PI*HighCut/Rate );
        HighIn   = 1.f - HighG * (1.f - HighBack);
        HighPrev = -HighBack;
        Gain     = 1.f / (1.f - HighG + LowG);
        appMemset( Low, 0, sizeof(Low) );
        appMemset( High, 0, sizeof(High) );
        appMemset( Prev, 0, sizeof(Prev) );
    }
    for( INT i=0; i<Frames; i++, Samples+=2 )
    {
        for( INT c=0; c<2; c++ )
        {
            const FLOAT In = Samples[c];
            Low[c]  = LowIn*In + LowBack*Low[c];
            High[c] = HighIn*In + HighPrev*Prev[c] + HighBack*High[c];
            Prev[c] = In;
        }
        Samples[0] = ClampMusicSample( (INT)((High[0] + Low[1]) * Gain) );
        Samples[1] = ClampMusicSample( (INT)((High[1] + Low[0]) * Gain) );
    }
}

// Effects and music can add up to twice full scale. Above 3/4 of it the level is bent
// smoothly instead of cut off, which would crackle.
static inline SWORD SoftClip( INT Value, INT& Over )
{
    const INT Knee = 24576, Room = AUDIO_MAXSAMPLE16 - Knee;
    const INT Size = Value < 0 ? -Value : Value;
    if( Size <= Knee )
        return (SWORD)Value;
    if( Size > AUDIO_MAXSAMPLE16 )
        Over++;
    const FLOAT Excess = (FLOAT)(Size - Knee) / Room;
    const INT Result = Knee + (INT)(Room * Excess / (1.f + Excess));
    return (SWORD)(Value < 0 ? -Result : Result);
}
#endif

static void MixMusicLocked();

void MixMusicIntoBuffer()
{
    AudioLock(&MusicMutex);
    MixMusicLocked();
    AudioUnlock(&MusicMutex);
}

static void MixMusicLocked()
{
#if GENERIC_AUDIO_WITH_LIBXMP
    if( !MusicContext || !MusicPlayerStarted || AudioPaused || !(AudioFormat & AUDIO_16BIT) || MusicVolume <= 0 || !MixBuffer )
        return;

    INT OutputChannels = (AudioFormat & AUDIO_STEREO) ? 2 : 1;
    INT Frames = BufferSize / (sizeof(SWORD) * OutputChannels);
    INT DecodeBytes = Frames * 2 * sizeof(SWORD); // libxmp renders signed 16-bit stereo.
    if( DecodeBytes <= 0 )
        return;

    if( DecodeBytes > MusicDecodeBufferBytes )
    {
        FreeMusicDecodeBuffer();
        MusicDecodeBuffer = (SWORD*)appMalloc( DecodeBytes, TEXT("Music Decode Buffer") );
        MusicDecodeBufferBytes = DecodeBytes;
    }
    if( !MusicDecodeBuffer )
        return;

    INT Result = xmp_play_buffer( MusicContext, MusicDecodeBuffer, DecodeBytes, 0 );
    if( Result != 0 )
    {
        // Match the working Unreal Android path behaviour closely but keep looping
        // for UT menu/level music: restart the player and decode the next block.
        xmp_end_player( MusicContext );
        MusicPlayerStarted = 0;
        if( xmp_start_player( MusicContext, AudioRate, 0 ) != 0 )
            return;
        MusicPlayerStarted = 1;
        Result = xmp_play_buffer( MusicContext, MusicDecodeBuffer, DecodeBytes, 0 );
        if( Result != 0 )
            return;
    }

    if( OutputChannels == 2 && ALHeadphones() )
        CrossfeedMusic( MusicDecodeBuffer, Frames );

    INT Over = 0;
    SWORD* Dst = (SWORD*)MixBuffer;
    INT VolumeAdjust = Clamp( MusicVolume * 2, AUDIO_MINVOLUME, AUDIO_MAXVOLUME );
    for( INT i=0; i<Frames; i++ )
    {
        INT Left  = (MusicDecodeBuffer[i*2+0] * VolumeAdjust) / AUDIO_MAXVOLUME;
        INT Right = (MusicDecodeBuffer[i*2+1] * VolumeAdjust) / AUDIO_MAXVOLUME;
        if( OutputChannels == 2 )
        {
            Dst[i*2+0] = SoftClip( (INT)Dst[i*2+0] + Left,  Over );
            Dst[i*2+1] = SoftClip( (INT)Dst[i*2+1] + Right, Over );
        }
        else
        {
            Dst[i] = ClampMusicSample( (INT)Dst[i] + ((Left + Right) / 2) );
        }
    }
    if( Over )
        AudioStatsClipped( Over );
#endif
}

/*------------------------------------------------------------------------------------
	CD Audio control.
------------------------------------------------------------------------------------*/

UBOOL StartCDAudio( INT Track )
{
	return 1;
}

UBOOL StopCDAudio()
{
	return 1;
}