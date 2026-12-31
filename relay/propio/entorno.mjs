// SPDX-License-Identifier: GPL-3.0-only
// Hace en un solo programa de Node lo que el relay usa de Cloudflare (Durable Objects, WebSocketPair,
// hibernacion, alarmas): asi el mismo relay va en un equipo propio (servidor.mjs) y en las pruebas
// (../pruebas/simulador.mjs). Las salas viven en memoria: al pararlo se acaban.
import { createHash, randomBytes } from 'node:crypto';
import { readFileSync } from 'node:fs';
import http from 'node:http';
import https from 'node:https';

const MAX_MENSAJE = 1 << 20;     // la sala pone los topes de verdad, mucho menores
const MAX_ATASCO = 8 << 20;      // lo que se guarda para quien no lee
const MAX_CUERPO = 8192;         // de una peticion: un codigo son siete letras
const MAX_CONEXIONES = 300;
const MUDO = 330e3;              // el juego habla cada 30 s, pero al cargar se para hasta tres minutos

/* ---- WebSocket del lado del servidor (RFC 6455) ---- */

class Extremo {
	constructor() {
		this.readyState = 1;
		this.cuentas = { mensajes: 0, bytes: 0 };
	}
	serializeAttachment(v) { this.guardado = structuredClone(v); }
	deserializeAttachment() { return this.guardado === undefined ? null : structuredClone(this.guardado); }
	send(d) {
		if (this.readyState !== 1)
			throw new Error('WebSocket cerrado');
		const texto = typeof d === 'string';
		this.alCliente({ texto, d: texto ? Buffer.from(d) : Buffer.from(d.buffer ? new Uint8Array(d.buffer, d.byteOffset, d.byteLength) : d) });
	}
	close(codigo = 1000, motivo = '') {
		if (this.readyState >= 2)
			return;
		this.readyState = 2;
		this.alCliente({ cierra: codigo, motivo });
	}
	// Lo que sale antes de que la conexion este hecha se guarda.
	alCliente(x) { this.sale ? this.sale(x) : (this.pendiente ??= []).push(x); }
}

function trama(op, d, fin = true) {
	const cab = d.length < 126 ? Buffer.from([0, d.length]) : d.length < 65536 ? Buffer.alloc(4) : Buffer.alloc(10);
	if (cab.length === 4) {
		cab[1] = 126;
		cab.writeUInt16BE(d.length, 2);
	} else if (cab.length === 10) {
		cab[1] = 127;
		cab.writeBigUInt64BE(BigInt(d.length), 2);
	}
	cab[0] = (fin ? 0x80 : 0) | op;
	return Buffer.concat([cab, d]);
}

function enchufa(socket, cabeza, clave, ws, opciones, eventos) {
	const acepta = createHash('sha1').update(clave + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
	let entra = cabeza, partes = [], juntos = 0, tipo = 0, acabado = false, cola = Promise.resolve();
	const escribe = (b) => {
		if (!opciones.trocea) {
			if (socket.writableLength > MAX_ATASCO)
				return socket.destroy();
			return socket.writable && socket.write(b);
		}
		// en trozos de tamano cualquiera, algunos de un byte
		cola = cola.then(async () => {
			for (let i = 0; i < b.length && socket.writable;) {
				const n = Math.random() < 0.2 ? 1 : 1 + Math.floor(Math.random() * 1400);
				socket.write(b.subarray(i, i + n));
				i += n;
				if (Math.random() < 0.1)
					await new Promise((r) => setImmediate(r));
			}
		});
	};
	const acaba = (codigo, limpio) => {
		if (acabado)
			return;
		acabado = true;
		ws.readyState = 3;
		eventos.cierra(codigo, limpio);
	};
	socket.setNoDelay(true);
	socket.setTimeout(MUDO, () => socket.destroy());
	ws.corta = () => socket.destroy();
	ws.basura = () => socket.write(randomBytes(400));
	ws.sale = (x) => {
		if (x.cierra) {
			const m = Buffer.from(x.motivo), d = Buffer.alloc(2);
			d.writeUInt16BE(x.cierra);
			escribe(trama(8, Buffer.concat([d, m])));
			// quien no contesta al cierre no se queda para siempre
			setTimeout(() => socket.destroy(), 2000).unref();
			return;
		}
		const op = x.texto ? 1 : 2;
		if (!opciones.trocea || x.d.length < 2)
			return escribe(trama(op, x.d));
		const mitad = 1 + Math.floor(Math.random() * (x.d.length - 1));
		escribe(trama(op, x.d.subarray(0, mitad), false));
		escribe(trama(9, Buffer.from('hola')));
		escribe(trama(0, x.d.subarray(mitad)));
	};
	escribe(Buffer.from('HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n' +
		`Sec-WebSocket-Accept: ${acepta}\r\n\r\n`));
	(ws.pendiente ?? []).forEach(ws.sale);
	const lee = () => {
		for (;;) {
			if (entra.length < 2)
				return;
			const fin = entra[0] & 128, op = entra[0] & 15, corto = entra[1] & 127, a = corto < 126 ? 2 : corto === 126 ? 4 : 10;
			if (entra.length < a + 4)
				return;
			const n = corto < 126 ? corto : corto === 126 ? entra.readUInt16BE(2) : Number(entra.readBigUInt64BE(2));
			if (!(entra[1] & 128) || entra[0] & 0x70 || n > MAX_MENSAJE || ![0, 1, 2, 8, 9, 10].includes(op))
				return socket.destroy();
			if (entra.length < a + 4 + n)
				return;
			const d = Buffer.from(entra.subarray(a + 4, a + 4 + n));
			for (let i = 0; i < n; i++)
				d[i] ^= entra[a + (i & 3)];
			entra = entra.subarray(a + 4 + n);
			if (op === 9) {
				escribe(trama(10, d));
			} else if (op === 8) {
				if (ws.readyState === 1)
					escribe(trama(8, d.subarray(0, 2)));
				acaba(d.length >= 2 ? d.readUInt16BE(0) : 1005, true);
				if (opciones.trocea)
					cola.then(() => socket.end());
				else
					socket.end();
				return;
			} else if (op !== 10) {
				if (op)
					tipo = op;
				partes.push(d);
				juntos += n;
				if (juntos > MAX_MENSAJE || partes.length > 1000)
					return socket.destroy();
				if (!fin)
					continue;
				const todo = Buffer.concat(partes);
				partes = [];
				juntos = 0;
				ws.cuentas.mensajes++;
				ws.cuentas.bytes += todo.length;
				if (!acabado)
					eventos.mensaje(tipo === 1 ? todo.toString() : new Uint8Array(todo).buffer);
			}
		}
	};
	socket.on('data', (d) => {
		entra = Buffer.concat([entra, d]);
		lee();
	});
	socket.on('error', () => {});
	socket.on('close', () => acaba(1006, false));
	lee();
}

/* ---- lo de Cloudflare ---- */

const RespuestaDeNode = globalThis.Response;

function ponGlobales() {
	globalThis.WebSocket = { CONNECTING: 0, OPEN: 1, CLOSING: 2, CLOSED: 3 };
	globalThis.WebSocketPair = class {
		constructor() {
			this[1] = new Extremo();
			this[0] = { mio: this[1] };
		}
	};
	globalThis.WebSocketRequestResponsePair = class {
		constructor(pregunta, contesta) {
			this.pregunta = pregunta;
			this.contesta = contesta;
		}
	};
	// la de node no admite el 101
	globalThis.Response = class extends RespuestaDeNode {
		constructor(cuerpo, o = {}) {
			super(cuerpo, o.status === 101 ? { ...o, status: 200 } : o);
			if (o.status === 101) {
				Object.defineProperty(this, 'status', { value: 101 });
				this.webSocket = o.webSocket;
			}
		}
		static json(d) { return new globalThis.Response(JSON.stringify(d)); }
	};
}

class Objeto {
	constructor(mundo, clase, env) {
		Object.assign(this, { mundo, clase, env, datos: new Map(), sockets: [], cola: Promise.resolve(), enEspera: 0 });
		const yo = this;
		this.ctx = {
			blockConcurrencyWhile: (f) => (yo.listo = f()),
			acceptWebSocket(ws, etiquetas = []) {
				ws.etiquetas = etiquetas;
				ws.objeto = yo;
				yo.sockets.push(ws);
			},
			getWebSockets: (e) => yo.sockets.filter((ws) => ws.readyState < 3 && (!e || ws.etiquetas.includes(e))),
			setWebSocketAutoResponse: (p) => (yo.auto = p),
			getWebSocketAutoResponseTimestamp: (ws) => ws.auto ?? null,
			storage: {
				get: async (k) => structuredClone(yo.datos.get(k)),
				put: async (k, v) => { mundo.cuentas.escrituras++; yo.datos.set(k, structuredClone(v)); },
				deleteAll: async () => yo.datos.clear(),
				setAlarm: async (t) => {
					mundo.cuentas.escrituras++;
					clearTimeout(yo.alarma);
					yo.cuando = t;
					yo.alarma = setTimeout(() => yo.despierta(), Math.max(0, t - Date.now()));
					yo.alarma.unref();
				},
			},
		};
	}
	async instancia() {
		if (!this.vivo || (this.mundo.opciones.hiberna && this.clase.prototype.webSocketMessage)) {
			this.vivo = new this.clase(this.ctx, this.env);
			await this.listo;
		}
		return this.vivo;
	}
	// Uno detras de otro.
	enCola(f) {
		this.enEspera++;
		const r = this.cola.then(f);
		this.cola = r.catch((e) => this.mundo.errores.length < 100 && this.mundo.errores.push(e)).then(() => {
			// una sala que ya no guarda nada ni tiene a nadie se olvida
			if (!--this.enEspera && !this.datos.size && !this.sockets.length && this.mundo.objetos.get(this.nombre) === this) {
				clearTimeout(this.alarma);
				this.mundo.objetos.delete(this.nombre);
			}
		});
		return r;
	}
	despierta() {
		this.mundo.cuentas.peticiones++;
		return this.enCola(async () => (await this.instancia()).alarm());
	}
	fetch(url, init) {
		this.mundo.cuentas.peticiones++;
		return this.enCola(async () => (await this.instancia()).fetch(new Request(url, init)));
	}
	eventos(ws) {
		return {
			mensaje: (d) => {
				this.mundo.cuentas.mensajes++;
				if (this.auto && d === this.auto.pregunta) {
					ws.auto = new Date();
					return ws.readyState === 1 && ws.send(this.auto.contesta);
				}
				this.enCola(async () => (await this.instancia()).webSocketMessage(ws, d)).catch(() => {});
			},
			cierra: (codigo, limpio) => {
				const quita = async () => {
					await (await this.instancia()).webSocketClose(ws, codigo, '', limpio);
					this.sockets = this.sockets.filter((o) => o !== ws);
				};
				this.enCola(quita).catch(() => {});
			},
		};
	}
}

// `pruebas` deja ver las cuentas y estropear conexiones por /_sim: nunca en un relay de verdad.
export async function arranca({ puerto = 0, direccion = '127.0.0.1', variables, trocea = false, hiberna = false, pruebas = false, cert, llave }) {
	ponGlobales();
	const { default: worker, Sala, Registro } = await import('../src/index.js');
	const mundo = { opciones: { trocea, hiberna }, cuentas: { worker: 0, peticiones: 0, mensajes: 0, escrituras: 0 }, errores: [], objetos: new Map() };
	const env = { ...variables };
	const espacio = (clase) => ({
		idFromName: (n) => n,
		get: (id) => {
			const k = clase.name + ' ' + id;
			if (!mundo.objetos.has(k))
				mundo.objetos.set(k, Object.assign(new Objeto(mundo, clase, env), { nombre: k }));
			return mundo.objetos.get(k);
		},
	});
	env.SALAS = espacio(Sala);
	env.REGISTRO = espacio(Registro);
	mundo.env = env;
	mundo.sockets = () => [...mundo.objetos.values()].flatMap((o) => o.sockets);

	const llama = (req, cuerpo) => {
		mundo.cuentas.worker++;
		// como hace Cloudflare: la direccion la pone el, no quien llama. Una IPv4 puede venir vestida de IPv6
		const ip = (mundo.ip ?? req.socket.remoteAddress ?? '').replace(/^::ffff:(?=\d+\.)/i, '');
		const cabeceras = new Headers({ ...req.headers, 'cf-connecting-ip': ip });
		return worker.fetch({
			method: req.method, url: 'https://relay.example' + req.url, headers: cabeceras,
			text: async () => cuerpo?.toString() ?? '',
		}, env);
	};
	const recibe = async (req, res) => {
		const partes = [];
		let n = 0;
		for await (const p of req) {
			if ((n += p.length) > MAX_CUERPO)
				return req.destroy();
			partes.push(p);
		}
		if (pruebas && req.url.startsWith('/_sim')) {
			const [, , que, papel] = req.url.split('/');
			const ws = mundo.sockets().find((o) => o.etiquetas.includes(papel) || (papel === undefined));
			if (que === 'corta' || que === 'basura')
				ws?.[que]();
			res.end(JSON.stringify({
				...mundo.cuentas, errores: mundo.errores.map(String),
				conexiones: mundo.sockets().map((o) => ({ papel: o.deserializeAttachment()?.papel, ...o.cuentas })),
			}) + '\n');
			return;
		}
		const r = await llama(req, Buffer.concat(partes));
		res.writeHead(r.status, Object.fromEntries(r.headers));
		// sin longitud: sale a trozos, como puede hacer Cloudflare
		const texto = await r.text();
		res.write(texto.slice(0, 7));
		res.end(texto.slice(7));
	};
	const atiende = (req, res) => recibe(req, res).catch(() => res.destroy());
	const servidor = cert ? https.createServer({ cert: readFileSync(cert), key: readFileSync(llave) }, atiende) :
		http.createServer(atiende);
	servidor.maxConnections = MAX_CONEXIONES;
	const enchufado = async (req, socket, cabeza) => {
		const r = await llama(req);
		if (r.status !== 101) {
			const t = await r.text();
			socket.end(`HTTP/1.1 ${r.status} No\r\nContent-Length: ${Buffer.byteLength(t)}\r\nConnection: close\r\n\r\n${t}`);
			return;
		}
		const ws = r.webSocket.mio;
		enchufa(socket, cabeza, req.headers['sec-websocket-key'], ws, mundo.opciones, ws.objeto.eventos(ws));
	};
	servidor.on('upgrade', (req, socket, cabeza) => {
		socket.on('error', () => {});
		enchufado(req, socket, cabeza).catch(() => socket.destroy());
	});
	await new Promise((r, mal) => {
		servidor.once('error', mal);
		servidor.listen(puerto, direccion, r);
	});
	mundo.puerto = servidor.address().port;
	mundo.cierra = () => {
		for (const ws of mundo.sockets())
			ws.corta?.();
		servidor.closeAllConnections?.();
		servidor.close();
	};
	return mundo;
}
