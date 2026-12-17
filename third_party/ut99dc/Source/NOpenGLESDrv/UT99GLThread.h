/*
	UT99-Shield render thread.

	The driver's GL calls are routed through thin proxies (see the #defines below).
	  mode 0: call GL directly                                  (debug.ut99.renderthread=0)
	  mode 1: record, then execute on the game thread           (=1, for checking the recorder)
	  mode 2: record, execute on a dedicated render thread      (=2, default)
	Anything that needs a GL return value calls UT99GLAcquire() first, which drains the queue and gives the
	context back to the game thread until the next Lock().
*/
#pragma once
#include <stddef.h>

extern int GUT99GLRecording;   // 1: proxies record instead of calling GL

void  UT99GLInit( int Allow );       // after the GL context and resources exist
void  UT99GLAcquire();               // drain and make the context current on the game thread
void  UT99GLFrameBegin();            // start of Lock(): hand the context to the render thread
void* UT99GLAlloc( size_t Size );    // per-frame arena memory, valid until the frame has executed
void  UT99GLPush( void (*Fn)(void*), void* Arg );
GLuint UT99GLGenTexture();

template<class F> inline void UT99GLCmd( const F& Func )
{
	if( !GUT99GLRecording ) { F Copy( Func ); Copy(); return; }
	void* Mem = UT99GLAlloc( sizeof(F) );
	new( Mem ) F( Func );
	UT99GLPush( []( void* P ) { (*(F*)P)(); }, Mem );
}

inline const void* UT99GLCopy( const void* Src, size_t Size )
{
	if( !GUT99GLRecording || !Src ) return Src;
	void* Dst = UT99GLAlloc( Size );
	__builtin_memcpy( Dst, Src, Size );
	return Dst;
}

#define UT99_GL_PROXY0(Name) inline void ut99_##Name() { UT99GLCmd( []{ ::Name(); } ); }
#define UT99_GL_PROXY1(Name,A) inline void ut99_##Name( A a ) { UT99GLCmd( [=]{ ::Name(a); } ); }
#define UT99_GL_PROXY2(Name,A,B) inline void ut99_##Name( A a, B b ) { UT99GLCmd( [=]{ ::Name(a,b); } ); }
#define UT99_GL_PROXY3(Name,A,B,C) inline void ut99_##Name( A a, B b, C c ) { UT99GLCmd( [=]{ ::Name(a,b,c); } ); }
#define UT99_GL_PROXY4(Name,A,B,C,D) inline void ut99_##Name( A a, B b, C c, D d ) { UT99GLCmd( [=]{ ::Name(a,b,c,d); } ); }

UT99_GL_PROXY0(glFlush)
UT99_GL_PROXY0(glFinish)
UT99_GL_PROXY1(glEnable, GLenum)
UT99_GL_PROXY1(glDisable, GLenum)
UT99_GL_PROXY1(glDepthMask, GLboolean)
UT99_GL_PROXY1(glDepthFunc, GLenum)
UT99_GL_PROXY1(glClear, GLbitfield)
UT99_GL_PROXY1(glClearDepthf, GLfloat)
UT99_GL_PROXY1(glUseProgram, GLuint)
UT99_GL_PROXY1(glActiveTexture, GLenum)
UT99_GL_PROXY1(glEnableVertexAttribArray, GLuint)
UT99_GL_PROXY1(glDisableVertexAttribArray, GLuint)
UT99_GL_PROXY2(glBlendFunc, GLenum, GLenum)
UT99_GL_PROXY2(glBindBuffer, GLenum, GLuint)
UT99_GL_PROXY2(glBindTexture, GLenum, GLuint)
UT99_GL_PROXY2(glUniform1f, GLint, GLfloat)
UT99_GL_PROXY2(glUniform1i, GLint, GLint)
UT99_GL_PROXY2(glPixelStorei, GLenum, GLint)
UT99_GL_PROXY3(glTexParameteri, GLenum, GLenum, GLint)
UT99_GL_PROXY4(glViewport, GLint, GLint, GLsizei, GLsizei)
UT99_GL_PROXY4(glScissor, GLint, GLint, GLsizei, GLsizei)
UT99_GL_PROXY4(glClearColor, GLfloat, GLfloat, GLfloat, GLfloat)
UT99_GL_PROXY4(glColorMask, GLboolean, GLboolean, GLboolean, GLboolean)

// The pointer arguments below are offsets into the bound ring buffers (the thread is disabled without the ring).
inline void ut99_glVertexAttribPointer( GLuint i, GLint n, GLenum t, GLboolean norm, GLsizei stride, const void* p )
{
	UT99GLCmd( [=]{ ::glVertexAttribPointer( i, n, t, norm, stride, p ); } );
}
inline void ut99_glDrawElements( GLenum mode, GLsizei count, GLenum type, const void* indices )
{
	UT99GLCmd( [=]{ ::glDrawElements( mode, count, type, indices ); } );
}
// These carry data, which is copied into the frame arena because the caller reuses its buffer.
inline void ut99_glBufferData( GLenum t, GLsizeiptr n, const void* p, GLenum u )
{
	const void* d = UT99GLCopy( p, n );
	UT99GLCmd( [=]{ ::glBufferData( t, n, d, u ); } );
}
inline void ut99_glBufferSubData( GLenum t, GLintptr o, GLsizeiptr n, const void* p )
{
	const void* d = UT99GLCopy( p, n );
	UT99GLCmd( [=]{ ::glBufferSubData( t, o, n, d ); } );
}
inline void ut99_glUniformMatrix4fv( GLint loc, GLsizei count, GLboolean transpose, const GLfloat* v )
{
	const GLfloat* d = (const GLfloat*)UT99GLCopy( v, count * 16 * sizeof(GLfloat) );
	UT99GLCmd( [=]{ ::glUniformMatrix4fv( loc, count, transpose, d ); } );
}
// The driver only uploads 4-byte-per-texel data (RGBA/BGRA, unsigned byte).
inline void ut99_glTexImage2D( GLenum target, GLint level, GLint internal, GLsizei w, GLsizei h, GLint border, GLenum format, GLenum type, const void* p )
{
	const void* d = UT99GLCopy( p, (size_t)w * h * 4 );
	UT99GLCmd( [=]{ ::glTexImage2D( target, level, internal, w, h, border, format, type, d ); } );
}
inline void ut99_glTexSubImage2D( GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, const void* p )
{
	const void* d = UT99GLCopy( p, (size_t)w * h * 4 );
	UT99GLCmd( [=]{ ::glTexSubImage2D( target, level, x, y, w, h, format, type, d ); } );
}

#define glFlush ut99_glFlush
#define glFinish ut99_glFinish
#define glEnable ut99_glEnable
#define glDisable ut99_glDisable
#define glDepthMask ut99_glDepthMask
#define glDepthFunc ut99_glDepthFunc
#define glClear ut99_glClear
#define glClearDepthf ut99_glClearDepthf
#define glUseProgram ut99_glUseProgram
#define glActiveTexture ut99_glActiveTexture
#define glEnableVertexAttribArray ut99_glEnableVertexAttribArray
#define glDisableVertexAttribArray ut99_glDisableVertexAttribArray
#define glBlendFunc ut99_glBlendFunc
#define glBindBuffer ut99_glBindBuffer
#define glBindTexture ut99_glBindTexture
#define glUniform1f ut99_glUniform1f
#define glUniform1i ut99_glUniform1i
#define glPixelStorei ut99_glPixelStorei
#define glTexParameteri ut99_glTexParameteri
#define glViewport ut99_glViewport
#define glScissor ut99_glScissor
#define glClearColor ut99_glClearColor
#define glColorMask ut99_glColorMask
#define glVertexAttribPointer ut99_glVertexAttribPointer
#define glDrawElements ut99_glDrawElements
#define glBufferData ut99_glBufferData
#define glBufferSubData ut99_glBufferSubData
#define glUniformMatrix4fv ut99_glUniformMatrix4fv
inline void ut99_glCompressedTexImage2D( GLenum target, GLint level, GLenum internal, GLsizei w, GLsizei h, GLint border, GLsizei size, const void* p )
{
	const void* d = UT99GLCopy( p, size );
	UT99GLCmd( [=]{ ::glCompressedTexImage2D( target, level, internal, w, h, border, size, d ); } );
}
#define glCompressedTexImage2D ut99_glCompressedTexImage2D
#define glTexImage2D ut99_glTexImage2D
#define glTexSubImage2D ut99_glTexSubImage2D
