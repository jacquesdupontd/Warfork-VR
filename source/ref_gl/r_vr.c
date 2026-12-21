/*
 * Warfork VR - cibles de rendu OpenXR.
 *
 * Le framebuffer "0" du moteur est redirigé (RFB_SetDefaultTarget) vers l'oeil en cours ou vers la
 * couche HUD : portails, cinématiques et restaurations de FBO suivent sans retouche.
 * Trois FBO fixes (deux yeux, HUD) ; la texture de swapchain est rattachée à chaque image, ce qui évite
 * tout cache périmé quand le client recrée ses swapchains.
 */

#include "r_local.h"

#ifdef __ANDROID__

#include "../egl/egl_glw.h"
#include "../vr/vr_shared.h"

#define R_VR_FRAMEBUFFER_SRGB 0x8DB9 // GL_FRAMEBUFFER_SRGB_EXT
#define R_VR_MAX_SAMPLES 0x8D57      // GL_MAX_SAMPLES_EXT

typedef struct {
	GLuint fbo, depth;
	int width, height, samples;
} r_vrtarget_t;

static struct {
	bool havePending;
	vr_targets_t pending, targets;
	bool active, hudBound, worldRendered;
	r_vrtarget_t eye[2], hud;

	bool extensionsChecked, srgbControl;
	int maxSamples;
	PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC renderbufferStorageMS;
	PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC framebufferTextureMS;
} vr;

static void R_VR_CheckExtensions( void ) {
	const char *ext = glConfig.extensionsString;

	vr.extensionsChecked = true;
	vr.srgbControl = strstr( ext, "GL_EXT_sRGB_write_control" ) != NULL;
	vr.maxSamples = 1;

	if( strstr( ext, "GL_EXT_multisampled_render_to_texture" ) ) {
		vr.renderbufferStorageMS = (PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC)qeglGetProcAddress( "glRenderbufferStorageMultisampleEXT" );
		vr.framebufferTextureMS = (PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC)qeglGetProcAddress( "glFramebufferTexture2DMultisampleEXT" );
		if( vr.renderbufferStorageMS && vr.framebufferTextureMS ) {
			qglGetIntegerv( R_VR_MAX_SAMPLES, &vr.maxSamples );
		}
	}

	Com_Printf( "VR: MSAA max %i, sRGB write control %s\n", vr.maxSamples, vr.srgbControl ? "yes" : "no" );
}

/*
* Rattache la texture de swapchain au FBO de la cible et le désigne comme framebuffer par défaut.
*/
static void R_VR_Bind( r_vrtarget_t *t, GLuint color, int width, int height, int samples ) {
	bool resized;

	if( !t->fbo ) {
		qglGenFramebuffersEXT( 1, &t->fbo );
		qglGenRenderbuffersEXT( 1, &t->depth );
		t->width = 0;
	}
	resized = t->width != width || t->height != height || t->samples != samples;

	qglBindFramebufferEXT( GL_FRAMEBUFFER, t->fbo );

	if( resized ) {
		qglBindRenderbufferEXT( GL_RENDERBUFFER, t->depth );
		if( samples > 1 ) {
			vr.renderbufferStorageMS( GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, width, height );
		} else {
			qglRenderbufferStorageEXT( GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height );
		}
		qglBindRenderbufferEXT( GL_RENDERBUFFER, 0 );
		qglFramebufferRenderbufferEXT( GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, t->depth );
		qglFramebufferRenderbufferEXT( GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, t->depth );
	}

	if( samples > 1 ) {
		vr.framebufferTextureMS( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0, samples );
	} else {
		qglFramebufferTexture2DEXT( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0 );
	}

	if( resized ) {
		GLenum status = qglCheckFramebufferStatusEXT( GL_FRAMEBUFFER );
		if( status != GL_FRAMEBUFFER_COMPLETE ) {
			Com_Printf( S_COLOR_RED "VR: framebuffer %ix%i x%i incomplete (0x%x)\n", width, height, samples, status );
		}
		t->width = width;
		t->height = height;
		t->samples = samples;
	}

	RFB_SetDefaultTarget( t->fbo, width, height );

	Vector4Set( rn.viewport, 0, 0, width, height );
	Vector4Set( rn.scissor, 0, 0, width, height );
	R_BindFrameBufferObject( 0 );
}

static void R_VR_DiscardDepth( void ) {
	static const GLenum attachments[] = { GL_DEPTH_STENCIL_ATTACHMENT };

	// évite la recopie profondeur/stencil des tuiles vers la mémoire
	if( qglInvalidateFramebuffer ) {
		qglInvalidateFramebuffer( GL_FRAMEBUFFER, 1, attachments );
	}
}

bool R_VR_Active( void ) {
	return vr.active;
}

bool R_VR_IsHudTarget( void ) {
	return vr.hudBound;
}

void R_VR_EyeSize( int *width, int *height ) {
	*width = vr.targets.width;
	*height = vr.targets.height;
}

void R_VR_BindEye( int eye ) {
	int samples = min( vr.targets.msaaSamples, vr.maxSamples );

	vr.hudBound = false;
	R_VR_Bind( &vr.eye[eye], vr.targets.eyeColorTex[eye], vr.targets.width, vr.targets.height, max( samples, 1 ) );
	RB_Clear( GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT, 0, 0, 0, 1 );
}

void R_VR_EndEye( void ) {
	R_VR_DiscardDepth();
}

void R_VR_BindHud( void ) {
	vr.hudBound = true;
	R_VR_Bind( &vr.hud, vr.targets.hudColorTex, vr.targets.hudWidth, vr.targets.hudHeight, 1 );
}

void R_VR_MarkWorldRendered( void ) {
	vr.worldRendered = true;
}

void R_VR_BeginFrame( void ) {
	vr.worldRendered = false;
	vr.active = vr.havePending && vr.pending.eyeColorTex[0] && vr.pending.eyeColorTex[1] && vr.pending.hudColorTex;
	if( !vr.active ) {
		return;
	}
	vr.targets = vr.pending;

	if( !vr.extensionsChecked ) {
		R_VR_CheckExtensions();
	}

	// le moteur écrit déjà en gamma : pas de conversion à l'écriture dans les images sRGB
	if( vr.srgbControl ) {
		qglDisable( R_VR_FRAMEBUFFER_SRGB );
	}

	R_VR_BindHud();
	RB_Clear( GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT, 0, 0, 0, 0 );
}

void R_VR_EndFrame( void ) {
	if( !vr.active ) {
		return;
	}

	R_VR_DiscardDepth();

	vr.active = false;
	vr.hudBound = false;
	RFB_SetDefaultTarget( 0, 0, 0 );
	R_BindFrameBufferObject( 0 );

	// les images doivent partir au GPU avant xrReleaseSwapchainImage
	qglFlush();
}

static void R_VR_DeleteTarget( r_vrtarget_t *t ) {
	if( t->fbo ) {
		qglDeleteFramebuffersEXT( 1, &t->fbo );
		qglDeleteRenderbuffersEXT( 1, &t->depth );
	}
}

void R_VR_Shutdown( void ) {
	R_VR_DeleteTarget( &vr.eye[0] );
	R_VR_DeleteTarget( &vr.eye[1] );
	R_VR_DeleteTarget( &vr.hud );
	RFB_SetDefaultTarget( 0, 0, 0 );
	memset( &vr, 0, sizeof( vr ) );
}

//=======================================================================
// API publique (ref_mod.h)

void RF_VR_GetEGL( void **display, void **config, void **context ) {
	*display = (void *)glw_state.display;
	*config = (void *)glw_state.config;
	*context = (void *)glw_state.context;
}

void RF_VR_SetTargets( const vr_targets_t *t ) {
	vr.havePending = t != NULL;
	if( t ) {
		vr.pending = *t;
	}
}

bool RF_VR_WorldRendered( void ) {
	return vr.worldRendered;
}

#endif // __ANDROID__
