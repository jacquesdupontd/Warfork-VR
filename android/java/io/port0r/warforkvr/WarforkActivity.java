package io.port0r.warforkvr;

import android.app.NativeActivity;
import android.content.Context;
import android.os.Bundle;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;

/**
 * NativeActivity n'a aucune vue capable de recevoir du texte : le clavier système du Quest ne
 * pourrait rien lui envoyer. Cette sous-classe ajoute une vue invisible qui sert de cible au
 * clavier et remet chaque caractère au moteur (source/android/android_input.c).
 */
public class WarforkActivity extends NativeActivity {
	static {
		System.loadLibrary( "warfork" );
	}

	// mêmes valeurs que dans android_input.c
	private static final int KEY_BACKSPACE = 1;
	private static final int KEY_ENTER = 2;

	private static native void nativeText( int codepoint );
	private static native void nativeKey( int key );

	private View sink;
	@Override
	protected void onCreate( Bundle savedInstanceState ) {
		super.onCreate( savedInstanceState );
		sink = new KeyboardSink( this );
		addContentView( sink, new ViewGroup.LayoutParams( 1, 1 ) );
	}

	/** Appelée par le moteur, depuis son propre fil. */
	public void showKeyboard( final boolean show ) {
		runOnUiThread( new Runnable() {
			@Override
			public void run() {
				InputMethodManager imm = (InputMethodManager)getSystemService( Context.INPUT_METHOD_SERVICE );
				if( show ) {
					sink.requestFocus();
					imm.restartInput( sink );
					imm.showSoftInput( sink, 0 );
				} else {
					imm.hideSoftInputFromWindow( sink.getWindowToken(), 0 );
				}
			}
		} );
	}

	private static void send( CharSequence text ) {
		for( int i = 0; i < text.length(); ) {
			int c = Character.codePointAt( text, i );
			if( c == '\n' ) {
				nativeKey( KEY_ENTER );
			} else {
				nativeText( c );
			}
			i += Character.charCount( c );
		}
	}

	private static void erase( int count ) {
		for( int i = 0; i < count; i++ ) {
			nativeKey( KEY_BACKSPACE );
		}
	}

	private final class KeyboardSink extends View {
		KeyboardSink( Context context ) {
			super( context );
			setFocusable( true );
			setFocusableInTouchMode( true );
		}

		@Override
		public boolean onCheckIsTextEditor() {
			return true;
		}

		@Override
		public InputConnection onCreateInputConnection( EditorInfo out ) {
			// ni suggestions ni correction : chaque frappe arrive telle quelle
			out.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD
				| InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
			out.imeOptions = EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI
				| EditorInfo.IME_FLAG_NO_FULLSCREEN;

			return new BaseInputConnection( this, false ) {
				// caractères déjà envoyés d'un mot en cours de composition
				private int composing;

				@Override
				public boolean commitText( CharSequence text, int newCursorPosition ) {
					erase( composing );
					send( text );
					composing = 0;
					return true;
				}

				@Override
				public boolean setComposingText( CharSequence text, int newCursorPosition ) {
					erase( composing );
					send( text );
					composing = Character.codePointCount( text, 0, text.length() );
					return true;
				}

				@Override
				public boolean finishComposingText() {
					composing = 0;
					return true;
				}

				@Override
				public boolean deleteSurroundingText( int beforeLength, int afterLength ) {
					erase( beforeLength );
					return true;
				}

				// Pendant que le clavier est ouvert, notre fenêtre n'a plus le focus : une touche envoyée
				// par la voie normale serait jetée par Android avant d'arriver à la vue.
				@Override
				public boolean sendKeyEvent( KeyEvent event ) {
					if( event.getAction() == KeyEvent.ACTION_DOWN ) {
						KeyboardSink.this.onKeyDown( event.getKeyCode(), event );
					}
					return true;
				}

				@Override
				public boolean performEditorAction( int actionCode ) {
					nativeKey( KEY_ENTER );
					showKeyboard( false );
					return true;
				}
			};
		}

		@Override
		public boolean onKeyDown( int keyCode, KeyEvent event ) {
			if( keyCode == KeyEvent.KEYCODE_DEL ) {
				nativeKey( KEY_BACKSPACE );
				return true;
			}
			if( keyCode == KeyEvent.KEYCODE_ENTER || keyCode == KeyEvent.KEYCODE_NUMPAD_ENTER ) {
				nativeKey( KEY_ENTER );
				showKeyboard( false );
				return true;
			}
			int c = event.getUnicodeChar();
			if( c >= 32 ) {
				nativeText( c );
				return true;
			}
			return super.onKeyDown( keyCode, event );
		}
	}
}
