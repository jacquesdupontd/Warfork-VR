/*
Copyright (C) 2015 SiPlus, Chasseur de bots

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

// android_input.c -- les entrées viennent des manettes OpenXR (source/client/vr),
// le texte du clavier système du Quest (WarforkActivity.java)

#include "../client/client.h"
#include "../client/vr/vr_client.h"
#ifdef __ANDROID__
#include "android_sys.h"

#include <jni.h>
#include <pthread.h>

// Le texte arrive sur le fil d'interface de Java et est remis au moteur sur le sien.
#define KB_QUEUE		256
#define KB_BACKSPACE	1	// mêmes valeurs que dans WarforkActivity.java
#define KB_ENTER		2

static struct {
	int code;
	bool key;
} kbQueue[KB_QUEUE];
static unsigned int kbHead, kbTail;
static pthread_mutex_t kbMutex = PTHREAD_MUTEX_INITIALIZER;

static void KB_Push( int code, bool key ) {
	pthread_mutex_lock( &kbMutex );
	if( kbHead - kbTail < KB_QUEUE ) {
		kbQueue[kbHead % KB_QUEUE].code = code;
		kbQueue[kbHead % KB_QUEUE].key = key;
		kbHead++;
	}
	pthread_mutex_unlock( &kbMutex );
}

JNIEXPORT void JNICALL Java_io_port0r_warforkvr_WarforkActivity_nativeText( JNIEnv *env, jclass cls, jint codepoint ) {
	KB_Push( codepoint, false );
}

JNIEXPORT void JNICALL Java_io_port0r_warforkvr_WarforkActivity_nativeKey( JNIEnv *env, jclass cls, jint key ) {
	KB_Push( key, true );
}

static void KB_Deliver( void ) {
	for( ;; ) {
		int code;
		bool key;

		pthread_mutex_lock( &kbMutex );
		if( kbTail == kbHead ) {
			pthread_mutex_unlock( &kbMutex );
			return;
		}
		code = kbQueue[kbTail % KB_QUEUE].code;
		key = kbQueue[kbTail % KB_QUEUE].key;
		kbTail++;
		pthread_mutex_unlock( &kbMutex );

		if( key ) {
			const int k = code == KB_BACKSPACE ? K_BACKSPACE : K_ENTER;
			Key_Event( k, true, Sys_Milliseconds() );
			Key_Event( k, false, Sys_Milliseconds() );
		} else if( code >= 32 && code <= 0xFFFF ) {
			Key_CharEvent( -1, ( wchar_t )code );
		}
	}
}

// clavier système du Quest, affiché par-dessus le jeu (oculus.software.overlay_keyboard)
void IN_ShowSoftKeyboard( bool show ) {
	ANativeActivity *activity = sys_android_app->activity;
	JNIEnv *env = NULL;

	if( ( *activity->vm )->AttachCurrentThread( activity->vm, &env, NULL ) != JNI_OK ) {
		return;
	}

	jclass cls = ( *env )->GetObjectClass( env, activity->clazz );
	jmethodID method = ( *env )->GetMethodID( env, cls, "showKeyboard", "(Z)V" );
	if( method ) {
		( *env )->CallVoidMethod( env, activity->clazz, method, show ? JNI_TRUE : JNI_FALSE );
	}
	if( ( *env )->ExceptionCheck( env ) ) {
		( *env )->ExceptionClear( env );
	}
	( *env )->DeleteLocalRef( env, cls );
}

#else

// version Mac (casque simulé) : pas de clavier système
static void KB_Deliver( void ) {
}

void IN_ShowSoftKeyboard( bool show ) {
}

#endif

cvar_t *in_grabinconsole;

void IN_Init( void ) {
	in_grabinconsole = Cvar_Get( "in_grabinconsole", "0", CVAR_ARCHIVE );
}

void IN_Shutdown( void ) {
}

void IN_Restart( void ) {
	IN_Shutdown();
	IN_Init();
}

void IN_Commands( void ) {
	VR_Commands();
	KB_Deliver();
}

void IN_MouseMove( usercmd_t *cmd ) {
	VR_ApplyTurn( cl.viewangles, cls.realframetime );
}

void IN_GetThumbsticks( vec4_t sticks ) {
	if( !VR_GetThumbsticks( sticks ) ) {
		Vector4Set( sticks, 0.0f, 0.0f, 0.0f, 0.0f );
	}
}

void IN_Frame( void ) {
}

unsigned int IN_SupportedDevices( void ) {
	return IN_DEVICE_JOYSTICK;
}

void IN_GetInputLanguage( char *dest, size_t size ) {
	if( size ) {
		dest[0] = '\0';
	}
}

void IN_IME_Enable( bool enable ) {
}

size_t IN_IME_GetComposition( char *str, size_t strSize, size_t *cursorPos, size_t *convStart, size_t *convLen ) {
	if( str && strSize ) {
		str[0] = '\0';
	}
	if( cursorPos ) {
		*cursorPos = 0;
	}
	if( convStart ) {
		*convStart = 0;
	}
	if( convLen ) {
		*convLen = 0;
	}
	return 0;
}

unsigned int IN_IME_GetCandidates( char * const *cands, size_t candSize, unsigned int maxCands, int *selected, int *firstKey ) {
	if( selected ) {
		*selected = -1;
	}
	if( firstKey ) {
		*firstKey = 1;
	}
	return 0;
}
