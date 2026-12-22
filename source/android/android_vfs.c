/*
Copyright (C) 2016 SiPlus, Warsow development team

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

// android_vfs.c -- les données du jeu (basewf/) lues directement dans l'APK
//
// L'APK d'une version tout-en-un porte basewf/*.pk3 sans compression : le moteur les lit sur
// place (zip virtuel, qcommon/sys_vfs_zip.c), sans les recopier au premier lancement et sans
// doubler la place qu'elles prennent. Ce que le jeu écrit (config.cfg, captures...) reste dans
// files/basewf, qui passe devant l'APK. Sans données dans l'APK (version de développement,
// tools/deploy.sh), ce fichier ne fait rien.

#include <jni.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "android_sys.h"
#include "../qcommon/sys_vfs_zip.h"

static char sys_vfs_android_apk[PATH_MAX];

/*
* Sys_VFS_Android_FindAPK
*
* Chemin de l'APK de l'application (Context.getPackageCodePath).
*/
static bool Sys_VFS_Android_FindAPK( void )
{
	ANativeActivity *activity;
	JNIEnv *env = NULL;
	jclass cls;
	jmethodID method;
	jstring path;
	const char *utf;
	bool found = false;

	if( sys_vfs_android_apk[0] )
		return true;
	if( !sys_android_app || !sys_android_app->activity )
		return false;

	activity = sys_android_app->activity;
	if( ( *activity->vm )->AttachCurrentThread( activity->vm, &env, NULL ) != JNI_OK )
		return false;

	cls = ( *env )->GetObjectClass( env, activity->clazz );
	method = ( *env )->GetMethodID( env, cls, "getPackageCodePath", "()Ljava/lang/String;" );
	( *env )->DeleteLocalRef( env, cls );
	if( method )
	{
		path = ( jstring )( *env )->CallObjectMethod( env, activity->clazz, method );
		if( path )
		{
			utf = ( *env )->GetStringUTFChars( env, path, NULL );
			if( utf )
			{
				Q_strncpyz( sys_vfs_android_apk, utf, sizeof( sys_vfs_android_apk ) );
				( *env )->ReleaseStringUTFChars( env, path, utf );
				found = sys_vfs_android_apk[0] != '\0';
			}
			( *env )->DeleteLocalRef( env, path );
		}
	}
	if( ( *env )->ExceptionCheck( env ) )
		( *env )->ExceptionClear( env );

	return found;
}

/*
* Sys_Android_APKHasGameData
*
* Vrai si l'APK porte basewf/*.pk3 : lit les noms du répertoire central, sans rien décompresser.
*/
bool Sys_Android_APKHasGameData( void )
{
	FILE *f;
	uint8_t *tail = NULL, header[46];
	char name[512];
	long fileSize, tailSize, i;
	unsigned offsetCentralDir, numFiles, n, skip, nameLen;
	bool found = false;

	if( !Sys_VFS_Android_FindAPK() )
		return false;
	f = fopen( sys_vfs_android_apk, "rb" );
	if( !f )
		return false;

	// fin du répertoire central : dans les 64 Ko de la fin du fichier
	if( fseek( f, 0, SEEK_END ) )
		goto end;
	fileSize = ftell( f );
	tailSize = fileSize < 0x10016 ? fileSize : 0x10016;
	if( tailSize < 22 )
		goto end;
	tail = ( uint8_t * )malloc( tailSize );
	if( !tail )
		goto end;
	if( fseek( f, fileSize - tailSize, SEEK_SET ) || fread( tail, 1, tailSize, f ) != ( size_t )tailSize )
		goto end;
	for( i = tailSize - 22; i >= 0; i-- )
	{
		if( tail[i] == 'P' && tail[i + 1] == 'K' && tail[i + 2] == 5 && tail[i + 3] == 6 )
			break;
	}
	if( i < 0 )
		goto end;

	numFiles = ( unsigned )tail[i + 10] | ( ( unsigned )tail[i + 11] << 8 );
	offsetCentralDir = ( unsigned )tail[i + 16] | ( ( unsigned )tail[i + 17] << 8 ) | ( ( unsigned )tail[i + 18] << 16 ) |
		( ( unsigned )tail[i + 19] << 24 );
	if( fseek( f, offsetCentralDir, SEEK_SET ) )
		goto end;

	for( n = 0; n < numFiles && !found; n++ )
	{
		if( fread( header, 1, sizeof( header ), f ) != sizeof( header ) )
			break;
		nameLen = ( unsigned )header[28] | ( ( unsigned )header[29] << 8 );
		skip = ( ( unsigned )header[30] | ( ( unsigned )header[31] << 8 ) ) + ( ( unsigned )header[32] | ( ( unsigned )header[33] << 8 ) );
		if( nameLen >= sizeof( name ) || fread( name, 1, nameLen, f ) != nameLen )
			break;
		name[nameLen] = '\0';
		if( nameLen > 11 && !Q_strnicmp( name, "basewf/", 7 ) && !Q_stricmp( name + nameLen - 4, ".pk3" ) )
			found = true;
		if( fseek( f, skip, SEEK_CUR ) )
			break;
	}

end:
	if( tail )
		free( tail );
	fclose( f );
	return found;
}

void Sys_VFS_Init( void )
{
	const char *vfsNames[1];

	if( !Sys_Android_APKHasGameData() )
		return;

	vfsNames[0] = sys_vfs_android_apk;
	Com_Printf( "Game data in the APK: %s\n", sys_vfs_android_apk );
	Sys_VFS_Zip_Init( 1, vfsNames );
}

void Sys_VFS_TouchGamePath( const char *gamedir, bool initial )
{
}

char **Sys_VFS_ListFiles( const char *pattern, const char *prependBasePath, int *numFiles, bool listFiles, bool listDirs )
{
	return Sys_VFS_Zip_ListFiles( pattern, prependBasePath, numFiles, listFiles, listDirs );
}

void *Sys_VFS_FindFile( const char *filename )
{
	return Sys_VFS_Zip_FindFile( filename );
}

const char *Sys_VFS_VFSName( void *handle )
{
	return Sys_VFS_Zip_VFSName( handle );
}

unsigned Sys_VFS_FileOffset( void *handle )
{
	return Sys_VFS_Zip_FileOffset( handle );
}

unsigned Sys_VFS_FileSize( void *handle )
{
	return Sys_VFS_Zip_FileSize( handle );
}

void Sys_VFS_Shutdown( void )
{
	Sys_VFS_Zip_Shutdown();
}
