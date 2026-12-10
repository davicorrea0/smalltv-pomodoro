# Actualizar y cambiar de firmware

[Português](ATUALIZACAO.md) · [English](ATUALIZACAO.en.md)

Cómo el reloj se actualiza por la red, qué muestra la pantalla mientras tanto y cómo usar el **SmallTV Loader** para instalar otro firmware y volver a Smalltv Pomo Desk sin cable.

> **Situación en diciembre de 2026.** La pantalla "Actualizando" llega en la versión 1.28. El SmallTV Loader está en prueba ([#277](https://github.com/davicorrea0/smalltv-pomodoro/pull/277)); hasta que salga en un release, la primera instalación sigue siendo la del [README](../README.md#install).

## 1. Actualizar por la red

Cuando hay una versión nueva, el panel avisa y muestra qué cambió. Toca **Actualizar ahora**. También puedes enviar el archivo a mano en **Ajustes → Actualizar firmware** (el `.bin` o el `.bin.gz` con el `.sig` del mismo release). El canal estable es el predeterminado; en **Ajustes**, *Recibir versiones de prueba* ofrece también las versiones de prueba.

Mientras llega el archivo, la pantalla del reloj muestra:

| Enviando | Al final | Si falla |
|---|---|---|
| ![Actualizando, barra en 37 % y No lo desconectes](img/atualizacao/ota-atualizando.png) | ![Reiniciando con la barra llena](img/atualizacao/ota-reiniciando.png) | ![No se actualizó, Nada cambió e Intenta de nuevo](img/atualizacao/ota-falha.png) |
| "Actualizando", la barra con el porcentaje y **No lo desconectes**. | "Reiniciando": la versión nueva abre enseguida. | "No se actualizó / Nada cambió" durante 10 s; después el reloj vuelve a su esfera. El motivo aparece en el navegador. |

Pantallas del simulador (en portugués). El reloj usa el idioma elegido en el panel (portugués, inglés, español, alemán, ruso o francés). La misma pantalla aparece en el **modo de recuperación**.

**No desconectes el reloj** mientras la pantalla diga "No lo desconectes". Antes de cambiar, el reloj revisa el archivo entero: tamaño, CRC, el `.gz` completo y la firma del proyecto. Si algo no cuadra, nada cambia y la versión actual sigue.

## 2. Cambiar de firmware con el SmallTV Loader

El SmallTV Loader es un firmware pequeño (unos 290 KB) que solo sirve para recibir otro firmware. Resuelve dos casos:

- **Primera instalación** en relojes cuyo actualizador de fábrica rechaza el archivo completo (`Not Enough Space`).
- **Cambiar de firmware y volver**, por ejemplo para probar [smalltv-mod](https://github.com/giovi321/smalltv-mod), otro firmware abierto para el SmallTV, y después volver a Pomo Desk.

### Antes de empezar

1. En el panel de Pomo Desk, toca **Hacer copia** (en Seguridad). El archivo `smalltv-backup-….json` guarda ajustes, historial de focos, esferas, avisos, fotos y GIFs. No guarda contraseñas ni el Wi-Fi.
2. Descarga `smalltv-loader.bin` y el `.bin` del firmware que vas a instalar. Usa el `.bin` normal: el loader rechaza el `.bin.gz`.

Cambiar de firmware puede borrar la memoria de fotos: por eso la copia va primero.

### Paso a paso

1. **Envía el loader.** Saliendo de Pomo Desk, abre el [modo de recuperación](../README.md#if-something-goes-wrong) (apágalo y enciéndelo 3 veces, menos de 30 s encendido cada vez), conéctate a la red `SmallTV-Recuperacao`, abre `http://192.168.4.1`, toca **Actualizar firmware** y envía `smalltv-loader.bin`. Saliendo del firmware de fábrica o de otro firmware, usa su propia página de actualización.
2. **Conéctate a la red del loader.** El reloj se reinicia y muestra la red y la dirección. Conéctate a la red abierta `SmallTV-Loader`.
3. **Abre `http://192.168.4.1`** y elige el `.bin`. La pantalla pasa al idioma de tu navegador.
4. **Envía y espera.** La pantalla muestra "Actualizando", la barra y "No lo desconectes"; al final, "Reiniciando", y el firmware nuevo abre.

Si el archivo se rechaza (otro aparato, un `.bin.gz`, cortado o dañado), la pantalla muestra el motivo y "Nada cambió". El loader sigue activo: elige el archivo correcto y envíalo de nuevo, sin desconectar.

![Pantallas del SmallTV Loader: inicio, envío, reinicio y fallo](img/atualizacao/loader-telas.png)

*Pantallas del SmallTV Loader en el banco de pruebas del PC.*

### En un reloj de verdad

Fotos de la prueba del 10/12/2026 con el loader del que nació el SmallTV Loader, escrito para smalltv-mod ([PR #109](https://github.com/giovi321/smalltv-mod/pull/109)). El flujo es el mismo; la versión de Pomo Desk cambia los colores, el tomate y los textos.

| Red y dirección | La red en el ordenador | La página de envío |
|---|---|---|
| ![El loader mostrando la red SmallTV-Loader y 192.168.4.1](img/atualizacao/loader-inicio.jpg) | ![La red abierta SmallTV-Loader en la lista del ordenador](img/atualizacao/loader-wifi.jpg) | ![El reloj delante de la página de envío en 192.168.4.1](img/atualizacao/loader-pagina.jpg) |

| Enviando | El firmware nuevo funcionando |
|---|---|
| ![Updating, barra en 37 % y Do not unplug](img/atualizacao/loader-enviando.jpg) | ![Panel de smalltv-mod 3.15.0 abierto después del cambio](img/atualizacao/smalltv-mod-painel.jpg) |

## 3. Volver a Pomo Desk

1. En la página de actualización del firmware que tiene el reloj, envía `smalltv-loader.bin` (o el `.bin` de Pomo Desk directamente, si esa página acepta su tamaño).
2. En el loader, envía el `.bin` de Pomo Desk, como en el paso a paso.
3. Pomo Desk abre y pide el Wi-Fi con el QR de la pantalla, si hace falta. Abre el panel y toca **Restaurar copia** con el archivo guardado antes.

**Firmware original de GeekMagic:** la vuelta a él no se ha probado en un reloj de verdad desde el diseño de memoria de la 1.24. Inténtalo solo con un adaptador USB-TTL de 3,3 V a mano para [regrabar por cable](RECUPERACAO.md).

## Crédito

El SmallTV Loader nació del loader que el autor de Pomo Desk escribió para [smalltv-mod](https://github.com/giovi321/smalltv-mod), proyecto socio de giovi321 y colaboradores, bajo la licencia WTFPL. Código y detalles en [`loader/`](../loader/).
