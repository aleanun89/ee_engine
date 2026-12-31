// SPDX-License-Identifier: GPL-3.0-only
// Puerta del relay: crea salas, canjea codigos y lleva cada WebSocket a su sala. Lo que no trae un
// token bueno se queda aqui, sin despertar a ningun Durable Object. Ver docs/RELAY.md.
import { ajuste, codigoLimpio, firmaToken, hayLlave, hexAlAzar, huellaDeIp, leeToken, respuesta } from './comun.js';
export { Registro } from './registro.js';
export { Sala } from './sala.js';

async function alRegistro(env, que, datos) {
	const r = await env.REGISTRO.get(env.REGISTRO.idFromName('unico')).fetch('https://registro/' + que, {
		method: 'POST',
		body: JSON.stringify(datos),
	});
	return { estado: r.status, datos: r.ok ? await r.json() : null };
}

async function entrega(env, sala, papel) {
	return 'token ' + await firmaToken(env, sala, papel, Date.now() + ajuste(env, 'TOKEN_SEGUNDOS', 120) * 1000);
}

async function crea(env, ip) {
	const sala = hexAlAzar(16);
	const r = await alRegistro(env, 'abre', { sala, ip });
	return r.datos ? respuesta(201, await entrega(env, sala, 0)) :
		respuesta(r.estado, 'ahora no se pueden abrir mas salas');
}

async function canjea(request, env, ip) {
	if (Number(request.headers.get('content-length') ?? 1e9) > 32)
		return respuesta(413, 'demasiado largo');
	const codigo = codigoLimpio((await request.text()).slice(0, 32));
	if (!codigo)
		return respuesta(404, 'ese codigo no vale');
	const r = await alRegistro(env, 'canjea', { codigo, ip });
	return r.datos ? respuesta(200, await entrega(env, r.datos.sala, r.datos.papel)) :
		respuesta(r.estado, r.estado === 429 ? 'demasiados intentos' : 'ese codigo no vale');
}

async function conecta(request, env) {
	if ((request.headers.get('upgrade') ?? '').toLowerCase() !== 'websocket')
		return respuesta(426, 'hace falta un WebSocket');
	// en una cabecera y no en la direccion, que acaba en los registros
	const m = /^Bearer (\S{1,200})$/.exec(request.headers.get('authorization') ?? '');
	const token = m && await leeToken(env, m[1], Date.now());
	if (!token)
		return respuesta(401, 'token no valido');
	return env.SALAS.get(env.SALAS.idFromName(token.sala)).fetch('https://sala/', {
		headers: { upgrade: 'websocket', 'x-ee-sala': token.sala, 'x-ee-papel': String(token.papel) },
	});
}

export default {
	async fetch(request, env) {
		const que = request.method + ' ' + new URL(request.url).pathname;

		if (!hayLlave(env))
			return respuesta(500, 'falta LLAVE_TOKENS');
		// el juego no es un navegador: ninguna pagina tiene que poder usar esto
		if (request.headers.has('origin'))
			return respuesta(403, 'no');
		if (que === 'GET /ws')
			return conecta(request, env);
		if (que !== 'POST /salas' && que !== 'POST /canje')
			return respuesta(404, 'no hay nada');
		const ip = await huellaDeIp(env, request.headers.get('cf-connecting-ip') ?? '');
		return que === 'POST /salas' ? crea(env, ip) : canjea(request, env, ip);
	},
};
