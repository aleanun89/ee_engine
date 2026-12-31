/* SPDX-License-Identifier: GPL-3.0-only */
/* Donde aun no hay conexion cifrada (Mac, Android...): se dice y no se conecta. La red local va igual. Al hacer
 * la de una plataforma, se compila con -DEE_CIFRADO_PROPIO y un fichero con lo de red-cifrado.h. */
#include "red-cifrado.h"

#if !defined(EE_CIFRADO_PROPIO) && !defined(_WIN32) && (!defined(__linux__) || defined(__ANDROID__))
red_cifrado *red_cifrado_abre(const char *host, int puerto, int *motivo)
{
	*motivo = EE_RED_RELAY_SIN_TLS;
	return NULL;
}

int red_cifrado_manda(red_cifrado *f, const void *d, size_t n) { return -1; }
int red_cifrado_recibe(red_cifrado *f, void *d, size_t n) { return -1; }
int red_cifrado_por_salir(const red_cifrado *f) { return 0; }
int red_cifrado_motivo(const red_cifrado *f) { return EE_RED_RELAY_SIN_TLS; }
red_zocalo red_cifrado_zocalo(const red_cifrado *f) { return RED_SIN_ZOCALO; }
void red_cifrado_cierra(red_cifrado *f) { }
#endif
