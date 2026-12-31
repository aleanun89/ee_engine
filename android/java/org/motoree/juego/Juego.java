/* SPDX-License-Identifier: GPL-3.0-only */
/* La partida: la ventana es de SDL y todo lo demas, del motor (libmain.so). */
package org.motoree.juego;

import android.content.Context;
import android.net.wifi.WifiManager;
import android.os.Bundle;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.util.ArrayList;
import java.util.List;
import org.libsdl.app.SDLActivity;

public class Juego extends SDLActivity {
	private WifiManager.MulticastLock difusion;

	@Override
	protected String[] getLibraries() {
		return new String[] { "SDL2", "main" };
	}

	/* Los de siempre y, para hacer pruebas, uno por linea en argumentos.txt. */
	@Override
	protected String[] getArguments() {
		List<String> todos = new ArrayList<>();
		File extra = new File(Datos.carpeta(this).getParentFile(), "argumentos.txt");
		String linea;

		todos.add("--menu");
		todos.add(Datos.carpeta(this).getPath());
		if (extra.isFile())
			try (BufferedReader f = new BufferedReader(new InputStreamReader(new FileInputStream(extra), "UTF-8"))) {
				while ((linea = f.readLine()) != null)
					if (!linea.trim().isEmpty())
						todos.add(linea.trim());
			} catch (IOException e) {
				Log.w("motor-ee", "argumentos.txt", e);
			}
		return todos.toArray(new String[0]);
	}

	@Override
	protected void onCreate(Bundle estado) {
		File mia = Datos.carpeta(this).getParentFile();

		if (!Datos.hay(this)) { /* Android ha rehecho esta pantalla y ya no estan */
			startActivity(new android.content.Intent(this, Arranque.class));
			super.onCreate(estado);
			finish();
			return;
		}
		try {
			/* las partidas quedan en motor-ee/partidas, a mano para pasarlas a otro equipo */
			new File(mia, "motor-ee/partidas").mkdirs();
			Os.setenv("XDG_DATA_HOME", mia.getPath(), true);
			Os.setenv("HOME", getFilesDir().getPath(), true);
			/* lo que en un ordenador sale en la consola */
			FileOutputStream registro = new FileOutputStream(new File(mia, "motor.txt"));
			Os.dup2(registro.getFD(), 1);
			Os.dup2(registro.getFD(), 2);
			registro.close();
		} catch (ErrnoException | IOException e) {
			Log.w("motor-ee", "entorno", e);
		}
		super.onCreate(estado);
		/* al usar un teclado, Android aclara lo que tiene el foco: aqui, toda la imagen */
		if (mSurface != null)
			mSurface.setDefaultFocusHighlightEnabled(false);
		/* sin esto, el wifi de muchos moviles tira las preguntas de quien busca partidas */
		WifiManager wifi = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
		if (wifi != null) {
			difusion = wifi.createMulticastLock("motor-ee");
			difusion.setReferenceCounted(false);
			difusion.acquire();
		}
	}

	@Override
	protected void onDestroy() {
		if (difusion != null)
			difusion.release();
		super.onDestroy();
		/* el motor es un programa que empieza y acaba: la proxima vez, desde cero */
		if (isFinishing())
			android.os.Process.killProcess(android.os.Process.myPid());
	}
}
