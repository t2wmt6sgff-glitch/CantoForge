# CantoForge MIDI en iPadOS

Base del fork: `d934cc2534`, `ipad-port`, CantoForge v0.1.0 build 24. La rama de trabajo del entorno parte de esa misma revisión. No se encontró una versión posterior en las releases originales ni cambios posteriores en su rama por defecto.

Se revisaron la inicialización de CoreMIDI, la selección persistente, el canal asíncrono, el control remoto MIDI, el conmutador de reproducción y la entrada del editor. Se dispone de los mensajes citados por el usuario. El archivo completo `CantoForge_261208_105950.log` no está disponible en el entorno.

- El port iOS incorporó el backend de macOS. El registro citado confirma que el cliente recibe al menos notificaciones. El contador de despachos de `midi-on` no indica si la opción acabó habilitada.
- Fallos reproducibles por lectura del código: se ignora el aviso general de cambios y se descartan variaciones de tamaño en avisos específicos. Además, el ID de una fuente se guarda antes de conocer el resultado de `MIDIPortConnectSource`, lo que evita nuevos intentos de selección tras ciertos errores.
- El editor agrupa eventos en ventanas de 20 ms y convierte mensajes MIDI 2.0 a MIDI 1.0. El producto requiere validar con hardware qué ruta explica la incidencia concreta.
- GitHub confirma que el fork es público. Se identificó un runner estándar ARM64 con Xcode 26.5 e iPhoneOS SDK 26.5. Se está verificando el catálogo binario de Qt 6.11.2 y el acceso de Actions. No se ha iniciado ninguna compilación completa.

## Candidato MIDI

Se añadió reenumeración por cambio de configuración, validación por extensión mínima del aviso y recuperación por enumeración si falta el contenido específico. La conexión registra un ID activo después de recibir `noErr`. La entrada automática es seleccionable en Preferencias. Una selección manual espera el retorno de su fuente y «Sin dispositivo» permanece desactivado aunque cambie la topología.

En iPadOS se solicita MIDI 1.0 encapsulado en UMP. CoreMIDI negocia la conversión para el puerto y el editor conserva su agrupación de acordes. La salida externa sigue usando la preferencia del usuario. La variante de prueba registra la recepción de notas y su entrega a notación.

El workflow fija Xcode 26.6 (SDK 26.5), Qt 6.11.2, HarfBuzz 12.3.0 y ccache 4.14.4. Guarda los kits y los objetos por separado. Su sonda compila el módulo MIDI antes de construir el programa. La IPA de prueba usa `com.jmx.cantoforge.miditest`.
