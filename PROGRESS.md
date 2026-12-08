# CantoForge MIDI en iPadOS

Base del fork: `d934cc2534`, `ipad-port`, CantoForge v0.1.0 build 24. La rama de trabajo del entorno parte de esa misma revisión. No se encontró una versión posterior en las releases originales ni cambios posteriores en su rama por defecto.

Se revisaron la inicialización de CoreMIDI, la selección persistente, el canal asíncrono, el control remoto MIDI, el conmutador de reproducción y la entrada del editor. Se analizaron los tres registros privados proporcionados por el usuario. El registro principal contiene seis avisos de entrada, seis de salida y tres despachos de `midi-on`. Una segunda sesión contiene cuatro avisos de cada puerto después de que CoreAudio notificara un cambio de salidas. En la tercera sesión no aparece ese aviso. No se registraron tamaños, conexiones exitosas ni mensajes Note On/Off en esos registros. CoreAudio abre en las tres sesiones y dos muestran parámetros de sintetizador inválidos en pistas concretas. La prueba física debe empezar con una partitura nueva para comprobar por separado escritura y preescucha.

- El port iOS incorporó el backend de macOS. El registro citado confirma que el cliente recibe al menos notificaciones. El contador de despachos de `midi-on` no indica si la opción acabó habilitada.
- Fallos reproducibles por lectura del código: se ignora el aviso general de cambios y se descartan variaciones de tamaño en avisos específicos. Además, el ID de una fuente se guarda antes de conocer el resultado de `MIDIPortConnectSource`, lo que evita nuevos intentos de selección tras ciertos errores.
- El editor agrupa eventos en ventanas de 20 ms y convierte mensajes MIDI 2.0 a MIDI 1.0. El producto requiere validar con hardware qué ruta explica la incidencia concreta.
- GitHub confirma que el fork es público. Se identificó un runner estándar ARM64 con Xcode 26.5 e iPhoneOS SDK 26.5. Se está verificando el catálogo binario de Qt 6.11.2 y el acceso de Actions. No se ha iniciado ninguna compilación completa.

## Candidato MIDI

Se añadió reenumeración por cambio de configuración, validación por extensión mínima del aviso y recuperación por enumeración si falta el contenido específico. La conexión registra un ID activo después de recibir `noErr`. La entrada automática es seleccionable en Preferencias. Una selección manual espera el retorno de su fuente y «Sin dispositivo» permanece desactivado aunque cambie la topología.

En iPadOS se solicita MIDI 1.0 encapsulado en UMP. CoreMIDI negocia la conversión para el puerto y el editor conserva su agrupación de acordes. La salida externa sigue usando la preferencia del usuario. La variante de prueba registra la recepción de notas y su entrega a notación.

El workflow fija Xcode 26.6 (SDK 26.5), Qt 6.11.2, HarfBuzz 12.3.0 y ccache 4.14.4. Guarda los kits y los objetos por separado. Su sonda compila el módulo MIDI antes de construir el programa. La IPA de prueba usa `com.jmx.cantoforge.miditest`.

## Comprobaciones y ejecución

- Candidato publicado en `ipad-port` en el commit `92e91e6714`. La revisión original `d934cc2534` sigue en su historial.
- Pasaron `actionlint`, la comprobación de sintaxis Bash y `git diff --check`. Una sonda C++ local con un adaptador simulado de CoreMIDI y UBSan comprobó avisos cortos y extendidos, filtro por tipo, IDs, estados offline y representación de notas MIDI 1.0/2.0. No ejercita el servicio CoreMIDI de Apple.
- `aqt` resolvió los tres catálogos 6.11.2 con sus rutas de instalación. Se descargó QtBase y se reprodujo el parche de texto sobre esas fuentes. Los once commits de fuentes Qt coinciden con el manifiesto del build 24. También pasaron la verificación SHA-256 de HarfBuzz y la extracción de avisos de licencia.
- GitHub aceptó la compilación [48041822456](https://github.com/t2wmt6sgff-glitch/CantoForge/actions/runs/48041822456) con el modo `ipa`. GitHub canceló la asignación del runner ARM64 por falta de capacidad. No se ejecutó ningún paso. Se añadió el runner estándar `macos-26-intel` con el mismo Xcode y SDK y destino ARM64, y se conservó ARM64 como opción de host. El artefacto esperado se llama `CantoForge-MIDI-iPad-arm64` e incluirá `SHA256SUMS`.
- Tras la compilación, queda comprobar la IPA descargada y realizar la [prueba física](docs/ios-midi.md) con USB, notas/acordes, reconexión, reproducción y coexistencia con la app original.

- Reintento Intel [48044559377](https://github.com/t2wmt6sgff-glitch/CantoForge/actions/runs/48044559377) para el commit `78aa54fe18`, solicitado en modo `ipa`.
