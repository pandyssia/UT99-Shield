/*=============================================================================
	AudioSubsystem.cpp: Unreal audio interface object.
	Copyright 1999 Epic Games, Inc. All Rights Reserved.

Revision history:
	* Created by Brandon Reinhart.
	Based on the UGalaxyAudioSubsystem interface.
=============================================================================*/

/*------------------------------------------------------------------------------------
	Audio includes.
------------------------------------------------------------------------------------*/

#include "AudioPrivate.h"

/*------------------------------------------------------------------------------------
	UGenericAudioSubsystem.
------------------------------------------------------------------------------------*/

IMPLEMENT_CLASS(UGenericAudioSubsystem);


UGenericAudioSubsystem::UGenericAudioSubsystem()
{
	guard(UGenericAudioSubsystem::UGenericAudioSubsystem);

	MusicFade			= 1.0;
	CurrentMusic		= NULL;
	CurrentCDTrack		= 255;
	CurrentSection		= 255;
	FreeSlot			= 0;
	LastTime			= appSeconds();
	OptionsTime			= 0.0;
	MixerFailed			= 0;
	ActiveReverb		= 0;
	ActiveOcclusion		= 0;
	CurrentRoom			= INDEX_NONE;
	CandidateRoom		= INDEX_NONE;
	RoomTime			= 0.0;
	MuffleFrame			= 0;
	
	unguard;
}

void UGenericAudioSubsystem::StaticConstructor()
{
	guard(UGenericAudioSubsystem::StaticConstructor);

	UEnum* OutputRates = new( GetClass(), TEXT("OutputRates") )UEnum( NULL );
		new( OutputRates->Names )FName( TEXT("8000Hz" ) );
		new( OutputRates->Names )FName( TEXT("11025Hz") );
		new( OutputRates->Names )FName( TEXT("16000Hz") );
		new( OutputRates->Names )FName( TEXT("22050Hz") );
		new( OutputRates->Names )FName( TEXT("32000Hz") );
		new( OutputRates->Names )FName( TEXT("44100Hz") );
		new( OutputRates->Names )FName( TEXT("48000Hz") );
	new(GetClass(),TEXT("UseFilter"),       RF_Public)UBoolProperty  (CPP_PROPERTY(UseFilter      ), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("UseSurround"),     RF_Public)UBoolProperty  (CPP_PROPERTY(UseSurround    ), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("UseStereo"),       RF_Public)UBoolProperty  (CPP_PROPERTY(UseStereo      ), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("UseCDMusic"),      RF_Public)UBoolProperty  (CPP_PROPERTY(UseCDMusic     ), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("UseDigitalMusic"), RF_Public)UBoolProperty  (CPP_PROPERTY(UseDigitalMusic), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("ReverseStereo"),   RF_Public)UBoolProperty  (CPP_PROPERTY(ReverseStereo  ), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("Latency"),         RF_Public)UIntProperty   (CPP_PROPERTY(Latency        ), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("OutputRate"),      RF_Public)UByteProperty  (CPP_PROPERTY(OutputRate     ), TEXT("Audio"), CPF_Config, OutputRates );
	new(GetClass(),TEXT("Channels"), 		RF_Public)UIntProperty   (CPP_PROPERTY(Channels), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("MusicVolume"),     RF_Public)UByteProperty  (CPP_PROPERTY(MusicVolume    ), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("SoundVolume"),     RF_Public)UByteProperty  (CPP_PROPERTY(SoundVolume    ), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("AmbientFactor"),   RF_Public)UFloatProperty (CPP_PROPERTY(AmbientFactor  ), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("DopplerSpeed"),    RF_Public)UFloatProperty (CPP_PROPERTY(DopplerSpeed   ), TEXT("Audio"), CPF_Config );
	// Neighbouring bools get successive bit masks (UBoolProperty::Link), and the defaults
	// below set the first bit: keep another type between these two.
	new(GetClass(),TEXT("UseOpenAL"),       RF_Public)UBoolProperty  (CPP_PROPERTY(UseOpenAL      ), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("SoundOutput"),     RF_Public)UIntProperty   (CPP_PROPERTY(SoundOutput    ), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("ReverbMode"),      RF_Public)UIntProperty   (CPP_PROPERTY(ReverbMode     ), TEXT("Audio"), CPF_Config );

	new(GetClass(),TEXT("ReverbVolume"),    RF_Public)UIntProperty   (CPP_PROPERTY(ReverbVolume   ), TEXT("Audio"), CPF_Config );
	new(GetClass(),TEXT("UseOcclusion"),    RF_Public)UBoolProperty  (CPP_PROPERTY(UseOcclusion   ), TEXT("Audio"), CPF_Config );

	// Defaults for settings files that do not have these yet.
	UseOpenAL    = 1;
	UseOcclusion = 1;
	SoundOutput  = 0;
	ReverbMode   = 1;
	ReverbVolume = 128;

	unguard;
}

/*------------------------------------------------------------------------------------
	UObject Interface.
------------------------------------------------------------------------------------*/

void UGenericAudioSubsystem::PostEditChange()
{
	guard(UGenericAudioSubsystem::PostEditChange);

	// Validate configurable variables.
	OutputRate      = Clamp(OutputRate,(BYTE)0,(BYTE)6);
	Latency         = Clamp(Latency,10,250);
	Channels 		= Clamp(Channels,0,MAX_EFFECTS_CHANNELS);
	DopplerSpeed    = Clamp(DopplerSpeed,1.f,100000.f);
	AmbientFactor   = Clamp(AmbientFactor,0.f,10.f);
	SoundOutput     = Clamp(SoundOutput,0,3);
	ReverbMode      = Clamp(ReverbMode,0,2);
	ReverbVolume    = Clamp(ReverbVolume,0,255);
	SetVolumes();
	OptionsTime     = 0.0;	// Apply at the next Update.
	MixerFailed     = 0;

	unguard;
}

void UGenericAudioSubsystem::Destroy()
{
	guard(UGenericAudioSubsystem::Destroy);
	if( Initialized )
	{
		// Unhook.
		USound::Audio = NULL;
		UMusic::Audio = NULL;

		// Shut down viewport.
		SetViewport( NULL );

		// Stop CD.
		if( UseCDMusic && CurrentCDTrack != 255 )
			StopCDAudio();

		if( CurrentMusic )
		{
			StopMusic();
			UnloadMusic();
			CurrentMusic = NULL;
			CurrentSection = 255;
		}

		// Shutdown soundsystem.
		safecall(AudioShutdown());

		debugf( NAME_Exit, TEXT("Generic audio subsystem shut down.") );
	}
	Super::Destroy();
	unguard;
}

void UGenericAudioSubsystem::ShutdownAfterError()
{
	guard(UGenericAudioSubsystem::ShutdownAfterError);

	// Unhook.
	USound::Audio = NULL;
	UMusic::Audio = NULL;

	// Safely shut down.
	debugf( NAME_Exit, TEXT("UGenericAudioSubsystem::ShutdownAfterError") );
	safecall(AudioStopOutput());
	if( Viewport )
		safecall(AudioShutdown());
	Super::ShutdownAfterError();
	unguard;
}

/*------------------------------------------------------------------------------------
	UAudioSubsystem Interface.
------------------------------------------------------------------------------------*/

UBOOL UGenericAudioSubsystem::Init()
{
	guard(UGenericAudioSubsystem::Init);

	// Initialize Unreal Audio library.
	guard(InitAudio);
	OutputMode = AUDIO_16BIT;
	if( UseFilter )
		OutputMode |= AUDIO_COSINE;
	if( UseStereo )
		OutputMode |= AUDIO_STEREO;
	OutputMode |= AUDIO_2DAUDIO;
	INT Rates[] = {8000, 11025, 16000, 22050, 32000, 44100, 48000};
	INT Rate = Rates[OutputRate];
	if (AudioInit( Rate, OutputMode, Latency ) == 0)
		return false;
	unguard;

	// Allocate voices.
	guard(AllocateVoices);
	verify(AllocateVoices(Channels));
	unguard;
	
	// Initialized!
	USound::Audio = this;
	UMusic::Audio = this;
	Initialized = 1;
	ApplyOptions();

	debugf( NAME_Init, TEXT("Generic audio subsystem initialized.") );
	return 1;
	unguard;
}

void UGenericAudioSubsystem::SetViewport( UViewport* InViewport )
{
	guard(UGenericAudioSubsystem::SetViewport);

	// Stop playing sounds.
	for( INT i=0; i<Channels; i++ )
		StopSound( i );

	// Remember the viewport.
	if( Viewport != InViewport )
	{
		if( Viewport )
		{
			// Unregister everything.
			for( TObjectIterator<UMusic> MusicIt; MusicIt; ++MusicIt )
				if( MusicIt->Handle )
					UnregisterMusic( *MusicIt );

			// Shut down.
			safecall(AudioStopOutput());
		}
		Viewport = InViewport;
		if( Viewport )
		{
			// Determine startup parameters.
			if( Viewport->Actor->Song && Viewport->Actor->Transition==MTRAN_None )
				Viewport->Actor->Transition = MTRAN_Instant;

			// Start sound output.
			guard(AudioStartOutput);
			/*
			if (OutputRate == 0)
				OutputRate = 1;
			else if (OutputRate == 2)
				OutputRate = 3;
			else if ((OutputRate == 4) || (OutputRate = 6))
				OutputRate = 5;
			*/
			INT Rates[] = {8000, 11025, 16000, 22050, 32000, 44100, 48000};
			INT Rate = Rates[OutputRate];
			INT Result = AudioStartOutput( Rate, OutputMode, Latency );
			if (Result == 0)
			{
				// Initialization failed.
				debugf( NAME_Init, TEXT("Failed to initialize audio subsystem.") );
				Viewport = NULL;
				return;
			}
			unguard;
			SetVolumes();			
		}
	}

	RoomReset();
	CurrentRoom = CandidateRoom = INDEX_NONE;
	ALSetReverb( NULL );

	// Called after every map load: load its sounds now instead of when each is first heard.
	if( Viewport )
		for( TObjectIterator<USound> SoundIt; SoundIt; ++SoundIt )
			RegisterSound( *SoundIt );
	unguard;
}

UViewport* UGenericAudioSubsystem::GetViewport()
{
	guard(UGenericAudioSubsystem::GetViewport);
	return Viewport;
	unguard;
}

void UGenericAudioSubsystem::RegisterSound( USound* Sound )
{
	guard(UGenericAudioSubsystem::RegisterSound);
	checkSlow(Sound);
	if( !Sound->Handle )
	{
		// Set the handle to avoid reentrance.
		Sound->Handle = (void*)-1;

		// Load the data.
		Sound->Data.Load();
		check(Sound->Data.Num()>0);

		// Register the sound.
		guard(LoadSample);
		MemChunk SoundChunk;
		SoundChunk.Data			= &Sound->Data(0);
		SoundChunk.DataLength	= Sound->Data.Num();
		SoundChunk.Position		= 0;
		Sound->Handle = LoadSample( &SoundChunk, Sound->GetFullName() );
		if( !Sound->Handle )
			appErrorf( TEXT("Invalid sound format in %s"), Sound->GetFullName() );
		unguardf(( TEXT("(%i)"), Sound->Data.Num() ));

		// Unload the data.
		Sound->Data.Unload();
	}
	unguard;
}

void UGenericAudioSubsystem::UnregisterSound( USound* Sound )
{
	guard(UGenericAudioSubsystem::UnregisterSound);
	check(Sound);
	if( Sound->Handle )
	{
		debugf( NAME_DevSound, TEXT("Unregister sound: %s"), Sound->GetFullName() );

		// Stop this sound.
		for( INT i=0; i<Channels; i++ )
			if ( PlayingSounds[i].Sound == Sound )
				StopSound( i );

		// Unload this sound.
		safecall( UnloadSample( (Sample*) Sound->Handle ) );
	}
	unguard;
}

void UGenericAudioSubsystem::RegisterMusic( UMusic* Music )
{
	guard(UGenericAudioSubsystem::RegisterMusic);
	checkSlow(Music);
	if( !Music->Handle )
	{
		// Set a temporary handle to avoid re-entrant loads while the package data is resident.
		Music->Handle = (void*)-1;

		Music->Data.Load();
		debugf( NAME_DevMusic, TEXT("Register music: %s (%i)"), Music->GetFullName(), Music->Data.Num() );

		if( Music->Data.Num() > 0 )
		{
			// Keep the original UMX payload immutable.  Some old module readers expect
			// padding, so copy to a temporary padded block instead of AddZeroed() on
			// the lazy array itself.
			INT PaddedSize = Music->Data.Num() + 1024;
			BYTE* PaddedData = (BYTE*)appMalloc( PaddedSize, TEXT("Generic music module data") );
			appMemcpy( PaddedData, &Music->Data(0), Music->Data.Num() );
			appMemset( PaddedData + Music->Data.Num(), 0, 1024 );

			MemChunk MusicChunk;
			MusicChunk.Data       = PaddedData;
			MusicChunk.DataLength = PaddedSize;
			MusicChunk.Position   = 0;

			if( !LoadMusic( &MusicChunk, Music->GetFullName() ) )
			{
				debugf( NAME_Warning, TEXT("Could not load digital music: %s"), Music->GetFullName() );
				Music->Handle = NULL;
			}

			appFree( PaddedData );
		}
		else
		{
			debugf( NAME_Warning, TEXT("Could not load digital music: %s has no module data"), Music->GetFullName() );
			Music->Handle = NULL;
		}

		Music->Data.Unload();
	}
	unguard;
}

void UGenericAudioSubsystem::UnregisterMusic( UMusic* Music )
{
	guard(UGenericAudioSubsystem::UnregisterMusic);
	if( Music && Music->Handle )
	{
		debugf( NAME_DevMusic, TEXT("Unregister music: %s"), Music->GetFullName() );
		if( CurrentMusic==Music )
		{
			StopMusic();
			UnloadMusic();
			CurrentMusic = NULL;
			CurrentSection = 255;
		}
		Music->Handle = NULL;
	}
	unguard;
}

UBOOL UGenericAudioSubsystem::Exec( const TCHAR* Cmd, FOutputDevice& Ar )
{
	guard(UGenericAudioSubsystem::Exec);
	const TCHAR* Str = Cmd;
	if( ParseCommand(&Str,TEXT("ASTAT")) )
	{
		if( ParseCommand(&Str,TEXT("Audio")) )
		{
			AudioStats ^= 1;
			return 1;
		}
		if( ParseCommand(&Str,TEXT("Detail")) )
		{
			DetailStats ^= 1;
			return 1;
		}
	}
	return 0;
	
	unguard;
}

UBOOL UGenericAudioSubsystem::PlaySound
(
	AActor*	Actor,
	INT		Id,
	USound*	Sound,
	FVector	Location,
	FLOAT	Volume,
	FLOAT	Radius,
	FLOAT	Pitch
)
{
	guard(UGenericAudioSubsystem::PlaySound);
	check(Radius);
	if( !Viewport || !Sound )
		return 0;

	// Allocate a new slot if requested.
	if( (Id&14)==2*SLOT_None )
		Id = 16 * --FreeSlot;

	// Compute priority.
	FLOAT Priority = SoundPriority( Viewport, Location, Volume, Radius );

	// If already playing, stop it.
	INT   Index        = -1;
	FLOAT BestPriority = Priority;
	for( INT i=0; i<Channels; i++ )
	{
		FPlayingSound& Playing = PlayingSounds[i];
		if( (Playing.Id&~1)==(Id&~1) )
		{
			// Skip if not interruptable.
			if( Id&1 )
				return 0;

			// Stop the sound.
			Index = i;
			break;
		}
		else if( Playing.Priority<=BestPriority )
		{
			Index = i;
			BestPriority = Playing.Priority;
		}
	}

	// If no sound, or its priority is overruled, stop it.
	if( Index==-1 )
		return 0;

	// Put the sound on the play-list.
	StopSound( Index );
	if( Sound!=(USound*)-1 )
		PlayingSounds[Index] = FPlayingSound( Actor, Id, Sound, Location, Volume, Radius, Pitch, Priority );
	return 1;

	unguard;
}

void UGenericAudioSubsystem::NoteDestroy( AActor* Actor )
{
	guard(UGenericAudioSubsystem::NoteDestroy);
	check(Actor);
	check(Actor->IsValid());

	// Stop referencing actor.
	for( INT i=0; i<Channels; i++ )
	{
		if( PlayingSounds[i].Actor==Actor )
		{
			if( (PlayingSounds[i].Id&14)==SLOT_Ambient*2 )
			{
				// Stop ambient sound when actor dies.
				StopSound( i );
			}
			else
			{
				// Unbind regular sounds from actors.
				PlayingSounds[i].Actor = NULL;
			}
		}
	}

	unguard;
}

void UGenericAudioSubsystem::RenderAudioGeometry( FSceneNode* Frame )
{
	guard(UGenericAudioSubsystem::RenderAudioGeometry);

	unguard;
}

//
// How much of a sound is blocked by the level: 0 none, 1 fully. A blocked sound is
// tested again from points around it, so passing a corner changes it in steps.
// Doors and lifts do not count.
//
static FLOAT SoundMuffle( ULevel* Level, const FVector& Listener, FVector Source, FLOAT Radius )
{
	guardSlow(SoundMuffle);
	const FLOAT Distance = (Source - Listener).Size();
	if( !Level || !Level->Model || Distance<64.f || Distance>=Radius )
		return 0.f;

	// Impacts and many ambient sounds sit on or in a wall: test from just in front of it.
	Source += (Listener - Source) * (Min( 32.f, 0.5f*Distance ) / Distance);
	UModel* Model = Level->Model;
	if( Model->FastLineCheck( Source, Listener ) )
		return 0.f;
	if( Model->PointRegion( Level->GetLevelInfo(), Source ).iLeaf==INDEX_NONE )
		return 0.f;
	const FVector Side = ((Listener - Source) ^ FVector(0,0,1)).SafeNormal() * 64.f;
	FLOAT Blocked = 1.f;
	if( Model->FastLineCheck( Source + FVector(0,0,48), Listener ) )
		Blocked -= 0.25f;
	if( Model->FastLineCheck( Source + Side, Listener ) )
		Blocked -= 0.25f;
	if( Model->FastLineCheck( Source - Side, Listener ) )
		Blocked -= 0.25f;
	return Blocked;
	unguardSlow;
}

//
// Sounds the listener makes start at the middle of the body, below the ears, where
// headphones give no clear direction. In first person: the weapon goes to its hand,
// footsteps to the floor, voice and announcer straight ahead. View space, as Location.
//
static UBOOL PlaceOwnSound( APlayerPawn* Player, AActor* ViewActor, const FPlayingSound& Playing, FVector& Location )
{
	guardSlow(PlaceOwnSound);
	if( !Playing.Actor || Player->bBehindView )
		return 0;
	APawn*   Pawn   = Cast<APawn>( ViewActor );
	AWeapon* Weapon = Pawn ? Pawn->Weapon : NULL;
	UBOOL FromWeapon = Weapon && Playing.Actor==Weapon;
	if( Playing.Actor!=ViewActor && !FromWeapon )
		return 0;
	if( Weapon && !FromWeapon )
	{
		USound* S = Playing.Sound;
		FromWeapon = S==Weapon->FireSound || S==Weapon->AltFireSound || S==Weapon->CockingSound || S==Weapon->SelectSound
			|| S==Weapon->Misc1Sound || S==Weapon->Misc2Sound || S==Weapon->Misc3Sound;
	}
	if( FromWeapon )
	{
		// Handedness: -1 right, 1 left, 0 centre, 2 hidden.
		const FLOAT Hand = Player->Handedness;
		Location = FVector( Abs(Hand)==1.f ? -14.f*Hand : 0.f, 8.f, 30.f );
	}
	else if( (Playing.Id&14)==SLOT_Interact*2 )
		Location = FVector( 0.f, 60.f, 15.f );
	else
		Location = FVector( 0.f, 0.f, 32.f );
	return 1;
	unguardSlow;
}

//
// Applies the sound settings. Everything here can change while playing.
//
void UGenericAudioSubsystem::ApplyOptions()
{
	guard(UGenericAudioSubsystem::ApplyOptions);
	OptionsTime = appSeconds();

	INT Output = SoundOutput==1 ? ALOUT_Speakers : SoundOutput==2 ? ALOUT_Headphones : SoundOutput==3 ? ALOUT_HeadphonesHQ
		: AudioHeadphonesConnected() ? ALOUT_Headphones : ALOUT_Speakers;
	ALSetOutput( Clamp( AudioOption( "debug.ut99.openal_mode", Output ), 0, 2 ) );

	const UBOOL WantOpenAL = AudioOption( "debug.ut99.openal", UseOpenAL ) != 0;
	if( WantOpenAL != ALActive() && !(WantOpenAL && MixerFailed) )
		SwitchMixer( WantOpenAL );

	const INT WantReverb = AudioOption( "debug.ut99.openal_reverb", ReverbVolume>0 ? ReverbMode : 0 );
	ALSetReverbVolume( ReverbVolume/128.f );
	if( WantReverb != ActiveReverb )
	{
		ActiveReverb = WantReverb;
		CurrentRoom = CandidateRoom = INDEX_NONE;
		ALSetReverb( NULL );
	}
	ActiveOcclusion = AudioOption( "debug.ut99.openal_occlusion", UseOcclusion ) != 0;
	unguard;
}

//
// Changes between the original mixer and OpenAL. They keep samples in different
// forms, so all loaded sounds are read again. Music goes on.
//
void UGenericAudioSubsystem::SwitchMixer( UBOOL WantOpenAL )
{
	guard(UGenericAudioSubsystem::SwitchMixer);
	const DOUBLE StartTime = appSeconds();
	for( INT i=0; i<Channels; i++ )
		StopSound( i );

	TArray<USound*> Reload;
	for( TObjectIterator<USound> It; It; ++It )
	{
		if( It->Handle && It->Handle!=(void*)-1 )
		{
			UnloadSample( (Sample*)It->Handle );
			It->Handle = NULL;
			Reload.AddItem( *It );
		}
	}

	if( WantOpenAL )
	{
		MixerFailed = !ALStartup( OutputMode );
		// The Android settings file has no DopplerSpeed; 9000 is the Windows default.
		ALSetSpeedOfSound( DopplerSpeed>=100.f ? DopplerSpeed : 9000.f );
	}
	else
	{
		ALShutdown();
	}
	CurrentRoom = CandidateRoom = INDEX_NONE;

	for( INT i=0; i<Reload.Num(); i++ )
		RegisterSound( Reload(i) );
	AudioLog( "Mixer: %s, %i sounds reloaded, %i ms", ALActive() ? "OpenAL" : "original", Reload.Num(), (INT)(1000.0*(appSeconds()-StartTime)) );
	unguard;
}

//
// Picks the reverb for the listener's room.
//
void UGenericAudioSubsystem::UpdateRoom( const FVector& Listener )
{
	guard(UGenericAudioSubsystem::UpdateRoom);
	const DOUBLE Now = appSeconds();
	if( ActiveReverb<=0 || !Viewport->Actor || Now - RoomTime < 0.1 )
		return;
	RoomTime = Now;

	ALReverbRoom Room;
	INT RoomId = -2;
	UBOOL Found = RoomFind( Viewport->Actor->GetLevel(), Listener, Room, RoomId );
	if( !Found )
	{
		RoomId = -2;
		if( ActiveReverb>=2 )
		{
			RoomId = -3;
			RoomGeneric( Room );
			Found = 1;
		}
	}

	// Two equal results in a row: do not flicker in a doorway.
	if( RoomId==CandidateRoom && RoomId!=CurrentRoom )
	{
		CurrentRoom = RoomId;
		ALSetReverb( Found ? &Room : NULL );
		AudioLog( "Reverb room %i: %s, decay %.1f s, at %.0f %.0f %.0f", RoomId, Found ? "on" : "none", Found ? Room.DecayTime : 0.f,
			Listener.X, Listener.Y, Listener.Z );
	}
	CandidateRoom = RoomId;
	unguard;
}

void UGenericAudioSubsystem::Update( FPointRegion Region, FCoords& Coords )
{
	guard(UGenericAudioSubsystem::Update);
	if( !Viewport )
		return;
	const DOUBLE UpdateStart = appSeconds();

	// The menu, the headphone jack and the debug properties can all change these.
	if( appSeconds() - OptionsTime > 0.5 )
		ApplyOptions();
	if( ALActive() )
		UpdateRoom( Coords.Origin );
	
	// Lock to sync sound.
	ALock;
	
	// Time passes...
	DOUBLE DeltaTime = appSeconds() - LastTime;
	LastTime += DeltaTime;
	DeltaTime = Clamp( DeltaTime, 0.0, 1.0 );

	AActor *ViewActor = Viewport->Actor->ViewTarget?Viewport->Actor->ViewTarget:Viewport->Actor;

	// See if any new ambient sounds need to be started.
	UBOOL Realtime = Viewport->IsRealtime() && Viewport->Actor->Level->Pauser==TEXT("");
	if( Realtime )
	{
		guard(StartAmbience);
		for( INT i=0; i<Viewport->Actor->GetLevel()->Actors.Num(); i++ )
		{
			AActor* Actor = Viewport->Actor->GetLevel()->Actors(i);
			if
			(	Actor
			&&	Actor->AmbientSound
			&&	FDistSquared(ViewActor->Location,Actor->Location)<=Square(Actor->WorldSoundRadius()) )
			{
				INT Id = Actor->GetIndex()*16+SLOT_Ambient*2;
				INT j;
				for( j=0; j<Channels; j++ )
					if( PlayingSounds[j].Id==Id )
						break;
				if( j==Channels )
					PlaySound( Actor, Id, Actor->AmbientSound, Actor->Location, AmbientFactor*Actor->SoundVolume/255.0, Actor->WorldSoundRadius(), Actor->SoundPitch/64.0 );
			}
		}
		unguard;
	}

	// Update all playing ambient sounds.
	guard(UpdateAmbience);
	for( INT i=0; i<Channels; i++ )
	{
		FPlayingSound& Playing = PlayingSounds[i];
		if( (Playing.Id&14)==SLOT_Ambient*2 )
		{
			check(Playing.Actor);
			if
			(	FDistSquared(ViewActor->Location,Playing.Actor->Location)>Square(Playing.Actor->WorldSoundRadius())
			||	Playing.Actor->AmbientSound!=Playing.Sound 
			||  !Realtime )
			{
				// Ambient sound went out of range.
				StopSound( i );
			}
			else
			{
				// Update basic sound properties.
				FLOAT Brightness = 2.0 * (AmbientFactor*Playing.Actor->SoundVolume/255.0);
				if( Playing.Actor->LightType!=LT_None )
				{
					FPlane Color;
					Brightness *= Playing.Actor->LightBrightness/255.0;
//					Viewport->GetOuterUClient()->Engine->Render->GlobalLighting( (Viewport->Actor->ShowFlags & SHOW_PlayerCtrl)!=0, Playing.Actor, Brightness, Color );
				}
				Playing.Volume = Brightness;
				Playing.Radius = Playing.Actor->WorldSoundRadius();
				Playing.Pitch  = Playing.Actor->SoundPitch/64.0;
			}
		}
	}
	unguard;

	// Update all active sounds.
	guard(UpdateSounds);
	ALBeginUpdates();
	MuffleFrame++;
	for( INT Index=0; Index<Channels; Index++ )
	{
		FPlayingSound& Playing = PlayingSounds[Index];
		if( Playing.Actor )
			check(Playing.Actor->IsValid());
		if( PlayingSounds[Index].Id==0 )
		{
			// Sound is not playing.
			continue;
		}
		else if( Playing.Channel && SampleFinished(Playing.Channel) )
		{
			// Sound is finished.
			StopSound( Index );
		}
		else
		{
			// Update positioning from actor, if available.
			if( Playing.Actor )
				Playing.Location = Playing.Actor->Location;

			// Update the priority.
			Playing.Priority = SoundPriority( Viewport, Playing.Location, Playing.Volume, Playing.Radius );

			// Compute the spatialization.
			FVector Location = Playing.Location.TransformPointBy( Coords );
			FLOAT   PanAngle = appAtan2(Location.X, Abs(Location.Z));

			// OpenAL does panning, distance, Doppler and pitch itself.
			if( ALActive() )
			{
				ALVoiceParams Params;
				// Close sounds spread out instead of jumping sides. Headphones place them
				// better, so there only the last step does.
				Params.Spread = 0.1f * Playing.Radius;
				if( ALHeadphones() )
					Params.Spread = Min( Params.Spread, 96.f );
				const UBOOL Own = PlaceOwnSound( Viewport->Actor, ViewActor, Playing, Location );
				if( Own )
					Params.Spread = 0.f;
				Params.X = ReverseStereo ? -Location.X : Location.X;
				Params.Y = Location.Y;
				Params.Z = Location.Z;
				// As in the original mixer, the listener's own velocity is ignored,
				// so sounds the listener makes must not shift either.
				FVector Velocity(0,0,0);
				if( Playing.Actor && Playing.Actor!=ViewActor && !Own )
					Velocity = Playing.Actor->Velocity.TransformVectorBy( Coords );
				Params.VX = ReverseStereo ? -Velocity.X : Velocity.X;
				Params.VY = Velocity.Y;
				Params.VZ = Velocity.Z;
				Params.Volume = Playing.Volume * EFFECT_FACTOR;
				Params.Radius = Playing.Radius;
				Params.Pitch  = Playing.Pitch;

				// Trace each sound every eighth frame and fade between results.
				if( !ActiveOcclusion || Own || Playing.Actor==ViewActor )
					Muffle[Index] = MuffleTarget[Index] = 0.f;
				else if( !Playing.Channel )
					Muffle[Index] = MuffleTarget[Index] = SoundMuffle( ViewActor->GetLevel(), Coords.Origin, Playing.Location, Playing.Radius );
				else if( ((MuffleFrame + Index) & 7) == 0 )
					MuffleTarget[Index] = SoundMuffle( ViewActor->GetLevel(), Coords.Origin, Playing.Location, Playing.Radius );
				const FLOAT MuffleStep = 3.f * DeltaTime;
				Muffle[Index] += Clamp( MuffleTarget[Index] - Muffle[Index], -MuffleStep, MuffleStep );
				Params.Muffle = Muffle[Index];
				if( Playing.Channel )
					ALUpdateVoice( Playing.Channel, Params );
				else
					Playing.Channel = ALStartVoice( Index, GetSound(Playing.Sound), Params );
				continue;
			}

			// Despatialize sounds when you get real close to them.
			FLOAT CenterDist  = 0.1*Playing.Radius;
			FLOAT Size        = Location.Size();
			if( Location.SizeSquared() < Square(CenterDist) )
				PanAngle *= Size / CenterDist;

			// Compute panning and volume.
			INT     SoundPan      = Clamp( (INT)(AUDIO_MAXPAN/2 + PanAngle*AUDIO_MAXPAN*7/8/PI), 0, AUDIO_MAXPAN );
			FLOAT   Attenuation = Clamp(1.0-Size/Playing.Radius,0.0,1.0);
			INT     SoundVolume   = Clamp( (INT)(AUDIO_MAXVOLUME * Playing.Volume * Attenuation * EFFECT_FACTOR), 0, AUDIO_MAXVOLUME );
			if( ReverseStereo )
				SoundPan = AUDIO_MAXPAN - SoundPan;
			if( Location.Z<0.0 && UseSurround )
				SoundPan = AUDIO_MIDPAN | AUDIO_SURPAN;

			// Compute doppler shifting (doesn't account for player's velocity).
			FLOAT Doppler=1.0;
			if( Playing.Actor )
			{
				FLOAT V = (Playing.Actor->Velocity/*-ViewActor->Velocity*/) | (Playing.Actor->Location - ViewActor->Location).SafeNormal();
				Doppler = Clamp( 1.0 - V/DopplerSpeed, 0.5, 2.0 );
			}

			// Update the sound.
			Sample* Sample = GetSound(Playing.Sound);
			FVector Z(0,0,0);
			FVector L(Location.X/400.0,Location.Y/400.0,Location.Z/400.0);

			if( Playing.Channel )
			{
				// Update an existing sound.
				guard(UpdateSample);
				UpdateSample
				( 
					Playing.Channel,
					(INT) (Sample->SamplesPerSec * Playing.Pitch * Doppler),
					SoundVolume,
					SoundPan
				);
				Playing.Channel->BasePanning = SoundPan;
				unguard;
			}
			else
			{
				// Start this new sound.
				guard(StartSample);
				if( !Playing.Channel ) 
					Playing.Channel = StartSample
						( Index+1, Sample, 
						  (INT) (Sample->SamplesPerSec * Playing.Pitch * Doppler), 
						  SoundVolume, SoundPan );
				check(Playing.Channel);
				unguard;
			}
		}
	}
	ALEndUpdates();
	unguard;

	// Unlock before touching UMusic lazy payloads. RegisterMusic/LoadMusic use the
	// same audio mutex internally, and the old Android SDL2_mixer bridge did not
	// depend on UE1 music transition state.  Keep that robust behaviour: follow
	// Viewport->Actor->Song every frame and start/stop by section.
	AUnlock;
	AudioStatsUpdate( appSeconds() - UpdateStart );

	guard(UpdateMusic);
	if( UseDigitalMusic && Viewport && Viewport->Actor )
	{
		UMusic* WantedMusic = Viewport->Actor->Song;
		BYTE WantedSection = Viewport->Actor->SongSection;

		if( WantedMusic != CurrentMusic )
		{
			if( CurrentMusic )
				UnregisterMusic( CurrentMusic );

			CurrentMusic = WantedMusic;
			CurrentSection = 255;

			if( CurrentMusic )
			{
				RegisterMusic( CurrentMusic );
				SetVolumes();
			}
		}

		if( CurrentMusic && CurrentMusic->Handle )
		{
			if( WantedSection == 255 )
			{
				if( CurrentSection != 255 )
					StopMusic();
				CurrentSection = 255;
			}
			else if( WantedSection != CurrentSection || !IsMusicPlaying() )
			{
				UBOOL MusicOk = 0;
				if( CurrentSection == 255 || !IsMusicPlaying() )
					MusicOk = StartMusic( WantedSection );
				else
					MusicOk = SetMusicPosition( WantedSection );

				CurrentSection = MusicOk ? WantedSection : 255;
			}
		}
	}
	else if( CurrentMusic )
	{
		UnregisterMusic( CurrentMusic );
		CurrentMusic = NULL;
		CurrentSection = 255;
	}
	unguard;
	unguard;
}

void UGenericAudioSubsystem::PostRender( FSceneNode* Frame )
{
	guard(UGenericAudioSubsystem::PostRender);
	Frame->Viewport->Canvas->Color = FColor(255,255,255);
	if( AudioStats )
	{
		Frame->Viewport->Canvas->CurX=0;
		Frame->Viewport->Canvas->CurY=16;
		Frame->Viewport->Canvas->WrappedPrintf
		(
			Frame->Viewport->Canvas->SmallFont,
			0, TEXT("GenericAudioSubsystem Statistics")
		);
		for (INT i=0; i<Channels; i++)
		{
			if (PlayingSounds[i].Channel)
			{
				INT Factor;
				if (DetailStats)
					Factor = 16;
				else
					Factor = 8;
					
				// Current Sound.
				Frame->Viewport->Canvas->CurX=10;
				Frame->Viewport->Canvas->CurY=24 + Factor*i;
				Frame->Viewport->Canvas->WrappedPrintf
				( Frame->Viewport->Canvas->SmallFont, 0, TEXT("Channel %2i: %s"),
					i, PlayingSounds[i].Sound->GetFullName() );

				if (DetailStats)
				{
					// Play meter.
					VoiceStats CurrentStats;
					GetVoiceStats( &CurrentStats, PlayingSounds[i].Channel );
					Frame->Viewport->Canvas->CurX=10;
					Frame->Viewport->Canvas->CurY=32 + Factor*i;
					Frame->Viewport->Canvas->WrappedPrintf
					( Frame->Viewport->Canvas->SmallFont, 0, TEXT("  [%s] %05.1f\% Vol: %05.2f"),
						*CurrentStats.CompletionString, CurrentStats.Completion*100, PlayingSounds[i].Volume );
				}
			} else {
				INT Factor;
				if (DetailStats)
					Factor = 16;
				else
					Factor = 8;
					
				Frame->Viewport->Canvas->CurX=10;
				Frame->Viewport->Canvas->CurY=24 + Factor*i;
				if (i >= 10)
					Frame->Viewport->Canvas->WrappedPrintf
					( Frame->Viewport->Canvas->SmallFont, 0, TEXT("Channel %i:  None"),
						i );
				else
					Frame->Viewport->Canvas->WrappedPrintf
					( Frame->Viewport->Canvas->SmallFont, 0, TEXT("Channel %i: None"),
						i );

				if (DetailStats)
				{
					// Play meter.
					Frame->Viewport->Canvas->CurX=10;
					Frame->Viewport->Canvas->CurY=32 + Factor*i;
					Frame->Viewport->Canvas->WrappedPrintf
					( Frame->Viewport->Canvas->SmallFont, 0, TEXT("  [----------]") );
				}
			}
		}
	}
	unguard;
}

/*------------------------------------------------------------------------------------
	Internals.
------------------------------------------------------------------------------------*/

void UGenericAudioSubsystem::SetVolumes()
{
	guard(UGenericAudioSubsystem::SetVolumes);

	// Normalize the volumes.
	FLOAT NormSoundVolume = SoundVolume/255.0;
	FLOAT NormMusicVolume = Clamp(MusicVolume/255.0,0.0,1.0);

	// Set music and effects volumes.
	verify( SetSampleVolume( 127*NormSoundVolume ) );
	if( UseDigitalMusic )
		verify( SetMusicVolume( 127*NormMusicVolume*Max(MusicFade,0.f) ) );
	if( UseCDMusic )
		SetCDAudioVolume( 127*NormMusicVolume*Max(MusicFade,0.f) );

	unguard;
}

void UGenericAudioSubsystem::StopSound( INT Index )
{
	guard(UGenericAudioSubsystem::StopSound);
	FPlayingSound& Playing = PlayingSounds[Index];

	if( Playing.Channel )
	{
		guard(StopSample);
		StopSample( Playing.Channel );
		unguard;
	}
	PlayingSounds[Index] = FPlayingSound();

	unguard;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
