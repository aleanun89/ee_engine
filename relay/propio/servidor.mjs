// SPDX-License-Identifier: GPL-3.0-only
// El relay en un equipo propio, sin Cloudflare: docs/RELAY.md. Solo hace falta Node.js 20 o posterior.
//
//   node relay/propio/servidor.mjs [--puerto 47812] [--escucha IP] [--salas 10] [--cert F --llave F]
//
// Sin certificado va sin cifrar. No apunta quien entra ni guarda nada en el disco.
import { randomBytes } from 'node:crypto';
import { networkInterfaces } from 'node:os';
import { arranca } from './entorno.mjs';

const USO = 'uso: node servidor.mjs [--puerto N] [--escucha IP] [--salas N] [--cert FICHERO --llave FICHERO]';
const o = { puerto: 47812, salas: 10 };

function sal(motivo, codigo) {
	console.error(motivo);
	process.exit(codigo);
}

for (const a = process.argv.slice(2); a.length;) {
	const que = a.shift().replace(/^--/, ''), v = a.shift();
	if (!['puerto', 'escucha', 'salas', 'cert', 'llave'].includes(que) || !v)
		sal(USO, 2);
	o[que] = v;
}
const entre = (v, a, b) => /^\d+$/.test(v) && Number(v) >= a && Number(v) <= b;
if (!entre(o.puerto, 1, 65535) || !entre(o.salas, 1, 1000) || !o.cert !== !o.llave)
	sal(USO, 2);

try {
	await arranca({
		puerto: Number(o.puerto), direccion: o.escucha ?? null, // null: por todas
		cert: o.cert, llave: o.llave,
		// la llave de los tokens se inventa en cada arranque: valen dos minutos y las salas no sobreviven
		variables: { LLAVE_TOKENS: randomBytes(48).toString('base64'), MAX_SALAS: String(o.salas) },
	});
} catch (e) {
	sal(e.code === 'EADDRINUSE' ? `el puerto ${o.puerto} ya esta ocupado: elige otro con --puerto` :
		e.code === 'EACCES' ? `no hay permiso para el puerto ${o.puerto}` : 'no se puede empezar: ' + e.message, 1);
}

const esquema = o.cert ? 'https' : 'http';
console.log(`Relay en marcha en el puerto TCP ${o.puerto}${o.cert ? '' : ', sin cifrar'}. Ctrl+C lo para.`);
console.log('En relay.txt, quien este en tu red:');
for (const d of o.escucha ? [o.escucha] : Object.values(networkInterfaces()).flat()
	.filter((x) => x.family === 'IPv4' && !x.internal).map((x) => x.address))
	console.log(`  ${esquema}://${d}:${o.puerto}`);
console.log(`Los de fuera, con ese puerto TCP abierto en el router hacia este equipo:\n  ${esquema}://TU-IP-O-NOMBRE:${o.puerto}`);
