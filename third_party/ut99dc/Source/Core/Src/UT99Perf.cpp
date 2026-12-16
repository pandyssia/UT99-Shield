/*=============================================================================
	UT99Perf.cpp: UT99-Shield in-game performance capture. See UT99Perf.h.
	Output (Android): <external files dir>/perf/perf_NNN.csv and perf_NNN.txt
	  adb pull /sdcard/Android/data/com.ast.ut99/files/perf
=============================================================================*/
#include "CorePrivate.h"
#include "UT99Perf.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <algorithm>
#include <string>
#include <vector>
#if defined(PLATFORM_SDL)
#include <SDL2/SDL.h>
#endif
#ifdef PLATFORM_ANDROID
#include <android/log.h>
#endif

CORE_API UBOOL GUT99PerfActive = 0;
CORE_API INT   GUT99PerfDepth[UP_TimerCount];

static const char* TimerNames[UP_TimerCount]     = { "level", "render", "mesh", "script", "sight", "path", "tick", "swap", "upload", "light", "getframe", "faces", "texlock", "submit", "gldraw", "bind", "shadersw", "setup", "cpu", "gpu", "exec", "rtwait" };
static const char* CounterNames[UC_CounterCount] = { "meshes", "tris", "draws", "texbinds", "shaders", "script_events", "sight_calls", "path_calls", "uploads" };

struct FPerfState
{
	FILE*  Csv;
	std::string CsvPath, TxtPath, Dir;
	DOUBLE StartTime, LastFrameBegin, LastFlush, FrameBeginTime;
	DOUBLE CpuBegin = 0;
	DOUBLE Timers[UP_TimerCount];
	INT    Counters[UC_CounterCount];
	INT    Frames;
	std::string PendingNote, LastMap, Message;
	DOUBLE MessageUntil;
	std::vector<std::pair<std::string,std::string> > Info;
	// Samples for summary.
	std::vector<float> FrameMs;
	std::vector<float> TimerMs[UP_TimerCount];
	DOUBLE CounterSum[UC_CounterCount];
	// frame time grouped by visible meshes: 0, 1-2, 3-4, 5-8, 9+
	DOUBLE BucketMs[5]; INT BucketN[5]; float BucketMax[5];
	DOUBLE PawnSum; INT MaxPawns;
	FPerfState() : Csv(NULL), StartTime(0), LastFrameBegin(0), LastFlush(0), FrameBeginTime(0), Frames(0), MessageUntil(0), PawnSum(0), MaxPawns(0)
	{ memset(Timers,0,sizeof(Timers)); memset(Counters,0,sizeof(Counters)); memset(CounterSum,0,sizeof(CounterSum)); memset(BucketMs,0,sizeof(BucketMs)); memset(BucketN,0,sizeof(BucketN)); memset(BucketMax,0,sizeof(BucketMax)); }
};
static FPerfState GP;

CORE_API bool (*GUT99SwapHook)( void* ) = 0;
CORE_API void (*GUT99GLAcquireHook)() = 0;
CORE_API bool (*GUT99GLOwnedHook)() = 0;

static DOUBLE ThreadCpuNow()
{
	struct timespec ts; clock_gettime( CLOCK_THREAD_CPUTIME_ID, &ts );
	return (DOUBLE)ts.tv_sec + (DOUBLE)ts.tv_nsec * 1e-9;
}

CORE_API DOUBLE UT99PerfNow()
{
	struct timespec ts; clock_gettime( CLOCK_MONOTONIC, &ts );
	return (DOUBLE)ts.tv_sec + (DOUBLE)ts.tv_nsec * 1e-9;
}
CORE_API void UT99PerfAddTime( INT T, DOUBLE S ) { if( T>=0 && T<UP_TimerCount ) GP.Timers[T] += S; }
CORE_API void UT99PerfAddCount( INT C, INT N )   { if( C>=0 && C<UC_CounterCount ) GP.Counters[C] += N; }

CORE_API void UT99PerfSetInfo( const char* K, const char* V )
{
	for( size_t i=0; i<GP.Info.size(); i++ )
		if( GP.Info[i].first == K ) { GP.Info[i].second = V; return; }
	GP.Info.push_back( std::make_pair( std::string(K), std::string(V) ) );
}

static void PerfLog( const char* Msg )
{
#ifdef PLATFORM_ANDROID
	__android_log_print( ANDROID_LOG_INFO, "UT99Perf", "%s", Msg );
#endif
}
static void SetMessage( const std::string& M, DOUBLE Secs )
{
	GP.Message = M; GP.MessageUntil = UT99PerfNow() + Secs; PerfLog( M.c_str() );
}

static std::string PerfDir()
{
	std::string Base;
#if defined(PLATFORM_SDL) && defined(PLATFORM_ANDROID)
	const char* P = SDL_AndroidGetExternalStoragePath();
	if( !P ) P = SDL_AndroidGetInternalStoragePath();
	if( P ) Base = P;
#endif
	if( Base.empty() ) Base = ".";
	std::string D = Base + "/perf";
	mkdir( D.c_str(), 0777 );
	return D;
}

static float Pct( std::vector<float> V, float P )
{
	if( V.empty() ) return 0;
	std::sort( V.begin(), V.end() );
	size_t i = (size_t)( P * (V.size()-1) + 0.5f );
	return V[i];
}
static float Avg( const std::vector<float>& V )
{
	if( V.empty() ) return 0; DOUBLE S=0; for( size_t i=0;i<V.size();i++ ) S+=V[i]; return (float)(S/V.size());
}

static void WriteSummary()
{
	FILE* F = fopen( GP.TxtPath.c_str(), "w" );
	if( !F ) return;
	DOUBLE Dur = UT99PerfNow() - GP.StartTime;
	fprintf( F, "UT99-Shield perf capture\n" );
	fprintf( F, "csv=%s\nduration_s=%.1f frames=%d avg_fps=%.1f\n", GP.CsvPath.c_str(), Dur, GP.Frames, Dur>0 ? GP.Frames/Dur : 0.0 );
	for( size_t i=0; i<GP.Info.size(); i++ )
		fprintf( F, "%s=%s\n", GP.Info[i].first.c_str(), GP.Info[i].second.c_str() );
	fprintf( F, "\nframe_ms: avg=%.2f p50=%.2f p95=%.2f p99=%.2f max=%.2f\n",
		Avg(GP.FrameMs), Pct(GP.FrameMs,0.5f), Pct(GP.FrameMs,0.95f), Pct(GP.FrameMs,0.99f), Pct(GP.FrameMs,1.f) );
	INT Over33=0, Over50=0;
	for( size_t i=0;i<GP.FrameMs.size();i++ ) { if( GP.FrameMs[i]>33.4f ) Over33++; if( GP.FrameMs[i]>50.f ) Over50++; }
	fprintf( F, "frames over 33.3ms: %d (%.1f%%)  over 50ms: %d (%.1f%%)\n",
		Over33, GP.Frames ? 100.0*Over33/GP.Frames : 0.0, Over50, GP.Frames ? 100.0*Over50/GP.Frames : 0.0 );
	fprintf( F, "\ntimer (ms/frame)   avg     p95     max   (script is inclusive of sight/path)\n" );
	for( INT t=0; t<UP_TimerCount; t++ )
		fprintf( F, "%-16s %6.2f  %6.2f  %6.2f\n", TimerNames[t], Avg(GP.TimerMs[t]), Pct(GP.TimerMs[t],0.95f), Pct(GP.TimerMs[t],1.f) );
	fprintf( F, "\ncounter (per frame avg)\n" );
	for( INT c=0; c<UC_CounterCount; c++ )
		fprintf( F, "%-16s %8.1f\n", CounterNames[c], GP.Frames ? GP.CounterSum[c]/GP.Frames : 0.0 );
	fprintf( F, "pawns avg=%.1f max=%d\n", GP.Frames ? GP.PawnSum/GP.Frames : 0.0, GP.MaxPawns );
	static const char* BN[5] = { "0 meshes", "1-2", "3-4", "5-8", "9+" };
	fprintf( F, "\nframe time by meshes drawn per frame\nbucket     frames  avg_ms  max_ms\n" );
	for( INT b=0; b<5; b++ )
		fprintf( F, "%-9s %7d  %6.2f  %6.2f\n", BN[b], GP.BucketN[b], GP.BucketN[b] ? GP.BucketMs[b]/GP.BucketN[b] : 0.0, GP.BucketMax[b] );
	fclose( F );
}

static void StartCapture()
{
	if( GP.Csv ) return;
	GP.Dir = PerfDir();
	char Name[64]; time_t T = time(NULL); struct tm* L = localtime(&T);
	strftime( Name, sizeof(Name), "perf_%Y%m%d_%H%M%S", L );
	GP.CsvPath = GP.Dir + "/" + Name + ".csv";
	GP.TxtPath = GP.Dir + "/" + Name + ".txt";
	GP.Csv = fopen( GP.CsvPath.c_str(), "w" );
	if( !GP.Csv ) { SetMessage( "PERF: cannot open " + GP.CsvPath, 5 ); return; }
	fprintf( GP.Csv, "t,frame_ms" );
	for( INT t=0; t<UP_TimerCount; t++ ) fprintf( GP.Csv, ",%s_ms", TimerNames[t] );
	for( INT c=0; c<UC_CounterCount; c++ ) fprintf( GP.Csv, ",%s", CounterNames[c] );
	fprintf( GP.Csv, ",pawns,actors,map,note\n" );
	{ DOUBLE T0 = UT99PerfNow(); for( INT i=0; i<20000; i++ ) (void)UT99PerfNow(); char B[32]; snprintf( B, sizeof(B), "%.0f", ( UT99PerfNow() - T0 ) / 20000.0 * 1e9 ); UT99PerfSetInfo( "clock_gettime_ns", B ); PerfLog( ( std::string("PERF: clock_gettime ") + B + " ns/call" ).c_str() ); }
	GP.Frames = 0; GP.FrameMs.clear();
	for( INT t=0; t<UP_TimerCount; t++ ) GP.TimerMs[t].clear();
	memset(GP.CounterSum,0,sizeof(GP.CounterSum)); memset(GP.BucketMs,0,sizeof(GP.BucketMs)); memset(GP.BucketN,0,sizeof(GP.BucketN)); memset(GP.BucketMax,0,sizeof(GP.BucketMax));
	GP.PawnSum = 0; GP.MaxPawns = 0;
	memset( GUT99PerfDepth, 0, sizeof(GUT99PerfDepth) );
	memset( GP.Timers, 0, sizeof(GP.Timers) ); memset( GP.Counters, 0, sizeof(GP.Counters) );
	GP.StartTime = GP.LastFrameBegin = GP.LastFlush = UT99PerfNow();
	GP.PendingNote.clear();
	GUT99PerfActive = 1;
	SetMessage( "PERF: recording -> " + GP.CsvPath, 4 );
}

static void StopCapture()
{
	if( !GP.Csv ) return;
	GUT99PerfActive = 0;
	fclose( GP.Csv ); GP.Csv = NULL;
	WriteSummary();
	char Buf[64]; snprintf( Buf, sizeof(Buf), "%d frames", GP.Frames );
	SetMessage( std::string("PERF: saved ") + Buf + " -> " + GP.TxtPath, 8 );
}

static void AddMark( const char* Text )
{
	if( !GP.Csv ) return;
	GP.PendingNote += GP.PendingNote.empty() ? "" : "|";
	GP.PendingNote += (Text && *Text) ? Text : "mark";
	SetMessage( std::string("PERF: mark '") + ((Text && *Text) ? Text : "mark") + "'", 2 );
}

// --- Input polling (called once per frame) ---
static void PollInput()
{
#if defined(PLATFORM_SDL)
	static DOUBLE ChordStart = 0, FingerStart = 0; static UBOOL ChordFired = 0, FingerFired = 0, F9Old = 0, F10Old = 0;
	const Uint8* Keys = SDL_GetKeyboardState( NULL );
	UBOOL F9 = Keys && Keys[SDL_SCANCODE_F9], F10 = Keys && Keys[SDL_SCANCODE_F10];
	if( F9 && !F9Old ) { if( GP.Csv ) StopCapture(); else StartCapture(); }
	if( F10 && !F10Old ) AddMark( "key" );
	F9Old = F9; F10Old = F10;

	// L3 + R3 on any game controller.
	UBOOL Chord = 0;
	for( INT i=0; i<SDL_NumJoysticks(); i++ )
	{
		if( !SDL_IsGameController(i) ) continue;
		SDL_GameController* C = SDL_GameControllerFromInstanceID( SDL_JoystickGetDeviceInstanceID(i) );
		if( C && SDL_GameControllerGetButton(C,SDL_CONTROLLER_BUTTON_LEFTSTICK) && SDL_GameControllerGetButton(C,SDL_CONTROLLER_BUTTON_RIGHTSTICK) )
			Chord = 1;
	}
	DOUBLE Now = UT99PerfNow();
	if( Chord )
	{
		if( ChordStart == 0 ) { ChordStart = Now; ChordFired = 0; }
		if( !ChordFired && Now - ChordStart >= 1.0 ) { ChordFired = 1; if( GP.Csv ) StopCapture(); else StartCapture(); }
	}
	else
	{
		if( ChordStart != 0 && !ChordFired && Now - ChordStart > 0.05 ) AddMark( "pad" );
		ChordStart = 0;
	}

	// Four fingers held 1s on the touchscreen.
	UBOOL Fingers = 0;
	for( INT d=0; d<SDL_GetNumTouchDevices(); d++ )
		if( SDL_GetNumTouchFingers( SDL_GetTouchDevice(d) ) >= 4 ) Fingers = 1;
	if( Fingers )
	{
		if( FingerStart == 0 ) { FingerStart = Now; FingerFired = 0; }
		if( !FingerFired && Now - FingerStart >= 1.0 ) { FingerFired = 1; if( GP.Csv ) StopCapture(); else StartCapture(); }
	}
	else FingerStart = 0;
#endif
}

#if defined(PLATFORM_SDL)
// Android lifecycle: write a summary when the app goes to the background and close on terminate.
static int SDLCALL PerfEventWatch( void*, SDL_Event* E )
{
	if( E->type == SDL_APP_WILLENTERBACKGROUND && GP.Csv ) { fflush( GP.Csv ); WriteSummary(); PerfLog( "PERF: summary written (background)" ); }
	else if( E->type == SDL_APP_TERMINATING ) StopCapture();
	return 1;
}
#endif

CORE_API void UT99PerfFrameBegin()
{
#if defined(UT99_PERF_AUTOSTART) && defined(PLATFORM_SDL)
	static UBOOL Init = 0;
	if( !Init ) { Init = 1; SDL_AddEventWatch( PerfEventWatch, NULL ); StartCapture(); }
#endif
	PollInput();
	if( !GUT99PerfActive ) return;
	GP.FrameBeginTime = UT99PerfNow();
	GP.CpuBegin = ThreadCpuNow();
}

CORE_API void UT99PerfFrameEnd( INT Pawns, INT Actors, const TCHAR* MapName )
{
	if( !GUT99PerfActive || !GP.Csv ) return;
	DOUBLE Now = GP.FrameBeginTime;
	GP.Timers[UP_Tick] += UT99PerfNow() - Now;   // whole UGameEngine::Tick
	GP.Timers[UP_CPU] += ThreadCpuNow() - GP.CpuBegin;
	DOUBLE FrameMs = ( Now - GP.LastFrameBegin ) * 1000.0;
	GP.LastFrameBegin = Now;
	if( GP.Frames == 0 ) FrameMs = 0;   // first row has no interval
	fprintf( GP.Csv, "%.3f,%.2f", Now - GP.StartTime, FrameMs );
	for( INT t=0; t<UP_TimerCount; t++ ) { float M = (float)(GP.Timers[t]*1000.0); fprintf( GP.Csv, ",%.2f", M ); if( GP.Frames ) GP.TimerMs[t].push_back( M ); }
	for( INT c=0; c<UC_CounterCount; c++ ) { fprintf( GP.Csv, ",%d", GP.Counters[c] ); if( GP.Frames ) GP.CounterSum[c] += GP.Counters[c]; }
	std::string Map = MapName ? TCHAR_TO_ANSI(MapName) : "";
	fprintf( GP.Csv, ",%d,%d,%s,%s\n", Pawns, Actors, Map.c_str(), GP.PendingNote.c_str() );
	if( GP.Frames )
	{
		GP.FrameMs.push_back( (float)FrameMs );
		GP.PawnSum += Pawns; if( Pawns > GP.MaxPawns ) GP.MaxPawns = Pawns;
		INT M = GP.Counters[UC_Meshes];
		INT B = M==0 ? 0 : M<=2 ? 1 : M<=4 ? 2 : M<=8 ? 3 : 4;
		GP.BucketN[B]++; GP.BucketMs[B] += FrameMs; if( FrameMs > GP.BucketMax[B] ) GP.BucketMax[B] = (float)FrameMs;
	}
	if( Map != GP.LastMap ) { UT99PerfSetInfo( "map", Map.c_str() ); GP.LastMap = Map; }
	GP.PendingNote.clear();
	GP.Frames++;

	memset( GP.Timers, 0, sizeof(GP.Timers) ); memset( GP.Counters, 0, sizeof(GP.Counters) );
	if( Now - GP.LastFlush > 5.0 ) { fflush( GP.Csv ); GP.LastFlush = Now; }
}

CORE_API UBOOL UT99PerfExec( const TCHAR* Cmd, FOutputDevice& Ar )
{
	const TCHAR* Str = Cmd;
	if( !ParseCommand( &Str, TEXT("PERF") ) ) return 0;
	if( ParseCommand( &Str, TEXT("START") ) ) { StartCapture(); }
	else if( ParseCommand( &Str, TEXT("STOP") ) ) { StopCapture(); }
	else if( ParseCommand( &Str, TEXT("SAVE") ) ) { if( GP.Csv ) { fflush( GP.Csv ); WriteSummary(); SetMessage( "PERF: saved snapshot", 3 ); } }
	else if( ParseCommand( &Str, TEXT("MARK") ) ) { AddMark( TCHAR_TO_ANSI(Str) ); }
	else
	{
		Ar.Logf( TEXT("PERF %s frames=%d dir=%s"), GP.Csv ? TEXT("recording") : TEXT("idle"), GP.Frames, GP.Dir.empty() ? TEXT("-") : ANSI_TO_TCHAR(GP.Dir.c_str()) );
		Ar.Logf( TEXT("Usage: PERF START | STOP | SAVE | MARK <text>. F9 toggle, F10 mark, L3+R3 hold=toggle tap=mark, 4 fingers hold=toggle.") );
	}
	return 1;
}

CORE_API UBOOL UT99PerfOverlay( char* Buf, INT Len )
{
	DOUBLE Now = UT99PerfNow();
	if( GP.Csv )
	{
		snprintf( Buf, Len, "PERF REC %.0fs  %d frames%s%s", Now - GP.StartTime, GP.Frames,
			Now < GP.MessageUntil ? "  " : "", Now < GP.MessageUntil ? GP.Message.c_str() : "" );
		return 1;
	}
	if( Now < GP.MessageUntil ) { snprintf( Buf, Len, "%s", GP.Message.c_str() ); return 1; }
	return 0;
}
