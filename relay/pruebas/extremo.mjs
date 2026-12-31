// SPDX-License-Identifier: GPL-3.0-only
// De extremo a extremo en este equipo: ee-red contra el simulador (que no es Cloudflare).
//
//   node relay/pruebas/extremo.mjs DATA_SSA EE_RED [EE_RED...]
//
//   SOLO=partidas,cortes,propio,cifrado node relay/pruebas/extremo.mjs ...    solo esas partes; no dependen unas de otras
//   MIDE=4 node relay/pruebas/extremo.mjs ...    solo cuenta los mensajes de un minuto a velocidad normal, con 4 personas
//
// Con varios ee-red (el de 64 y el de 32 bits) se reparten entre los jugadores. Usa openssl para lo cifrado.
import { spawn, spawnSync } from 'node:child_process';
import { mkdtempSync, rmSync } from 'node:fs';
import net from 'node:net';
import { networkInterfaces, tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { simula } from './simulador.mjs';

const [datos, ...programas] = process.argv.slice(2);
if (!programas.length)
	throw new Error('uso: node extremo.mjs DATA_SSA EE_RED [EE_RED...]');
const carpeta = mkdtempSync(join(tmpdir(), 'ee-relay-'));
let fallos = 0, cual = 0, mapa = ['0', '0', '0', '5'];

function espera(bien, que, detalle) {
	console.log(`${bien ? '  bien' : '  MAL '}: ${que}`);
	if (!bien) {
		fallos++;
		if (detalle)
			console.log(detalle.trim().replace(/^/gm, '        '));
	}
}

// Un ee-red en marcha: su texto y, al acabar, su codigo de salida.
function lanza(url, modo, opciones = [], entorno = {}) {
	const p = spawn(programas[cual++ % programas.length], [...modo, '--aleatorio', ...mapa, '--assets', datos,
		'--relay', url, ...opciones], { env: { ...process.env, ...entorno } });
	const e = { p, texto: '' };
	for (const s of [p.stdout, p.stderr]) {
		s.setEncoding('latin1');
		s.on('data', (d) => { e.texto += d; });
	}
	const tope = setTimeout(() => { e.texto += '\n(ha tardado demasiado)'; p.kill(); }, 90000);
	e.fin = new Promise((r) => p.on('close', (c) => { clearTimeout(tope); r(c); }));
	e.hasta = async (que) => {
		for (let k = 0; k < 600; k++) {
			const m = que.exec(e.texto);
			if (m)
				return m[1];
			if (p.exitCode !== null)
				break;
			await new Promise((r) => setTimeout(r, 25));
		}
		return null;
	};
	return e;
}
const huella = (e) => /huella (\w+)/.exec(e.texto)?.[1];
const duerme = (ms) => new Promise((r) => setTimeout(r, ms));

async function partida(url, personas, opciones = [], entorno = {}) {
	const comunes = ['--personas', String(personas), '--jugadores', String(Math.max(personas, 2)), '0'.repeat(Math.max(personas, 2)), ...opciones];
	const todos = [lanza(url, ['--anfitrion'], comunes, entorno)];
	const codigo = await todos[0].hasta(/codigo (\S+)/);
	for (let k = 1; codigo && k < personas; k++)
		todos.push(lanza(url, ['--entra', codigo], [...comunes, '--azar', String(k + 1)], entorno));
	return { codigo, todos, texto: () => todos.map((e, k) => `[${k}] ${e.texto}`).join('\n') };
}

async function juegan(nombre, s, url, personas, opciones, entorno) {
	const j = await partida(url, personas, opciones, entorno);
	const fin = await Promise.all(j.todos.map((e) => e.fin)), h = new Set(j.todos.map(huella));
	espera(fin.every((c) => c === 0) && h.size === 1 && huella(j.todos[0]) && j.todos.length === personas,
		`${nombre}: ${personas} jugadores, huella ${[...h]}`, j.texto());
	espera(!s.errores.length, 'sin errores en el relay', String(s.errores));
	return j;
}

async function mide(personas) {
	mapa = [personas > 4 ? '4' : '2', '0', '2', '5'];
	const s = await simula(), url = `http://127.0.0.1:${s.puerto}`;
	const j = await partida(url, personas, ['--minutos', '1', '--ms', '100']);
	while (s.cuentas.mensajes < 30 * personas && j.todos.every((e) => e.p.exitCode === null))
		await duerme(100);
	const foto = () => s.sockets().map((w) => ({ papel: w.etiquetas.at(-1), ...w.cuentas }));
	const a = foto(), t = Date.now();
	await duerme(40000);
	const b = foto(), seg = (Date.now() - t) / 1000;
	if (b.length !== personas)
		throw new Error('se ha cortado antes: ' + j.texto());
	const por = b.map((x, k) => ({ papel: x.papel, mensajes: (x.mensajes - a[k].mensajes) / seg, bytes: (x.bytes - a[k].bytes) / seg }));
	const total = por.reduce((n, x) => n + x.mensajes, 0);
	await Promise.all(j.todos.map((e) => e.fin));
	console.log(`${personas} personas: ${total.toFixed(1)} mensajes/s (anfitrion ${por.find((x) => x.papel === '0').mensajes.toFixed(1)}), ` +
		`anfitrion ${(por.find((x) => x.papel === '0').bytes / 1024).toFixed(1)} KiB/s, cada invitado ` +
		`${(por.filter((x) => x.papel !== '0').reduce((n, x) => n + x.bytes, 0) / (personas - 1) / 1024).toFixed(2)} KiB/s, ` +
		`huellas ${new Set(j.todos.map(huella)).size}, escrituras ${s.cuentas.escrituras}, peticiones a objetos ${s.cuentas.peticiones}`);
	s.cierra();
	process.exit(0);
}

const partes = {};

partes.partidas = async () => {
	console.log('partidas');
	let s = await simula(), url = `http://127.0.0.1:${s.puerto}`;
	await juegan('normal', s, url, 3, ['--minutos', '1']);
	await duerme(300);
	espera(s.sockets().every((w) => w.readyState === 3), 'no queda nadie conectado');
	let mala = lanza(url, ['--entra', '2222-22']);
	espera(await mala.fin !== 0 && /cortada: tiene un c.digo/.test(mala.texto), 'codigo que no existe', mala.texto);
	s.cierra();
	mala = lanza(url, ['--anfitrion']);
	espera(await mala.fin !== 0 && /no llega al relay/.test(mala.texto), 'relay apagado', mala.texto);

	s = await simula({ trocea: true, hiberna: true });
	await juegan('mensajes partidos y objetos que olvidan', s, `ws://localhost:${s.puerto}`, 3, ['--minutos', '1']);
	s.cierra();
};

partes.cortes = async () => {
	console.log('cortes y basura');
	let s = await simula({ variables: { CODIGO_SEGUNDOS: '2' } });
	let url = `http://127.0.0.1:${s.puerto}`;
	let j = await partida(url, 2, ['--minutos', '1', '--ms', '20']);
	j.todos[1].p.kill();
	const otro = await j.todos[0].hasta(new RegExp(`codigo (?!${j.codigo})(\\S+)`));
	espera(otro, 'al caducar el codigo se pide otro', j.texto());
	let mala = lanza(url, ['--entra', j.codigo]);
	espera(await mala.fin !== 0 && /c.digo que no vale/.test(mala.texto), 'codigo caducado', mala.texto);
	j.todos[0].p.kill();
	await Promise.all(j.todos.map((e) => e.fin));
	s.cierra();

	for (const [que, papel] of [['corta', '1'], ['basura', '1'], ['corta', '0'], ['basura', '0']]) {
		s = await simula();
		url = `http://127.0.0.1:${s.puerto}`;
		j = await partida(url, 3, ['--minutos', '1', '--ms', '15']);
		while (j.todos.some((e) => e.p.exitCode !== null) === false && s.cuentas.mensajes < 60)
			await duerme(20);
		s.sockets().find((w) => w.etiquetas.includes(papel))[que]();
		const fin = await Promise.all(j.todos.map((e) => e.fin));
		if (papel === '1') {
			const queda = j.todos.filter((e) => /paso 600/.test(e.texto)), h = new Set(queda.map(huella));
			espera(queda.length === 2 && h.size === 1 && fin.filter((c) => c === 0).length === 2,
				`${que} en un invitado: sale el y los demas acaban igual`, j.texto());
		} else {
			espera(fin.slice(1).every((c) => c === 1) && fin[0] === 0 &&
				j.todos.slice(1).every((e) => /cortada/.test(e.texto)),
			`${que} en el anfitrion: se corta para los demas`, j.texto());
		}
		s.cierra();
	}

	// un "relay" que contesta cualquier cosa
	for (const dice of ['basura\r\n\r\n', 'HTTP/1.1 201 Si\r\n\r\ntoken ' + 'x'.repeat(5000), 'HTTP/1.1 201 Si\r\nContent-Length: 99999999\r\n\r\n',
		'HTTP/1.1 201 Si\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n', 'HTTP/1.1 101 X\r\n\r\n', '\0'.repeat(20000), '']) {
		const falso = net.createServer((c) => { c.on('error', () => {}); c.end(Buffer.from(dice, 'latin1')); });
		await new Promise((r) => falso.listen(0, '127.0.0.1', r));
		mala = lanza(`http://127.0.0.1:${falso.address().port}`, ['--anfitrion']);
		espera(await mala.fin === 1 && /no llega al relay/.test(mala.texto),
			`respuesta absurda (${JSON.stringify(dice.slice(0, 40))})`, mala.texto);
		falso.close();
	}
};

partes.propio = async () => {
	console.log('servidor propio');
	const fuera = Object.values(networkInterfaces()).flat().find((x) => x.family === 'IPv4' && !x.internal)?.address ?? '127.0.0.1';
	const hueco = net.createServer();
	await new Promise((r) => hueco.listen(0, r));
	const puerto = String(hueco.address().port), servidor = fileURLToPath(new URL('../propio/servidor.mjs', import.meta.url));
	await new Promise((r) => hueco.close(r));
	const propio = spawn(process.execPath, [servidor, '--puerto', puerto]);
	try {
		await new Promise((r) => { propio.stdout.once('data', r); propio.once('close', r); });
		const url = `http://${fuera}:${puerto}`;
		await juegan('por la direccion de la red', { errores: [] }, url, 3, ['--minutos', '1']);
		espera((await fetch(url + '/_sim')).status === 404, 'no ensena las cuentas de las pruebas');
		const doble = spawnSync(process.execPath, [servidor, '--puerto', puerto], { encoding: 'utf8' });
		espera(doble.status === 1 && /ocupado/.test(doble.stderr), 'puerto ocupado', doble.stderr);
	} finally {
		propio.kill();
	}

	console.log('direcciones que no valen');
	for (const u of ['http://127.0.0.1@example.com', 'http://x:0', 'http://x:70000',
		'ftp://x', 'https://-connect', 'https://a b', 'https://']) {
		const mala = lanza(u, ['--anfitrion']);
		espera(await mala.fin === 1 && /no vale/.test(mala.texto), `no se admite ${u}`, mala.texto);
	}
};

partes.cifrado = async () => {
	console.log('cifrado con openssl');
	const cert = (nombre, alt) => {
		const r = spawnSync('openssl', ['req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '2', '-subj', '/CN=prueba',
			'-addext', 'subjectAltName=' + alt, '-keyout', join(carpeta, nombre + '.key'), '-out', join(carpeta, nombre + '.pem')]);
		if (r.status !== 0)
			throw new Error('openssl: ' + r.stderr);
		return { cert: join(carpeta, nombre + '.pem'), llave: join(carpeta, nombre + '.key') };
	};
	const bueno = cert('bueno', 'DNS:localhost'), ajeno = cert('ajeno', 'DNS:otro.example');
	let s = await simula(bueno);
	const url = `https://localhost:${s.puerto}`;
	await juegan('cifrada', s, url, 3, ['--minutos', '1'], { SSL_CERT_FILE: bueno.cert });
	const antes = s.cuentas.worker;
	let mala = lanza(url, ['--anfitrion']);
	espera(await mala.fin === 1 && /no se f.a del relay/.test(mala.texto), 'certificado que no firma nadie conocido', mala.texto);
	espera(s.cuentas.worker === antes, 'y no se le ha mandado nada');
	mala = lanza(url, ['--anfitrion'], [], { PATH: '/no-hay' });
	espera(await mala.fin === 1 && /no puede cifrar/.test(mala.texto), 'sin openssl no se conecta', mala.texto);
	s.cierra();
	s = await simula(ajeno);
	mala = lanza(`https://localhost:${s.puerto}`, ['--anfitrion'], [], { SSL_CERT_FILE: ajeno.cert });
	espera(await mala.fin === 1 && /no se f.a del relay/.test(mala.texto), 'certificado de otro nombre', mala.texto);
	espera(s.cuentas.worker === 0, 'y no se le ha mandado nada');
	s.cierra();
};

try {
	if (process.env.MIDE)
		await mide(Number(process.env.MIDE));
	const cuales = process.env.SOLO?.split(',') ?? Object.keys(partes);
	for (const c of cuales)
		await partes[c]();
} finally {
	rmSync(carpeta, { recursive: true, force: true });
}
console.log(fallos ? `${fallos} fallos` : 'todo bien');
process.exit(fallos ? 1 : 0);
