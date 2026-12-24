/*=============================================================================
	AudioReverb.cpp: finds the reverb of the room a point is in (UT99-Shield).

	Sources, first match wins:
	  1. System/Reverb.txt: rooms for stock maps, made by tools/build_reverb.py.
	  2. Zones with bReverbZone in the map itself.
=============================================================================*/

// System headers first: the engine redefines some of their names.
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "AudioPrivate.h"
#include "AudioOpenAL.h"

/*------------------------------------------------------------------------------------
	Reverb.txt. Lines:
	  map <name>
	  room <12 numbers in the order of ALReverbRoom>     numbered from 0 in each map
	  cells <x> <y> <z> <size>     a cube around the map: center and edge
	  <text>                       its cells. "+" is followed by the 8 parts of a cell
	                               (X, then Y, then Z), a letter is a room, "-" no
	                               reverb, "." solid.
------------------------------------------------------------------------------------*/

static TArray<ALReverbRoom>	Rooms;
static TArray<BYTE>			Cells;
static FVector				CellsCenter(0,0,0);
static FLOAT				CellsHalf = 0.f;
static ULevel*				RoomLevel = NULL;

// The cell found last: the listener mostly stays in it.
static FVector				LastCenter(0,0,0);
static FLOAT				LastHalf = 0.f;
static INT					LastRoom = INDEX_NONE;

void RoomReset()
{
	RoomLevel = NULL;
	Rooms.Empty();
	Cells.Empty();
	LastHalf = 0.f;
}

static void LoadRooms( ULevel* Level )
{
	guard(LoadRooms);
	RoomReset();
	RoomLevel = Level;

	TArray<BYTE> File;
	if( !appLoadFileToArray( File, TEXT("Reverb.txt") ) )
		return;
	File.AddItem( 0 );

	const char* MapName = TCHAR_TO_ANSI(Level->GetOuter()->GetName());
	UBOOL InMap = 0;
	char* Next = (char*)&File(0);
	while( char* Line = Next )
	{
		Next = strchr( Line, '\n' );
		if( Next )
			*Next++ = 0;
		if( !strncmp( Line, "map ", 4 ) )
		{
			if( InMap )
				break;
			char Name[128] = "";
			sscanf( Line+4, "%127s", Name );
			InMap = !strcasecmp( Name, MapName );
		}
		else if( InMap && !strncmp( Line, "room ", 5 ) )
		{
			ALReverbRoom R;
			INT Limit = 1;
			if( sscanf( Line+5, "%f %f %f %f %f %f %f %f %f %f %f %d", &R.Gain, &R.GainHF, &R.DecayTime, &R.DecayHFRatio,
				&R.ReflectionsGain, &R.ReflectionsDelay, &R.LateGain, &R.LateDelay, &R.Density, &R.Diffusion, &R.AirGainHF, &Limit )!=12 )
				break;
			R.DecayHFLimit = Limit!=0;
			Rooms.AddItem( R );
		}
		else if( InMap && Next && !strncmp( Line, "cells ", 6 ) )
		{
			if( sscanf( Line+6, "%f %f %f %f", &CellsCenter.X, &CellsCenter.Y, &CellsCenter.Z, &CellsHalf )!=4 )
				break;
			CellsHalf *= 0.5f;
			const char* End = strchr( Next, '\n' );
			const INT Size = End ? (INT)(End-Next) : (INT)strlen( Next );
			if( Size>0 )
			{
				Cells.Add( Size );
				appMemcpy( &Cells(0), Next, Size );
			}
			break;
		}
	}
	AudioLog( "Reverb.txt for %s: %i rooms, %i cells", MapName, Rooms.Num(), Cells.Num() );
	unguard;
}

static UBOOL InCell( const FVector& P, const FVector& Center, FLOAT Half )
{
	return Abs(P.X-Center.X)<Half && Abs(P.Y-Center.Y)<Half && Abs(P.Z-Center.Z)<Half;
}

static INT RoomAt( const FVector& P )
{
	if( InCell( P, LastCenter, LastHalf ) )
		return LastRoom;
	FVector Center = CellsCenter;
	FLOAT   Half   = CellsHalf;
	if( !InCell( P, Center, Half ) )
		return INDEX_NONE;

	const INT Num = Cells.Num();
	INT Pos = 0;
	while( Pos<Num && Cells(Pos)=='+' )
	{
		Half *= 0.5f;
		INT Skip = 0;
		if( P.X>=Center.X ) { Skip |= 1; Center.X += Half; } else Center.X -= Half;
		if( P.Y>=Center.Y ) { Skip |= 2; Center.Y += Half; } else Center.Y -= Half;
		if( P.Z>=Center.Z ) { Skip |= 4; Center.Z += Half; } else Center.Z -= Half;
		// Skip the parts before ours.
		Pos++;
		for( INT Left=Skip; Left>0 && Pos<Num; Pos++ )
			Left += Cells(Pos)=='+' ? 7 : -1;
	}
	LastCenter = Center;
	LastHalf   = Half;
	LastRoom   = Pos<Num && Cells(Pos)>='a' ? Cells(Pos)-'a' : INDEX_NONE;
	return LastRoom;
}

/*------------------------------------------------------------------------------------
	Lookup.
------------------------------------------------------------------------------------*/

// The zone settings describe up to six echo taps, not a room. This conversion is an
// estimate made by reading the property names; it is not how Galaxy.dll did it.
static UBOOL ZoneRoom( AZoneInfo* Zone, ALReverbRoom& Room )
{
	if( !Zone || !Zone->bReverbZone || Zone->MasterGain==0 )
		return 0;
	FLOAT Decay=0.f, First=0.f;
	for( INT i=0; i<6; i++ )
	{
		if( !Zone->Delay[i] || !Zone->Gain[i] )
			continue;
		const FLOAT Delay = Zone->Delay[i] / 1000.f;
		const FLOAT Level = Min( Zone->Gain[i]/255.f, 0.98f );
		Decay = Max( Decay, -3.f*Delay*2.302585f/(FLOAT)appLoge( Level ) );
		First = First>0.f ? Min( First, Delay ) : Delay;
	}
	if( Decay<=0.f )
		return 0;
	RoomGeneric( Room );
	Room.Gain             = 0.6f * Zone->MasterGain/255.f;
	Room.GainHF           = Clamp( Zone->CutoffHz/8000.f, 0.1f, 1.f );
	Room.DecayTime        = Clamp( Decay, 0.4f, 8.f );
	Room.ReflectionsDelay = 0.5f * First;
	Room.LateDelay        = 0.5f * First;
	return 1;
}

void RoomGeneric( ALReverbRoom& Room )
{
	Room.Gain             = 0.25f;
	Room.GainHF           = 0.6f;
	Room.DecayTime        = 1.5f;
	Room.DecayHFRatio     = 0.7f;
	Room.ReflectionsGain  = 0.25f;
	Room.ReflectionsDelay = 0.01f;
	Room.LateGain         = 0.8f;
	Room.LateDelay        = 0.015f;
	Room.Density          = 1.f;
	Room.Diffusion        = 0.9f;
	Room.AirGainHF        = 0.994f;
	Room.DecayHFLimit     = 1;
}

UBOOL RoomFind( ULevel* Level, const FVector& Location, ALReverbRoom& Room, INT& RoomId )
{
	guard(RoomFind);
	if( !Level || !Level->Model )
		return 0;
	if( Level!=RoomLevel )
		LoadRooms( Level );

	if( Cells.Num() )
	{
		RoomId = RoomAt( Location );
		if( RoomId<0 || RoomId>=Rooms.Num() )
			return 0;
		Room = Rooms(RoomId);
		return Room.Gain>0.f;
	}

	const FPointRegion Region = Level->Model->PointRegion( Level->GetLevelInfo(), Location );
	RoomId = 1000 + Region.ZoneNumber;
	return ZoneRoom( Region.Zone, Room );
	unguard;
}
