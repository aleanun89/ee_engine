/* SPDX-License-Identifier: GPL-3.0-only */
/* Los datos del juego en el aparato: donde estan, si sirven y como se copian. */
package org.motoree.juego;

import android.content.ContentResolver;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

final class Datos {
	interface Avance {
		void va(String texto);
	}

	private static final class Hijo {
		String id, nombre;
		boolean carpeta;
		long tamano;
	}

	private Datos() {
	}

	/* La carpeta en la que el usuario pone su copia. No hace falta ningun permiso para leerla. */
	static File carpeta(Context c) {
		File base = c.getExternalFilesDir(null);

		return new File(base != null ? base : c.getFilesDir(), "juego");
	}

	private static File en(File carpeta, String nombre) {
		File[] hijos = carpeta.listFiles();

		if (hijos != null)
			for (File h : hijos)
				if (h.getName().equalsIgnoreCase(nombre))
					return h;
		return null;
	}

	private static boolean conDatos(File carpeta) {
		File datos = en(carpeta, "data.ssa"), data;

		if (datos == null) {
			data = en(carpeta, "Data");
			datos = data != null ? en(data, "data.ssa") : null;
		}
		return datos != null && datos.isFile() && datos.length() > 0;
	}

	/* Lo mismo que busca el motor: data.ssa ahi, en su Data o en una carpeta por juego. */
	static boolean hay(Context c) {
		File carpeta = carpeta(c);
		File[] hijos = carpeta.listFiles();

		if (conDatos(carpeta))
			return true;
		if (hijos != null)
			for (File h : hijos)
				if (h.isDirectory() && conDatos(h))
					return true;
		return false;
	}

	/* ------------------------------------------ copiar de una carpeta elegida */

	private static List<Hijo> hijos(ContentResolver r, Uri arbol, String id) throws IOException {
		List<Hijo> lista = new ArrayList<>();
		String[] columnas = { DocumentsContract.Document.COLUMN_DOCUMENT_ID,
			DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_MIME_TYPE,
			DocumentsContract.Document.COLUMN_SIZE };

		try (Cursor f = r.query(DocumentsContract.buildChildDocumentsUriUsingTree(arbol, id), columnas,
			null, null, null)) {
			if (f == null)
				throw new IOException("no se puede leer la carpeta");
			while (f.moveToNext()) {
				Hijo h = new Hijo();

				h.id = f.getString(0);
				h.nombre = f.getString(1);
				h.carpeta = DocumentsContract.Document.MIME_TYPE_DIR.equals(f.getString(2));
				h.tamano = f.getLong(3);
				/* el nombre va a ser el de un fichero: que no pueda salirse de la carpeta */
				if (h.nombre != null && !h.nombre.contains("/") && !h.nombre.startsWith("."))
					lista.add(h);
			}
		}
		return lista;
	}

	private static void copia(ContentResolver r, Uri arbol, Hijo h, File carpeta, Avance avance)
			throws IOException {
		File destino = new File(carpeta, h.nombre), parte = new File(carpeta, h.nombre + ".parte");
		byte[] trozo = new byte[1 << 18];
		long hecho = 0, visto = -1;
		int n;

		if (destino.isFile() && h.tamano > 0 && destino.length() == h.tamano)
			return; /* ya esta, de otra vez */
		if (!carpeta.isDirectory() && !carpeta.mkdirs())
			throw new IOException("no se puede crear " + carpeta);
		try (InputStream de = r.openInputStream(DocumentsContract.buildDocumentUriUsingTree(arbol, h.id));
			OutputStream a = new FileOutputStream(parte)) {
			if (de == null)
				throw new IOException("no se puede leer " + h.nombre);
			while ((n = de.read(trozo)) > 0) {
				a.write(trozo, 0, n);
				hecho += n;
				if (hecho >> 20 != visto) {
					visto = hecho >> 20;
					avance.va(h.nombre + ": " + visto + (h.tamano > 0 ? " de " + (h.tamano >> 20) : "") + " MB");
				}
			}
		} catch (IOException | RuntimeException e) {
			parte.delete();
			throw e;
		}
		/* con su nombre solo cuando esta entero */
		if (!parte.renameTo(destino)) {
			parte.delete();
			throw new IOException("no se puede escribir " + destino);
		}
	}

	private static boolean acaba(Hijo h, String fin) {
		return !h.carpeta && h.nombre.toLowerCase(Locale.ROOT).endsWith(fin);
	}

	/* Copia lo que usa el motor de la carpeta Data de un juego: sus datos, campanas y escenarios. */
	private static void copiaJuego(ContentResolver r, Uri arbol, List<Hijo> data, File destino, Avance avance)
			throws IOException {
		Hijo datos = null;

		for (Hijo h : data) {
			boolean campanas = h.carpeta && h.nombre.equalsIgnoreCase("Campaigns");
			boolean sueltos = h.carpeta && h.nombre.equalsIgnoreCase("Scenarios");

			if (acaba(h, "data.ssa") && h.nombre.equalsIgnoreCase("data.ssa"))
				datos = h;
			if (campanas || sueltos)
				for (Hijo m : hijos(r, arbol, h.id))
					if (acaba(m, campanas ? ".ssa" : ".scn"))
						copia(r, arbol, m, new File(destino, campanas ? "Campaigns" : "Scenarios"), avance);
		}
		/* lo ultimo, que es lo que dice que el juego esta */
		copia(r, arbol, datos, destino, avance);
	}

	private static int busca(ContentResolver r, Uri arbol, String id, String nombre, int queda, File raiz,
			Avance avance) throws IOException {
		List<Hijo> aqui = hijos(r, arbol, id);
		int n = 0;

		avance.va(nombre);
		for (Hijo h : aqui)
			if (acaba(h, "data.ssa") && h.nombre.equalsIgnoreCase("data.ssa")) {
				copiaJuego(r, arbol, aqui, new File(raiz, nombre), avance);
				return 1;
			}
		for (Hijo h : aqui) {
			if (!h.carpeta)
				continue;
			if (h.nombre.equalsIgnoreCase("Musica")) {
				for (Hijo m : hijos(r, arbol, h.id))
					if (acaba(m, ".mp3"))
						copia(r, arbol, m, new File(raiz, "Musica"), avance);
			} else if (queda > 0) {
				/* cada juego, en una carpeta con el nombre de la que lleva dentro Data */
				n += busca(r, arbol, h.id, h.nombre.equalsIgnoreCase("Data") ? nombre : h.nombre, queda - 1,
					raiz, avance);
			}
		}
		return n;
	}

	/* Busca los juegos que haya en la carpeta elegida y los copia. Devuelve cuantos. */
	static int importa(Context c, Uri arbol, Avance avance) throws IOException {
		return busca(c.getContentResolver(), arbol, DocumentsContract.getTreeDocumentId(arbol), "Empire Earth",
			3, carpeta(c), avance);
	}
}
