// UT99-Shield render thread: command arena, two frame slots (at most one frame in flight), context hand-off.
#include <stdlib.h>
#include <new>
#include <vector>
#include <atomic>
#include <pthread.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include "SDL2/SDL.h"
#include "glad.h"
#include "Core.h"
#include "UT99GLThread.h"
#ifdef PLATFORM_ANDROID
#include <android/log.h>
#include <sys/system_properties.h>
#define RTLOG(...) __android_log_print( ANDROID_LOG_INFO, "UT99Perf", __VA_ARGS__ )
#else
#define RTLOG(...) do{}while(0)
#endif

int GUT99GLRecording = 0;

namespace
{
	const size_t BlockSize = 1024 * 1024;
	const size_t KickBytes = 24 * 1024 * 1024;   // submit early during loads so the arena stays bounded

	struct FCmd { void (*Fn)(void*); void* Arg; };
	struct FSlot
	{
		std::vector<FCmd>  Cmds;
		std::vector<char*> Blocks;   // reused every frame
		std::vector<void*> Big;      // oversize allocations, freed after execution
		size_t Block = 0, Used = 0, Bytes = 0;
	};

	FSlot Slots[2];
	int Mode = 0;
	bool RenderOwns = false;
	std::atomic<bool> Background( false ), Rebind( false );
	unsigned Submitted = 0, Completed = 0;
	pthread_mutex_t Mutex = PTHREAD_MUTEX_INITIALIZER;
	pthread_cond_t Cond = PTHREAD_COND_INITIALIZER;
	pthread_t GameThread, RenderThread;
	SDL_Window* Window = NULL;
	SDL_GLContext Context = NULL;
	std::atomic<int> ExecUs( 0 ), SwapUs( 0 );
	int SwapThisBatchUs = 0;

	void ExecuteSlot( FSlot& S )
	{
		const double T0 = UT99PerfNow();
		SwapThisBatchUs = 0;
		for( size_t i = 0; i < S.Cmds.size(); ++i )
			S.Cmds[i].Fn( S.Cmds[i].Arg );
		ExecUs += (int)( ( UT99PerfNow() - T0 ) * 1e6 ) - SwapThisBatchUs;
		S.Cmds.clear();
		for( size_t i = 0; i < S.Big.size(); ++i )
			free( S.Big[i] );
		S.Big.clear();
		S.Block = S.Used = S.Bytes = 0;
	}

	void* ThreadMain( void* )
	{
		pthread_setname_np( pthread_self(), "UT99Render" );
		setpriority( PRIO_PROCESS, syscall( __NR_gettid ), -4 );   // same nice level as SDLThread
		pthread_mutex_lock( &Mutex );
		for( ;; )
		{
			while( Completed == Submitted )
				pthread_cond_wait( &Cond, &Mutex );
			FSlot& S = Slots[Completed & 1];
			pthread_mutex_unlock( &Mutex );
			ExecuteSlot( S );
			pthread_mutex_lock( &Mutex );
			++Completed;
			pthread_cond_broadcast( &Cond );
		}
		return NULL;
	}

	// Hands the recorded slot to the executor and returns once the next slot is free to record into.
	void Submit()
	{
		if( Mode == 1 )
		{
			const int Was = GUT99GLRecording;
			GUT99GLRecording = 0;
			ExecuteSlot( Slots[0] );
			GUT99GLRecording = Was;
			return;
		}
		pthread_mutex_lock( &Mutex );
		++Submitted;
		pthread_cond_broadcast( &Cond );
		while( Submitted - Completed > 1 )
			pthread_cond_wait( &Cond, &Mutex );
		pthread_mutex_unlock( &Mutex );
	}

	FSlot& Recording() { return Slots[Mode == 1 ? 0 : ( Submitted & 1 )]; }

	void Drain()
	{
		if( !Recording().Cmds.empty() )
			Submit();
		if( Mode == 2 )
		{
			pthread_mutex_lock( &Mutex );
			while( Completed != Submitted )
				pthread_cond_wait( &Cond, &Mutex );
			pthread_mutex_unlock( &Mutex );
		}
	}

	bool SwapHook( void* Win )
	{
		if( !GUT99GLRecording )
			return false;                       // game thread owns the context: swap directly
		SDL_Window* W = (SDL_Window*)Win;
		UT99GLCmd( [W]{
			const double T0 = UT99PerfNow();
			SDL_GL_SwapWindow( W );
			const int Us = (int)( ( UT99PerfNow() - T0 ) * 1e6 );
			SwapUs += Us; SwapThisBatchUs += Us;
			static int Errors = 0;
			const GLenum Err = ::glGetError();
			if( Err != GL_NO_ERROR && Errors < 20 ) { ++Errors; RTLOG( "render thread: GL error 0x%x", Err ); }
		} );
		const double T0 = UT99PerfNow();
		Submit();
		UT99PerfAddTime( UP_RTWait, UT99PerfNow() - T0 );
		return true;
	}

	// The viewport re-binds the context on focus changes; skip that while the render thread holds it.
	bool OwnsHook() { return RenderOwns; }

	int SDLCALL Watch( void*, SDL_Event* E )
	{
		const bool OnGameThread = pthread_equal( pthread_self(), GameThread );
		if( E->type == SDL_APP_WILLENTERBACKGROUND )
		{
			Background = true;
			RTLOG( "render thread: entering background (game thread=%d, owned by renderer=%d)", OnGameThread, RenderOwns );
			if( OnGameThread ) UT99GLAcquire();  // SDL saves the calling thread's context just after this
		}
		else if( E->type == SDL_APP_DIDENTERFOREGROUND )
		{
			Background = false;
			Rebind = true;
			RTLOG( "render thread: back in foreground" );
		}
		else if( E->type == SDL_WINDOWEVENT && E->window.event == SDL_WINDOWEVENT_SIZE_CHANGED )
			Rebind = true;                       // may arrive on the Java UI thread: handled at next Lock
		return 1;
	}
}

void* UT99GLAlloc( size_t Size )
{
	FSlot& S = Recording();
	Size = ( Size + 15 ) & ~(size_t)15;
	S.Bytes += Size;
	if( Size > BlockSize / 2 )
	{
		void* P = malloc( Size );
		S.Big.push_back( P );
		return P;
	}
	if( S.Used + Size > BlockSize || S.Blocks.empty() )
	{
		if( !S.Blocks.empty() ) ++S.Block;
		S.Used = 0;
		if( S.Block >= S.Blocks.size() ) S.Blocks.push_back( (char*)malloc( BlockSize ) );
	}
	void* P = S.Blocks[S.Block] + S.Used;
	S.Used += Size;
	return P;
}

void UT99GLPush( void (*Fn)(void*), void* Arg )
{
	FCmd C = { Fn, Arg };
	Recording().Cmds.push_back( C );
	if( Recording().Bytes > KickBytes )
		Submit();
}

GLuint UT99GLGenTexture()
{
	// Threaded modes cannot wait for glGenTextures; ES allows binding an unused name, so number them here.
	static GLuint Next = 0x10000;
	if( Mode == 0 ) { GLuint Id = 0; ::glGenTextures( 1, &Id ); return Id; }
	return Next++;
}

void UT99GLAcquire()
{
	if( Mode == 0 || !pthread_equal( pthread_self(), GameThread ) ) return;
	if( Mode == 1 ) { Drain(); GUT99GLRecording = 0; return; }
	if( !RenderOwns ) return;
	SDL_Window* W = Window;
	UT99GLCmd( [W]{ SDL_GL_MakeCurrent( W, NULL ); } );
	Drain();
	GUT99GLRecording = 0;
	RenderOwns = false;
	if( SDL_GL_MakeCurrent( Window, Context ) != 0 )
		RTLOG( "render thread: acquire failed: %s", SDL_GetError() );
}

void UT99GLFrameBegin()
{
	if( Mode == 0 ) return;
	UT99PerfAddTime( UP_Exec, ExecUs.exchange( 0 ) * 1e-6 );
	if( Mode == 2 ) UT99PerfAddTime( UP_Swap, SwapUs.exchange( 0 ) * 1e-6 );
	if( Rebind.exchange( false ) ) UT99GLAcquire();
	if( Background ) return;
	if( Mode == 1 ) { GUT99GLRecording = 1; return; }
	if( RenderOwns ) return;
	Window = SDL_GL_GetCurrentWindow();
	Context = SDL_GL_GetCurrentContext();
	if( !Window || !Context ) return;
	SDL_GL_MakeCurrent( Window, NULL );
	RenderOwns = true;
	GUT99GLRecording = 1;
	SDL_Window* W = Window;
	SDL_GLContext C = Context;
	UT99GLCmd( [W,C]{ if( SDL_GL_MakeCurrent( W, C ) != 0 ) RTLOG( "render thread: MakeCurrent failed: %s", SDL_GetError() ); } );
}

void UT99GLInit( int Allow )
{
	static bool Done = false;
	if( Done ) return;
	Done = true;
	int Wanted = 2;
#ifdef PLATFORM_ANDROID
	char Prop[PROP_VALUE_MAX] = {0};
	if( __system_property_get( "debug.ut99.renderthread", Prop ) > 0 && Prop[0] >= '0' && Prop[0] <= '2' )
		Wanted = Prop[0] - '0';
#endif
	if( !Allow ) Wanted = 0;
	GameThread = pthread_self();
	if( Wanted == 2 && pthread_create( &RenderThread, NULL, ThreadMain, NULL ) != 0 )
		Wanted = 0;
	Mode = Wanted;
	if( Mode )
	{
		SDL_AddEventWatch( Watch, NULL );
		GUT99SwapHook = SwapHook;
		GUT99GLAcquireHook = UT99GLAcquire;
		GUT99GLOwnedHook = OwnsHook;
	}
	RTLOG( "render thread mode %d", Mode );
	UT99PerfSetInfo( "render_thread", Mode == 2 ? "2" : Mode == 1 ? "1" : "0" );
}
