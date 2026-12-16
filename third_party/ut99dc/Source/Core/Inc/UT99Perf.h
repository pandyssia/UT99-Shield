/*=============================================================================
	UT99Perf.h: UT99-Shield in-game performance capture.
	Cost when inactive: one flag test per probe. Start/stop with console
	"PERF START|STOP|MARK <text>|SAVE|STATUS", F9/F10, L3+R3 (hold 1s = toggle,
	tap = mark) or 4 fingers held on the touchscreen for 1s.
=============================================================================*/
#ifndef UT99PERF_H
#define UT99PERF_H

// Timers (seconds per frame, summed). Script is inclusive of Sight/Path.
// Setup = actor light setup; CPU = game-thread CPU time inside Tick (Tick - CPU = blocked); GPU = GL timer query, lagged 1-3 frames.
// Tick = whole UGameEngine::Tick; Swap = SDL_GL_SwapWindow (vsync wait); Upload = GL texture upload.
enum { UP_Level, UP_Render, UP_Mesh, UP_Script, UP_Sight, UP_Path, UP_Tick, UP_Swap, UP_Upload, UP_Light, UP_Frame, UP_Faces, UP_TexLock, UP_Submit, UP_GLDraw, UP_Bind, UP_ShaderSw, UP_Setup, UP_CPU, UP_GPU, UP_Exec, UP_RTWait, UP_TimerCount };
// Counters (per frame, summed).
enum { UC_Meshes, UC_Tris, UC_DrawCalls, UC_TexBinds, UC_ShaderSwitch,
       UC_ScriptEvents, UC_SightCalls, UC_PathCalls, UC_Uploads, UC_CounterCount };

extern CORE_API UBOOL GUT99PerfActive;
extern CORE_API INT   GUT99PerfDepth[UP_TimerCount];

// Render-thread hooks, set by the GL driver and used by the viewport (null when the thread is off).
extern CORE_API bool (*GUT99SwapHook)( void* Window );   // true: swap was queued
extern CORE_API void (*GUT99GLAcquireHook)();            // make the context current on the game thread
extern CORE_API bool (*GUT99GLOwnedHook)();              // true: the render thread holds the context

CORE_API DOUBLE UT99PerfNow();
CORE_API void   UT99PerfAddTime( INT Timer, DOUBLE Seconds );
CORE_API void   UT99PerfAddCount( INT Counter, INT N );
CORE_API void   UT99PerfFrameBegin();
CORE_API void   UT99PerfFrameEnd( INT Pawns, INT Actors, const TCHAR* MapName );
CORE_API void   UT99PerfSetInfo( const char* Key, const char* Value );
CORE_API UBOOL  UT99PerfExec( const TCHAR* Cmd, FOutputDevice& Ar );
// Returns 1 and fills Buf when an on-screen line should be shown.
CORE_API UBOOL  UT99PerfOverlay( char* Buf, INT Len );

// Times a scope; nested scopes of the same timer count once (outermost).
struct FUT99PerfScope
{
	INT Timer; DOUBLE Start;
	FUT99PerfScope( INT InTimer ) : Timer(InTimer), Start(0)
	{
		if( GUT99PerfActive && GUT99PerfDepth[Timer]++ == 0 )
			Start = UT99PerfNow();
		else if( GUT99PerfActive )
			Start = -1;
	}
	~FUT99PerfScope()
	{
		if( Start != 0 )
		{
			if( GUT99PerfDepth[Timer] > 0 ) GUT99PerfDepth[Timer]--;
			if( Start > 0 ) UT99PerfAddTime( Timer, UT99PerfNow() - Start );
		}
	}
};
#define UT99_PERF_SCOPE(Timer) FUT99PerfScope UT99PerfScope_##Timer( Timer )
// Manual start/stop timing for spans that cross block structure.
#define UT99_PERF_T0(v) DOUBLE v = GUT99PerfActive ? UT99PerfNow() : 0
#define UT99_PERF_T1(v,Timer) do{ if( v != 0 ) UT99PerfAddTime( Timer, UT99PerfNow() - v ); }while(0)
#define UT99_PERF_COUNT(Counter,N) do{ if( GUT99PerfActive ) UT99PerfAddCount( Counter, N ); }while(0)

#endif
