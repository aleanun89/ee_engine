// SPDX-License-Identifier: GPL-3.0-only
// El relay en este equipo, para probarlo. NO es Cloudflare: no tiene sus limites, sus compuertas de
// entrada ni su red. Solo escucha en 127.0.0.1.
//
//   node relay/pruebas/simulador.mjs [--puerto N] [--trocea] [--hiberna] [--cert F --llave F] [VAR=valor...]
//
// --trocea parte los mensajes al cliente en fragmentos, con pings en medio y los bytes de uno en uno a ratos;
// --hiberna olvida la memoria de cada objeto antes de cada mensaje. Dice "puerto N" al empezar. Con GET /_sim da las
// cuentas y con POST /_sim/corta/PAPEL o /_sim/basura/PAPEL estropea esa conexion.
import { fileURLToPath } from 'node:url';
import { arranca } from '../propio/entorno.mjs';

export const simula = ({ variables, ...o } = {}) => arranca({
	...o, pruebas: true,
	variables: { LLAVE_TOKENS: 'solo para probar en este equipo, no sirve fuera', ...variables },
});

if (process.argv[1] === fileURLToPath(import.meta.url)) {
	const a = process.argv.slice(2), o = { variables: {} };
	while (a.length) {
		const x = a.shift();
		if (x === '--trocea' || x === '--hiberna')
			o[x.slice(2)] = true;
		else if (['--puerto', '--cert', '--llave'].includes(x) && a.length)
			o[x.slice(2)] = x === '--puerto' ? Number(a.shift()) : a.shift();
		else if (/^[A-Z_]+=/.test(x))
			o.variables[x.slice(0, x.indexOf('='))] = x.slice(x.indexOf('=') + 1);
		else
			throw new Error('no entiendo ' + x);
	}
	console.log('puerto ' + (await simula(o)).puerto);
}
