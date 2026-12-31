/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo primero que se abre: si estan los datos del juego pasa a jugar, y si no, dice que falta. */
package org.motoree.juego;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.File;

public class Arranque extends Activity {
	private static final int ELIGE = 1;
	private static volatile boolean copiando; /* sigue aunque se vuelva a crear la pantalla */
	private static volatile Arranque visible;
	private static String nota = "";
	private TextView aviso;
	private Button elige, comprueba;

	@Override
	protected void onCreate(Bundle estado) {
		super.onCreate(estado);
		visible = this;
		if (!copiando && Datos.hay(this)) {
			juega();
			return;
		}
		/* que exista ya, para que se vea al conectar el movil al ordenador */
		Datos.carpeta(this).mkdirs();
		monta();
	}

	@Override
	protected void onDestroy() {
		if (visible == this)
			visible = null;
		super.onDestroy();
	}

	private void juega() {
		startActivity(new Intent(this, Juego.class));
		finish();
	}

	private int dp(int v) {
		return Math.round(v * getResources().getDisplayMetrics().density);
	}

	private TextView texto(LinearLayout en, String que, int tamano, int color) {
		TextView t = new TextView(this);

		t.setText(que);
		t.setTextSize(tamano);
		t.setTextColor(color);
		t.setPadding(0, 0, 0, dp(10));
		en.addView(t);
		return t;
	}

	private Button boton(LinearLayout en, String que, View.OnClickListener hace) {
		Button b = new Button(this);
		LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, dp(56), 1.0f);

		p.setMargins(dp(4), 0, dp(4), 0);
		b.setText(que);
		b.setAllCaps(false);
		b.setTextSize(16);
		b.setOnClickListener(hace);
		en.addView(b, p);
		return b;
	}

	private void monta() {
		LinearLayout todo = new LinearLayout(this), botones = new LinearLayout(this);
		ScrollView marco = new ScrollView(this);
		File carpeta = Datos.carpeta(this);

		todo.setOrientation(LinearLayout.VERTICAL);
		todo.setPadding(dp(32), dp(16), dp(32), dp(16));
		texto(todo, "Faltan los datos de Empire Earth", 24, 0xfff5b84b);
		texto(todo, "Este motor es libre, pero necesita los datos de tu propia copia del juego. No los lleva dentro.",
			16, 0xffeef2f7);
		texto(todo, "1. Copia al m\u00f3vil la carpeta \u00abEmpire Earth\u00bb de tu ordenador (por ejemplo, a Descargas). "
			+ "Si tienes The Art of Conquest, copia tambi\u00e9n la suya, las dos dentro de otra carpeta.\n"
			+ "2. Pulsa \u00abElegir la carpeta\u00bb y se\u00f1\u00e1lala. Android no deja elegir Descargas entera: tiene que ser una de dentro.\n"
			+ "Solo se copia lo que hace falta: Data/data.ssa, los .ssa de Data/Campaigns y los .scn de "
			+ "Data/Scenarios. Ocupa unos 460 MB; luego puedes borrar la que copiaste.", 15, 0xffd5dbe5);
		texto(todo, "Tambi\u00e9n puedes dejar esas carpetas, por cable, directamente en:\n" + carpeta.getPath(), 14, 0xffaab4c3);
		botones.setOrientation(LinearLayout.HORIZONTAL);
		botones.setGravity(Gravity.CENTER);
		elige = boton(botones, "Elegir la carpeta", v -> eligeCarpeta());
		comprueba = boton(botones, "Volver a comprobar", v -> vuelveAMirar());
		todo.addView(botones);
		aviso = texto(todo, nota, 16, 0xfff5b84b);
		aviso.setPadding(0, dp(12), 0, 0);
		marco.setBackgroundColor(0xff10151e);
		marco.setFillViewport(true);
		marco.addView(todo);
		setContentView(marco);
		activa();
	}

	private void activa() {
		elige.setEnabled(!copiando);
		comprueba.setEnabled(!copiando);
		if (copiando)
			getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
		else
			getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
	}

	private void vuelveAMirar() {
		if (Datos.hay(this))
			juega();
		else
			di("Todav\u00eda no hay ning\u00fan data.ssa en esa carpeta.");
	}

	private void eligeCarpeta() {
		try {
			startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), ELIGE);
		} catch (ActivityNotFoundException e) {
			di("Este aparato no tiene con qu\u00e9 elegir carpetas: c\u00f3piala por cable.");
		}
	}

	private static void di(final String que) {
		final Arranque a = visible;

		nota = que;
		if (a != null)
			a.runOnUiThread(() -> {
				if (a.aviso != null)
					a.aviso.setText(que);
			});
	}

	@Override
	protected void onActivityResult(int cual, int resultado, Intent datos) {
		final Uri arbol = datos != null ? datos.getData() : null;

		if (cual != ELIGE || resultado != RESULT_OK || arbol == null || copiando)
			return;
		copiando = true;
		activa();
		di("Buscando el juego...");
		final android.content.Context c = getApplicationContext();
		new Thread(() -> {
			String fin;

			try {
				int n = Datos.importa(c, arbol, que -> di("Copiando " + que));

				fin = n > 0 ? "" : "En esa carpeta no hay ning\u00fan data.ssa de Empire Earth.";
			} catch (Exception e) {
				fin = "No se ha podido copiar: " + e.getMessage();
			}
			copiando = false;
			di(fin);
			final Arranque a = visible;
			final boolean bien = fin.isEmpty();
			if (a != null)
				a.runOnUiThread(() -> {
					a.activa();
					if (bien)
						a.vuelveAMirar();
				});
		}, "copia").start();
	}
}
