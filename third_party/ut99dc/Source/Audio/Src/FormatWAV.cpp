/*=============================================================================
	FormatWAV.cpp: Unreal audio wav reading code.
	Copyright 1999 Epic Games, Inc. All Rights Reserved.

Revision history:
	* Created by Brandon Reinhart.
=============================================================================*/

/*------------------------------------------------------------------------------------
	Audio includes.
------------------------------------------------------------------------------------*/

#include "AudioPrivate.h"

/*------------------------------------------------------------------------------------
	WAVE management.
------------------------------------------------------------------------------------*/

// Parses a WAV image into lSample. Every read is bounded by Chunk->DataLength, since
// custom packages can hold truncated or malformed files.
// Returns NULL, with lSample->Data unset, if there is no playable PCM data.
Sample* LoadWAV( Sample* lSample, MemChunk* Chunk )
{
	const DWORD FileHeaderSize  = sizeof(WAVFileHeader);
	const DWORD ChunkHeaderSize = sizeof(WAVChunkHeader);
	if (Chunk->DataLength < FileHeaderSize)
		return NULL;

	WAVFileHeader FileHeader;
	appMemcpy( &FileHeader, Chunk->Data, FileHeaderSize );

	// Stop at the end of the RIFF data or of the buffer, whichever is first.
	// Some writers leave the RIFF size unset; use the whole buffer then.
	DWORD End = Chunk->DataLength;
	if (FileHeader.Size > 4 && FileHeader.Size < End - 8)
		End = FileHeader.Size + 8;

	WAVFormatHeader FormatHeader;
	UBOOL HaveFormat = 0;
	DWORD Position = FileHeaderSize;
	while (Position < End && Chunk->DataLength - Position >= ChunkHeaderSize)
	{
		WAVChunkHeader ChunkHeader;
		appMemcpy( &ChunkHeader, Chunk->Data + Position, ChunkHeaderSize );
		Position += ChunkHeaderSize;

		// Clamp the chunk to the bytes that exist.
		const BYTE* ChunkData = Chunk->Data + Position;
		const DWORD Available = Chunk->DataLength - Position;
		const DWORD ChunkSize = ChunkHeader.Size < Available ? ChunkHeader.Size : Available;

		if (!appMemcmp(ChunkHeader.ID, "fmt ", 4))
		{
			if (ChunkSize < sizeof(WAVFormatHeader))
				return NULL;
			appMemcpy( &FormatHeader, ChunkData, sizeof(WAVFormatHeader) );
			HaveFormat = 1;
		}
		else if (!appMemcmp(ChunkHeader.ID, "data", 4) && !lSample->Data)
		{
			// Only PCM at rates the mixer can convert. The block must hold at least one
			// sample of the width the mixer will read.
			if (!HaveFormat || FormatHeader.Format != 0x0001)
				return NULL;
			if ((FormatHeader.SamplesPerSec != 11025) && (FormatHeader.SamplesPerSec != 22050) && (FormatHeader.SamplesPerSec != 44100))
				return NULL;
			if (FormatHeader.BlockAlign < (FormatHeader.BitsPerSample == 16 ? 2 : 1))
				return NULL;
			const DWORD Length = ChunkSize / FormatHeader.BlockAlign;
			if (Length == 0)
				return NULL;

			lSample->Size = sizeof(lSample);
			lSample->Panning = AUDIO_MIDPAN;
			lSample->Volume = AUDIO_MAXVOLUME;
			if (FormatHeader.Channels == 2)
				lSample->Type = SAMPLE_STEREO;
			else
				lSample->Type = SAMPLE_MONO;
			if (FormatHeader.BitsPerSample == 16)
				lSample->Type |= SAMPLE_16BIT;
			else
				lSample->Type |= SAMPLE_8BIT;
			lSample->Length = Length;
			lSample->LoopStart = 0;
			lSample->LoopEnd = 0;
			lSample->SamplesPerSec = FormatHeader.SamplesPerSec;
			lSample->Data = appMalloc( Length * FormatHeader.BlockAlign, TEXT("Sample data.") );
			if (!lSample->Data)
				return NULL;
			appMemcpy( lSample->Data, ChunkData, Length * FormatHeader.BlockAlign );
		}
		else if (!appMemcmp(ChunkHeader.ID, "smpl", 4) && ChunkSize >= sizeof(WAVSampleHeader))
		{
			WAVSampleHeader SampleHeader;
			appMemcpy( &SampleHeader, ChunkData, sizeof(WAVSampleHeader) );
			if (SampleHeader.Loops != 0)
			{
				if (SampleHeader.Loop[0].Type & 1)
					lSample->Type |= SAMPLE_BIDILOOP | SAMPLE_LOOPED;
				else
					lSample->Type |= SAMPLE_LOOPED;
				lSample->LoopStart = SampleHeader.Loop[0].Start;
				lSample->LoopEnd = SampleHeader.Loop[0].End;
			}
		}

		// Chunks are padded to an even size.
		Position += ChunkSize;
		if ((ChunkSize & 1) && Position < Chunk->DataLength)
			Position++;
	}
	return lSample->Data ? lSample : NULL;
}

