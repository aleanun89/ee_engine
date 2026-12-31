// SPDX-License-Identifier: GPL-3.0-only
// Lo que tiene que cumplir el relay, contra el simulador (que no es Cloudflare).
import assert from 'node:assert/strict';
import { after, test } from 'node:test';
import { codigoLimpio, codigoNuevo, firmaToken, huellaDeIp, leeToken, LETRAS } from '../src/comun.js';

// el simulador cambia el WebSocket global por el de Cloudflare: antes se guarda el de los clientes
const WebSocketDeNode = globalThis.WebSocket;
const { simula } = await import('./simulador.mjs');
const { arranca } = await import('../propio/entorno.mjs');
const abiertos = [];
after(() => abiertos.forEach((s) => s.cierra()));

async function abre(o) {
	const s = await simula(o);
	abiertos.push(s);
	return s;
}
const pide = (s, ruta, body = '', headers = {}) =>
	fetch(`http://127.0.0.1:${s.puerto}${ruta}`, { method: 'POST', body, headers });
const token = async (r) => /^token (\S+)/.exec(await r.text())[1];
const espera = (ms) => new Promise((r) => setTimeout(r, ms));

// Un cliente con sus mensajes en orden. `estado`: 'abierto', 'cerrado' o el codigo del cierre.
async function conecta(s, tk, headers = {}) {
	const ws = new WebSocketDeNode(`ws://127.0.0.1:${s.puerto}/ws`, { headers: { authorization: 'Bearer ' + tk, ...headers } });
	const c = { ws, cola: [], esperan: [] };
	ws.binaryType = 'arraybuffer';
	ws.onmessage = (m) => {
		const d = typeof m.data === 'string' ? m.data : [...new Uint8Array(m.data)];
		c.esperan.length ? c.esperan.shift()(d) : c.cola.push(d);
	};
	c.siguiente = () => c.cola.length ? Promise.resolve(c.cola.shift()) :
		Promise.race([new Promise((r) => c.esperan.push(r)), espera(3000).then(() => { throw new Error('no llega nada'); })]);
	c.cerrado = new Promise((r) => { ws.onclose = (e) => r(e.code); });
	c.manda = (...b) => ws.send(new Uint8Array(b.flat()));
	c.abierto = await new Promise((r) => { ws.onopen = () => r(true); ws.onerror = () => r(false); });
	return c;
}
const a = (canal, ...d) => [canal, d.flat().length & 255, d.flat().length >> 8, ...d.flat()];

async function sala(s) {
	const r = await pide(s, '/salas');
	assert.equal(r.status, 201);
	const tk = await token(r), anfitrion = await conecta(s, tk);
	assert.ok(anfitrion.abierto);
	const m = await anfitrion.siguiente();
	assert.deepEqual([m[0], m[3]], [0, 3]);
	return { tk, anfitrion, codigo: String.fromCharCode(...m.slice(6)), segundos: m[4] | m[5] << 8 };
}
async function invitado(s, sl) {
	const r = await pide(s, '/canje', sl.codigo);
	assert.equal(r.status, 200);
	const tk = await token(r), c = await conecta(s, tk);
	if (c.abierto)
		c.papel = (await sl.anfitrion.siguiente())[4];
	return Object.assign(c, { tk });
}

test('codigos: letras que no se confunden y sin repetir', () => {
	const vistos = new Set();
	for (let k = 0; k < 3000; k++) {
		const c = codigoNuevo();
		assert.match(c, new RegExp(`^[${LETRAS}]{6}$`));
		vistos.add(c);
	}
	assert.ok(vistos.size > 2990);
	assert.ok(!/[01OIL]/.test(LETRAS));
	assert.equal(codigoLimpio(' j7kp-4q '), 'J7KP4Q');
	for (const malo of ['', 'J7KP', 'J7KP-4O', 'J7KP-4QQ', '../..', 'J7KP\u00d14'])
		assert.equal(codigoLimpio(malo), null);
});

test('tokens: atados a su sala y su papel, y caducan', async () => {
	const env = { LLAVE_TOKENS: 'x'.repeat(40) }, id = 'ab'.repeat(16);
	const t = await firmaToken(env, id, 3, 2000);
	assert.deepEqual(await leeToken(env, t, 1000), { sala: id, papel: 3 });
	assert.equal(await leeToken(env, t, 2000), null);
	assert.equal(await leeToken({ LLAVE_TOKENS: 'y'.repeat(40) }, t, 1000), null);
	for (const cambiado of [t.replace('.3.', '.0.'), t.replace('.3.', '.4.'), t.replace('abab', 'abac'),
		t.replace('.2000.', '.9000.'), t.slice(0, -1), '', 'basura'])
		assert.equal(await leeToken(env, cambiado, 1000), null, cambiado);
	assert.equal(await huellaDeIp(env, '2001:db8:0:1::5'), await huellaDeIp(env, '2001:0db8:0:1:9:8:7:6'));
	assert.notEqual(await huellaDeIp(env, '2001:db8:0:1::5'), await huellaDeIp(env, '2001:db8:0:2::5'));
});

for (const hiberna of [false, true])
	test('una sala: cada uno habla con quien debe' + (hiberna ? ', olvidando la memoria' : ''), async () => {
		const s = await abre({ hiberna }), sl = await sala(s);
		assert.match(sl.codigo, /^[2-9A-Z]{4}-[2-9A-Z]{2}$/);
		assert.ok(sl.segundos > 890 && sl.segundos <= 900);
		const uno = await invitado(s, sl), dos = await invitado(s, sl);
		assert.deepEqual([uno.papel, dos.papel], [1, 2]);
		uno.manda(9, 8, 7);
		assert.deepEqual(await sl.anfitrion.siguiente(), a(1, 9, 8, 7));
		// lo que parece un mensaje para otro canal es solo contenido suyo
		dos.manda(a(1, 5));
		assert.deepEqual(await sl.anfitrion.siguiente(), a(2, a(1, 5)));
		sl.anfitrion.manda(a(2, 1, 2), a(1, 3), a(2, 4), a(77, 6));
		assert.deepEqual([await dos.siguiente(), await dos.siguiente(), await uno.siguiente()], [[1, 2], [4], [3]]);
		sl.anfitrion.manda(a(255, 2, 1, 2, 7, 7), a(255, 3, 2, 2, 99, 8));
		assert.deepEqual([await uno.siguiente(), await dos.siguiente(), await dos.siguiente()], [[7, 7], [7, 7], [8]]);
		// se va uno; al otro lo echa el anfitrion, con lo ultimo por delante
		uno.ws.close();
		assert.deepEqual(await sl.anfitrion.siguiente(), a(0, 2, 1));
		sl.anfitrion.manda(a(2, 42), a(0, 2, 2));
		assert.deepEqual(await dos.siguiente(), [42]);
		assert.equal(await dos.cerrado, 4000);
		assert.deepEqual(s.errores, []);
	});

test('si se va el anfitrion se acaba la sala, y su codigo y sus tokens', async () => {
	const s = await abre(), sl = await sala(s), uno = await invitado(s, sl);
	const otro = await token(await pide(s, '/canje', sl.codigo));
	sl.anfitrion.ws.close();
	assert.equal(await uno.cerrado, 4001);
	assert.equal((await pide(s, '/canje', sl.codigo)).status, 404);
	assert.ok(!(await conecta(s, otro)).abierto);
	assert.ok(!(await conecta(s, sl.tk)).abierto);
	// y pasado un rato no queda nada guardado
	const o = [...s.objetos].find(([k]) => k.startsWith('Sala'))[1];
	await o.despierta();
	assert.equal(o.datos.size, 0);
});

test('un token se usa una vez y no vale en otra sala', async () => {
	const s = await abre(), x = await sala(s), y = await sala(s), uno = await invitado(s, x);
	assert.ok(!(await conecta(s, uno.tk)).abierto);
	assert.ok(!(await conecta(s, x.tk)).abierto);
	const suelto = await token(await pide(s, '/canje', x.codigo)), idY = y.tk.split('.')[1];
	assert.ok(!(await conecta(s, suelto.replace(/^1\.\w+/, '1.' + idY))).abierto);
	assert.ok(!(await conecta(s, suelto.replace(/^(1\.\w+)\.\d+/, '$1.0'))).abierto);
	assert.ok(!(await conecta(s, '')).abierto);
	assert.ok((await conecta(s, suelto)).abierto);
});

test('codigo caducado, renovado y puerta cerrada', async () => {
	const s = await abre({ variables: { CODIGO_SEGUNDOS: '1' } }), sl = await sala(s);
	await espera(1100);
	assert.equal((await pide(s, '/canje', sl.codigo)).status, 404);
	sl.anfitrion.manda(a(0, 4));
	const nuevo = String.fromCharCode(...(await sl.anfitrion.siguiente()).slice(6));
	assert.notEqual(nuevo, sl.codigo);
	assert.equal((await pide(s, '/canje', nuevo.toLowerCase().replace('-', ''))).status, 200);
	const largo = await abre(), otra = await sala(largo);
	otra.anfitrion.manda(a(0, 5));
	await espera(100);
	assert.equal((await pide(largo, '/canje', otra.codigo)).status, 404);
});

test('token caducado', async () => {
	const s = await abre({ variables: { TOKEN_SEGUNDOS: '1' } });
	const tk = await token(await pide(s, '/salas'));
	await espera(1100);
	assert.ok(!(await conecta(s, tk)).abierto);
});

test('topes: intentos, salas y jugadores', async () => {
	const s = await abre({ variables: { MAX_SALAS: '2' } }), sl = await sala(s);
	await sala(s);
	assert.equal((await pide(s, '/salas')).status, 503);
	for (let k = 0; k < 11; k++)
		assert.ok((await invitado(s, sl)).abierto);
	const sobra = await token(await pide(s, '/canje', sl.codigo));
	assert.ok(!(await conecta(s, sobra)).abierto);
	const falso = sl.codigo === '2222-22' ? '3333-33' : '2222-22';
	for (let k = 0; k < 10; k++)
		assert.equal((await pide(s, '/canje', falso)).status, 404);
	// ya no puede ni con el bueno; otra direccion, si
	assert.equal((await pide(s, '/canje', sl.codigo)).status, 429);
	s.ip = '203.0.113.9';
	assert.equal((await pide(s, '/canje', sl.codigo)).status, 200);
	// diciendo que se es otro no se gana nada: la direccion la pone Cloudflare
	s.ip = undefined;
	assert.equal((await pide(s, '/canje', sl.codigo, { 'cf-connecting-ip': '203.0.113.8' })).status, 429);
});

test('topes: diez salas por direccion, aunque se cierren', async () => {
	const s = await abre({ variables: { MAX_SALAS: '100' } });
	for (let k = 0; k < 10; k++)
		assert.equal((await pide(s, '/salas')).status, 201);
	assert.equal((await pide(s, '/salas')).status, 429);
});

test('mensajes que no valen: fuera quien los manda', async () => {
	const s = await abre(), sl = await sala(s);
	const texto = await invitado(s, sl), largo = await invitado(s, sl), prisa = await invitado(s, sl);
	const bien = await invitado(s, sl);
	texto.ws.send('hola');
	assert.equal(await texto.cerrado, 1003);
	largo.ws.send(new Uint8Array(4097));
	assert.equal(await largo.cerrado, 1009);
	for (let k = 0; k < 200; k++)
		prisa.manda(1);
	assert.equal(await prisa.cerrado, 1008);
	bien.ws.send('ee?');
	assert.equal(await bien.siguiente(), 'ee!');
	assert.equal(bien.ws.readyState, 1);
	for (const malo of [[1], [1, 0, 0], [1, 9, 0, 1], a(0, 99), a(0, 2), a(255, 0, 1), a(255, 1, 1), a(255, 200, 1)]) {
		const otra = await sala(s);
		otra.anfitrion.manda(malo);
		assert.equal(await otra.anfitrion.cerrado, 1007, String(malo));
	}
});

test('una sala callada o caducada se cierra sola', async () => {
	const s = await abre(), sl = await sala(s), uno = await invitado(s, sl);
	const o = [...s.objetos].find(([k]) => k.startsWith('Sala'))[1];
	uno.ws.send('ee?');
	await uno.siguiente();
	await o.despierta();
	assert.equal(sl.anfitrion.ws.readyState, 1);
	for (const ws of o.sockets)
		if (ws.etiquetas.includes('0'))
			ws.auto = new Date(Date.now() - 301e3);
	await o.despierta();
	assert.equal(await sl.anfitrion.cerrado, 4003);
	assert.equal(await uno.cerrado, 4001);
	const dos = await sala(s), od = [...s.objetos].filter(([k]) => k.startsWith('Sala'))[1][1];
	od.vivo.e.hasta = Date.now() - 1;
	await od.despierta();
	assert.equal(await dos.anfitrion.cerrado, 4002);
});

test('la puerta: rutas, navegadores y sin llave', async () => {
	const s = await abre();
	assert.equal((await pide(s, '/otra')).status, 404);
	assert.equal((await fetch(`http://127.0.0.1:${s.puerto}/ws`)).status, 426);
	assert.equal((await pide(s, '/salas', '', { origin: 'https://example.com' })).status, 403);
	assert.equal((await pide(s, '/canje', 'x'.repeat(5000))).status, 413);
	const antes = s.cuentas.peticiones;
	assert.equal((await pide(s, '/canje', 'no es codigo')).status, 404);
	assert.ok(!(await conecta(s, '1.' + '0'.repeat(32) + '.0.9999999999999.' + 'A'.repeat(43))).abierto);
	assert.equal(s.cuentas.peticiones, antes); // sin despertar a nadie
	const sin = await abre({ variables: { LLAVE_TOKENS: 'corta' } });
	assert.equal((await pide(sin, '/salas')).status, 500);
});

test('en un equipo propio: sin puerta de pruebas, una IPv4 es la misma vestida de IPv6 y las salas se olvidan', async () => {
	const s = await arranca({ direccion: '::', variables: { LLAVE_TOKENS: 'x'.repeat(40), MAX_SALAS: '100' } });
	abiertos.push(s);
	assert.equal((await fetch(`http://127.0.0.1:${s.puerto}/_sim`)).status, 404);
	const registro = () => s.objetos.get('Registro unico').vivo.e;
	const sl = await sala(s);
	assert.deepEqual(Object.keys(registro().cuentas), [await huellaDeIp(s.env, '127.0.0.1')]);
	const uno = await invitado(s, sl);
	assert.equal(s.objetos.size, 2);
	sl.anfitrion.ws.close();
	await uno.cerrado;
	await espera(100);
	await [...s.objetos].find(([k]) => k.startsWith('Sala'))[1].despierta();
	await espera(20);
	assert.deepEqual([...s.objetos.keys()], ['Registro unico']);
	assert.ok(!(await conecta(s, uno.tk)).abierto); // su sala ya no existe, y preguntar por ella no la deja hecha
	await espera(20);
	assert.equal(s.objetos.size, 1);
	await assert.rejects(pide(s, '/canje', 'x'.repeat(100000)).then((r) => assert.equal(r.status, 413)));
	assert.equal((await pide(s, '/salas')).status, 201); // y sigue en pie
});
