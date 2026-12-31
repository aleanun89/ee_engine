// SPDX-License-Identifier: GPL-3.0-only
// Que salas hay, con que codigo se entra en cada una y cuantas veces lo ha intentado cada cual. Solo
// hay uno: asi los topes son de verdad y no de cada centro de datos.
import { ajuste, codigoBonito, codigoNuevo, MAX_CANJES } from './comun.js';

const VENTANA = 600e3;          // en la que se cuentan los intentos
const FALLOS = 10;              // de cada direccion
const FALLOS_TODOS = 300;       // de todas: probar a ciegas desde muchas no sirve
const SALAS_POR_IP = 10;
const CANJES_POR_IP = 60;
const MAX_CUENTAS = 1000;
const SIN_ANFITRION = 120e3;    // para que se conecte quien ha abierto la sala
const RENUEVA_ANTES = 60e3;     // un codigo al que le queda mas no se cambia

export class Registro {
	constructor(ctx, env) {
		this.ctx = ctx;
		this.env = env;
		ctx.blockConcurrencyWhile(async () => {
			this.e = await ctx.storage.get('estado') ?? { salas: {}, cuentas: {}, fallos: 0, desde: 0 };
		});
	}

	guarda() {
		return this.ctx.storage.put('estado', this.e);
	}

	limpia(ahora) {
		const e = this.e;
		for (const [id, s] of Object.entries(e.salas))
			if (s.hasta <= ahora)
				delete e.salas[id];
		if (ahora - e.desde >= VENTANA) {
			e.desde = ahora;
			e.fallos = 0;
			e.cuentas = {};
		}
	}

	cuenta(ip) {
		const c = this.e.cuentas;
		if (!c[ip] && Object.keys(c).length >= MAX_CUENTAS)
			return null;
		return c[ip] ??= { fallos: 0, salas: 0, canjes: 0 };
	}

	ponCodigo(s, ahora) {
		do
			s.codigo = codigoNuevo();
		while (Object.values(this.e.salas).some((o) => o !== s && o.codigo === s.codigo));
		s.caduca = ahora + ajuste(this.env, 'CODIGO_SEGUNDOS', 900) * 1000;
	}

	async abre({ sala, ip }, ahora) {
		const c = this.cuenta(ip);
		if (!c || c.salas >= SALAS_POR_IP)
			return 429;
		if (Object.keys(this.e.salas).length >= ajuste(this.env, 'MAX_SALAS', 10))
			return 503;
		c.salas++;
		this.e.salas[sala] = { codigo: '', caduca: 0, hasta: ahora + SIN_ANFITRION, canjes: 0 };
		await this.guarda();
		return {};
	}

	async canjea({ codigo, ip }, ahora) {
		const c = this.cuenta(ip);
		if (!c || c.fallos >= FALLOS || c.canjes >= CANJES_POR_IP || this.e.fallos >= FALLOS_TODOS)
			return 429;
		const [id, s] = Object.entries(this.e.salas).find(([, o]) => o.codigo === codigo && o.caduca > ahora) ?? [];
		if (!s || s.canjes >= MAX_CANJES) {
			c.fallos++;
			this.e.fallos++;
			await this.guarda();
			return 404;
		}
		c.canjes++;
		const papel = ++s.canjes; // no se repite: con el no se puede pasar por otro
		await this.guarda();
		return { sala: id, papel };
	}

	// De la sala: su anfitrion esta conectado y necesita un codigo, o ya no quiere que entre nadie.
	async codigo({ sala, abierta, hasta }, ahora) {
		const s = this.e.salas[sala];
		if (!s)
			return 404;
		if (hasta)
			s.hasta = hasta;
		if (!abierta)
			s.codigo = '';
		else if (!s.codigo || s.caduca - ahora < RENUEVA_ANTES)
			this.ponCodigo(s, ahora);
		await this.guarda();
		return { codigo: s.codigo && codigoBonito(s.codigo), segundos: Math.max(0, Math.floor((s.caduca - ahora) / 1000)) };
	}

	async cierra({ sala }) {
		if (this.e.salas[sala]) {
			delete this.e.salas[sala];
			await this.guarda();
		}
		return {};
	}

	async fetch(request) {
		const que = new URL(request.url).pathname.slice(1), ahora = Date.now();
		const datos = await request.json();
		if (!['abre', 'canjea', 'codigo', 'cierra'].includes(que))
			return new Response(null, { status: 404 });
		this.limpia(ahora);
		const r = await this[que](datos, ahora);
		return typeof r === 'number' ? new Response(null, { status: r }) : Response.json(r);
	}
}
