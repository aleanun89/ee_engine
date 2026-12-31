// SPDX-License-Identifier: GPL-3.0-only
// Codigos, tokens y numeros de la configuracion.

// Sin 0/O, 1/I ni L.
export const LETRAS = '23456789ABCDEFGHJKMNPQRSTUVWXYZ';
export const LARGO_CODIGO = 6;
export const MAX_INVITADOS = 11; // doce jugadores con el anfitrion
export const MAX_CANJES = 200;   // en toda la vida de una sala; cabe en el byte del canal

export function ajuste(env, nombre, normal) {
	const v = Number(env[nombre]);
	return Number.isFinite(v) && v > 0 ? v : normal;
}

// Seis letras de 31: 887 millones. Los bytes que no reparten igual se tiran.
export function codigoNuevo() {
	const tope = 256 - 256 % LETRAS.length;
	let codigo = '';
	while (codigo.length < LARGO_CODIGO)
		for (const b of crypto.getRandomValues(new Uint8Array(16)))
			if (b < tope && codigo.length < LARGO_CODIGO)
				codigo += LETRAS[b % LETRAS.length];
	return codigo;
}

export function codigoBonito(codigo) {
	return codigo.slice(0, 4) + '-' + codigo.slice(4);
}

// Lo que ha escrito alguien, o null si no puede ser un codigo.
export function codigoLimpio(texto) {
	const c = String(texto).toUpperCase().replace(/[\s-]/g, '');
	return c.length === LARGO_CODIGO && [...c].every((x) => LETRAS.includes(x)) ? c : null;
}

export function hexAlAzar(bytes) {
	return [...crypto.getRandomValues(new Uint8Array(bytes))]
		.map((b) => b.toString(16).padStart(2, '0')).join('');
}

const texto = new TextEncoder();

function aBase64url(bytes) {
	return btoa(String.fromCharCode(...bytes)).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}

function deBase64url(s) {
	return Uint8Array.from(atob(s.replace(/-/g, '+').replace(/_/g, '/')), (c) => c.charCodeAt(0));
}

export function hayLlave(env) {
	return typeof env.LLAVE_TOKENS === 'string' && env.LLAVE_TOKENS.length >= 32;
}

function llave(env, usos) {
	return crypto.subtle.importKey('raw', texto.encode(env.LLAVE_TOKENS),
		{ name: 'HMAC', hash: 'SHA-256' }, false, usos);
}

// Un token vale para una sala, un papel (0, el anfitrion; si no, el numero de invitado) y un rato.
export async function firmaToken(env, sala, papel, caduca) {
	const cuerpo = `1.${sala}.${papel}.${caduca}`;
	const firma = await crypto.subtle.sign('HMAC', await llave(env, ['sign']), texto.encode('token ' + cuerpo));
	return cuerpo + '.' + aBase64url(new Uint8Array(firma));
}

// { sala, papel }, o null si no es bueno.
export async function leeToken(env, token, ahora) {
	const m = /^(1\.([0-9a-f]{32})\.(\d{1,3})\.(\d{1,15}))\.([A-Za-z0-9_-]{43})$/.exec(token);
	if (!m)
		return null;
	// verify compara en tiempo constante
	if (!await crypto.subtle.verify('HMAC', await llave(env, ['verify']), deBase64url(m[5]),
		texto.encode('token ' + m[1])))
		return null;
	return Number(m[4]) > ahora ? { sala: m[2], papel: Number(m[3]) } : null;
}

// Para contar intentos sin guardar la direccion. De IPv6 cuenta la red, no el equipo.
export async function huellaDeIp(env, ip) {
	if (ip.includes(':')) {
		const [antes, despues] = ip.toLowerCase().split('::');
		const a = antes ? antes.split(':') : [], b = despues ? despues.split(':') : [];
		const todos = ip.includes('::') ? [...a, ...Array(Math.max(0, 8 - a.length - b.length)).fill('0'), ...b] : a;
		ip = todos.slice(0, 4).map((x) => x.replace(/^0+(?=.)/, '')).join(':');
	}
	const f = await crypto.subtle.sign('HMAC', await llave(env, ['sign']), texto.encode('ip ' + ip));
	return aBase64url(new Uint8Array(f).slice(0, 12));
}

export function respuesta(estado, cuerpo) {
	return new Response(cuerpo + '\n', {
		status: estado,
		headers: { 'content-type': 'text/plain; charset=utf-8', 'cache-control': 'no-store' },
	});
}
