// SPDX-License-Identifier: GPL-3.0-only
// Una sala: un anfitrion y hasta once invitados. Los invitados solo hablan con el anfitrion y es la sala
// la que dice de quien viene cada cosa. No mira lo que pasa por ella. Los WebSocket van con hibernacion:
// este objeto puede desaparecer entre dos mensajes, asi que lo que hace falta esta en cada WebSocket
// (serializeAttachment) o guardado. Los mensajes, en docs/RELAY.md.
import { ajuste, MAX_INVITADOS } from './comun.js';

const DE_LA_SALA = 0;       // canal de los avisos; los demas son el numero del invitado
const A_VARIOS = 255;       // del anfitrion: cuantos, sus numeros y lo que se copia a cada uno
const ENTRA = 1, SALE = 2, CODIGO = 3, PIDE_CODIGO = 4, CIERRA_PUERTA = 5;

const REVISA = 300e3;       // cada cuanto se mira si queda alguien vivo
const CALLADO = 300e3;      // sin preguntar "ee?": es cada 30 s, pero al cargar se para hasta tres minutos

// Por segundo, y lo que se puede juntar. El juego no pasa de 20 mensajes de 48000 o de 2048 bytes.
const TOPES = {
	anfitrion: { mensaje: 65535, mensajes: 30, bytes: 1 << 20, junta: 4 },
	invitado: { mensaje: 4096, mensajes: 30, bytes: 64 << 10, junta: 4 },
};

export class Sala {
	constructor(ctx, env) {
		this.ctx = ctx;
		this.env = env;
		this.cubos = new Map();
		ctx.setWebSocketAutoResponse(new WebSocketRequestResponsePair('ee?', 'ee!'));
		ctx.blockConcurrencyWhile(async () => {
			this.e = await ctx.storage.get('estado') ?? null;
		});
	}

	async alRegistro(que, datos) {
		const r = await this.env.REGISTRO.get(this.env.REGISTRO.idFromName('unico')).fetch('https://registro/' + que, {
			method: 'POST',
			body: JSON.stringify({ sala: this.e.sala, ...datos }),
		});
		return r.ok ? r.json() : null;
	}

	anfitrion() {
		return this.ctx.getWebSockets('0').find((ws) => ws.readyState === WebSocket.OPEN);
	}

	invitados() {
		return this.ctx.getWebSockets('invitado').filter((ws) => ws.readyState === WebSocket.OPEN);
	}

	manda(ws, d) {
		try {
			ws?.send(d);
		} catch {
			// se estaba cerrando: ya llegara su aviso
		}
	}

	avisa(ws, ...bytes) {
		this.manda(ws, new Uint8Array([DE_LA_SALA, bytes.length, 0, ...bytes]));
	}

	async mandaCodigo(ws, datos) {
		const c = await this.alRegistro('codigo', { abierta: true, ...datos });
		if (c?.codigo)
			this.avisa(ws, CODIGO, c.segundos & 255, c.segundos >> 8 & 255, ...new TextEncoder().encode(c.codigo));
		return c;
	}

	// Solo llega aqui lo que ha dejado pasar el Worker, con el token ya comprobado.
	async fetch(request) {
		const sala = request.headers.get('x-ee-sala'), papel = Number(request.headers.get('x-ee-papel'));
		const ahora = Date.now(), no = (estado) => new Response(null, { status: estado });

		if (papel === 0) {
			if (this.e)
				return no(409);
			this.e = { sala, abierta: true, hasta: ahora + ajuste(this.env, 'SALA_HORAS', 12) * 3600e3, usados: [] };
		} else {
			if (!this.e?.abierta || !this.anfitrion())
				return no(404);
			if (this.e.usados.includes(papel))
				return no(409); // cada token, una vez
			if (this.invitados().length >= MAX_INVITADOS)
				return no(503);
			this.e.usados.push(papel);
		}
		const [suyo, mio] = Object.values(new WebSocketPair());
		this.ctx.acceptWebSocket(mio, papel ? ['invitado', String(papel)] : ['0']);
		mio.serializeAttachment({ papel, desde: ahora });
		await this.ctx.storage.put('estado', this.e);
		if (papel) {
			this.avisa(this.anfitrion(), ENTRA, papel);
		} else {
			await this.ctx.storage.setAlarm(ahora + REVISA);
			if (!await this.mandaCodigo(mio, { hasta: this.e.hasta }))
				await this.cierra(1011, 'sin registro');
		}
		return new Response(null, { status: 101, webSocket: suyo });
	}

	// 0 si se pasa. Al despertar se empieza con el cubo lleno: para hibernar hay que callar 10 s.
	cabe(ws, tope, n) {
		const ahora = Date.now();
		let c = this.cubos.get(ws);
		if (!c)
			this.cubos.set(ws, c = { cuando: ahora, mensajes: tope.mensajes * tope.junta, bytes: tope.bytes * tope.junta });
		const s = Math.max(0, ahora - c.cuando) / 1000;
		c.cuando = ahora;
		c.mensajes = Math.min(tope.mensajes * tope.junta, c.mensajes + s * tope.mensajes) - 1;
		c.bytes = Math.min(tope.bytes * tope.junta, c.bytes + s * tope.bytes) - n;
		return c.mensajes >= 0 && c.bytes >= 0;
	}

	async webSocketMessage(ws, mensaje) {
		const { papel } = ws.deserializeAttachment();
		const tope = papel ? TOPES.invitado : TOPES.anfitrion;

		if (ws.readyState !== WebSocket.OPEN || !this.e?.abierta)
			return;
		if (typeof mensaje === 'string')
			return this.echa(ws, papel, 1003, 'solo binario');
		if (mensaje.byteLength > tope.mensaje)
			return this.echa(ws, papel, 1009, 'demasiado largo');
		if (!this.cabe(ws, tope, mensaje.byteLength))
			return this.echa(ws, papel, 1008, 'demasiado deprisa');
		const d = new Uint8Array(mensaje);
		if (papel) {
			const s = new Uint8Array(3 + d.length);
			s.set([papel, d.length & 255, d.length >> 8]);
			s.set(d, 3);
			this.manda(this.anfitrion(), s);
			return;
		}
		// sin esperar a nada entre un trozo y otro: otro mensaje podria adelantarse
		const encargos = [];
		for (let i = 0; i < d.length;) {
			const n = i + 3 <= d.length ? d[i + 1] | d[i + 2] << 8 : -1;
			const trozo = d.subarray(i + 3, i + 3 + n);
			if (n < 1 || trozo.length !== n)
				return this.echa(ws, papel, 1007, 'mensaje mal formado');
			if (d[i] === A_VARIOS) {
				const cuantos = trozo[0];
				if (!cuantos || cuantos > MAX_INVITADOS + 8 || n < cuantos + 2)
					return this.echa(ws, papel, 1007, 'mensaje mal formado');
				for (const quien of new Set(trozo.subarray(1, 1 + cuantos)))
					this.manda(this.ctx.getWebSockets(String(quien))[0], trozo.subarray(1 + cuantos));
			} else if (d[i])
				this.manda(this.ctx.getWebSockets(String(d[i]))[0], trozo);
			else if (!this.pideALaSala(ws, trozo, encargos))
				return this.echa(ws, papel, 1007, 'mensaje mal formado');
			i += 3 + n;
		}
		await Promise.all(encargos);
	}

	pideALaSala(ws, d, encargos) {
		if (d[0] === SALE && d.length === 2 && d[1])
			this.ctx.getWebSockets(String(d[1]))[0]?.close(4000, 'el anfitrion');
		else if (d[0] === PIDE_CODIGO && d.length === 1)
			encargos.push(this.mandaCodigo(ws));
		else if (d[0] === CIERRA_PUERTA && d.length === 1)
			encargos.push(this.alRegistro('codigo', { abierta: false }));
		else
			return false;
		return true;
	}

	async echa(ws, papel, codigo, motivo) {
		try {
			ws.close(codigo, motivo);
		} catch {
			// ya estaba cerrado
		}
		await this.seVa(papel);
	}

	async seVa(papel) {
		if (!papel)
			await this.cierra(4001, 'el anfitrion se ha ido');
		else if (this.e?.abierta)
			this.avisa(this.anfitrion(), SALE, papel);
	}

	async webSocketClose(ws, codigo, motivo, limpio) {
		try {
			ws.close(1000);
		} catch {
			// ya ha contestado el sistema
		}
		this.cubos.delete(ws);
		await this.seVa(ws.deserializeAttachment()?.papel);
	}

	async webSocketError(ws) {
		await this.webSocketClose(ws);
	}

	async cierra(codigo, motivo) {
		if (!this.e?.abierta)
			return;
		this.e.abierta = false;
		for (const ws of this.ctx.getWebSockets())
			try {
				ws.close(codigo, motivo);
			} catch {
				// ya estaba cerrado
			}
		await this.ctx.storage.put('estado', this.e);
		// no se olvida, y no se puede reabrir, mientras quede algun token por caducar
		await this.ctx.storage.setAlarm(Date.now() + ajuste(this.env, 'TOKEN_SEGUNDOS', 120) * 1000 + 60e3);
		await this.alRegistro('cierra');
	}

	async alarm() {
		const ahora = Date.now();

		if (!this.e?.abierta) {
			this.e = null;
			await this.ctx.storage.deleteAll();
			return;
		}
		if (ahora >= this.e.hasta || !this.anfitrion())
			return this.cierra(4002, 'la sala ha caducado');
		for (const ws of this.ctx.getWebSockets()) {
			const a = ws.deserializeAttachment();
			const visto = this.ctx.getWebSocketAutoResponseTimestamp(ws)?.getTime() ?? a.desde;
			if (ahora - visto > CALLADO)
				await this.echa(ws, a.papel, 4003, 'sin senales');
		}
		if (this.e.abierta)
			await this.ctx.storage.setAlarm(ahora + REVISA);
	}
}
