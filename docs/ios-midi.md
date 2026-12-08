# CantoForge MIDI en iPadOS

## Instalar la variante de prueba

1. En [GitHub Actions](https://github.com/t2wmt6sgff-glitch/CantoForge/actions/workflows/ipados-midi.yml), abre una ejecución completada con éxito y descarga el artefacto **CantoForge-MIDI-iPad-arm64**. Extrae la IPA y `SHA256SUMS`.
2. En macOS, comprueba los archivos con `shasum -a 256 -c SHA256SUMS`. En Windows, usa `Get-FileHash .\CantoForge-iPad-unsigned.ipa -Algorithm SHA256` en PowerShell y compara con el valor de `SHA256SUMS`.
3. Importa la IPA en Feather o RustSign Titanium, fírmala e instálala como **CantoForge MIDI**. Conserva el identificador de prueba `com.jmx.cantoforge.miditest` o usa uno distinto al identificador efectivo de tu instalación actual. Las aplicaciones con identificadores distintos tienen contenedores distintos. Abre o importa una copia de una partitura para la prueba.

## Prueba física

1. Conecta el teclado USB antes de abrir **CantoForge MIDI**. En **Preferencias → Audio/MIDI → Entrada MIDI**, elige **Automático** si solo hay un teclado, o selecciona su nombre si aparecen varias fuentes. En la barra de herramientas, comprueba que **Activar entrada MIDI** esté marcado.
2. En una partitura vacía de piano, selecciona el primer silencio, entra en modo de introducción de notas y fija una duración. Toca una nota, suéltala y toca un acorde de tres notas juntas. Comprueba que las tres cabezas estén en el mismo tiempo y que el cursor avance.
3. Sal del modo de introducción y toca para probar la preescucha. Desconecta el teclado con la app abierta y reconéctalo. Repite la entrada de una nota y un acorde. Haz una segunda prueba abriendo la app con el teclado desconectado y conectándolo después.
4. Reproduce la partitura, edita una nota por toque, guarda y vuelve a abrir la copia. Confirma que también abre tu CantoForge original y que sus partituras siguen accesibles.
5. Si falla, comparte en privado el nuevo registro de `MuseScore4Development/Diagnostics` del contenedor de prueba. Indica el modelo de teclado, la conexión utilizada y el primer paso que falla. Las marcas `CoreMIDI input source`, `CoreMIDI input connected`, `MIDI note input enabled`, `CoreMIDI note received` y `MIDI note forwarded to notation` permiten localizar el tramo que falla.

La firma instala el paquete. El navegador de dispositivos pertenece a CoreMIDI y la ruta USB de este port no depende de credenciales de firma que deban incorporarse al proyecto. Una prueba firmada con tu instalador sigue siendo necesaria para verificar el entorno efectivo del iPad.

## Diagnóstico

La implementación anterior descartaba `kMIDIMsgSetupChanged` y exigía que el tamaño de los avisos específicos coincidiera exactamente con el tipo de la cabecera del SDK. El código ahora valida que estén presentes los campos que lee. Acepta avisos con datos adicionales y reenumera si un aviso específico tiene una cabecera válida pero carece de campos suficientes. Compara los endpoints disponibles con la referencia activa para detectar un dispositivo retirado o recreado. Un fallo de conexión deja libre la selección activa y registra el `OSStatus`; los cambios de topología o la activación del conmutador permiten volver a intentar.

El conmutador `midi-on` cambia una preferencia persistente. El registro de prueba muestra su valor al iniciar y al alternarlo. También muestra si una nota fue recibida pero quedó bloqueada por la preferencia, se usó como comando remoto o pasó al editor. El registro de notas está deshabilitado de forma predeterminada en compilaciones locales normales.

En iPadOS el puerto solicita mensajes MIDI 1.0 en formato UMP. Apple documenta que CoreMIDI traduce al protocolo solicitado cuando corresponde. El editor utiliza esa representación para notas, acordes y preescucha. Se conserva el puerto MIDI 2.0 de macOS y la preferencia independiente de salida. Los controles específicos de MIDI 2.0 sin equivalente MIDI 1.0 quedan fuera de la entrada de notación de esta variante.

Fuentes: [MIDIInputPortCreateWithProtocol](https://developer.apple.com/documentation/coremidi/midiinputportcreatewithprotocol(_:_:_:_:_:)), [MIDINotification](https://developer.apple.com/documentation/coremidi/midinotification), [MuseScore 4.7.5](https://github.com/musescore/MuseScore/tree/v4.7.5).

## Compilaciones incrementales

- Para generar una IPA, ejecuta el workflow manual **CantoForge iPadOS MIDI** con la opción `ipa`. Con `probe` verifica la configuración y compila solo el objetivo de CoreMIDI. La ejecución `ipa` incorpora la misma sonda y se detiene si falla. La concurrencia del workflow limita a una compilación activa.
- GitHub usa por defecto el runner estándar Intel `macos-26-intel`, con Xcode 26.6 y SDK 26.5. La opción `macos-26` elige un host ARM64. Ambos generan una IPA ARM64 para el iPad. GitHub ofrece los runners estándar sin cargo en repositorios públicos. El workflow se omite si el fork pasa a ser privado. Se limita la retención del artefacto a siete días. [Límites de GitHub Actions](https://docs.github.com/en/actions/reference/limits).
- La caché de dependencias contiene Qt 6.11.2 para iOS y macOS, las fuentes Qt que usa la compilación, HarfBuzz 12.3.0 y ccache 4.14.4. La caché ccache conserva hasta 3 GB de resultados y se guarda también si falla Ninja. La reejecución recupera el último conjunto compatible. CMake configura de nuevo el árbol del runner, y los pasos de generación y enlace pueden volver a ejecutarse.
- En un Mac con el Xcode y SDK indicados, desde la raíz del fork, usa `bash buildscripts/ios/ci-dependencies.sh "$PWD/build/ios-deps"` una vez y `bash buildscripts/ios/ci-build.sh "$PWD/build/ios-deps"` después de cada cambio. Mantén `build/ios-device` para que Ninja reutilice también sus resultados locales. Si modificas Qt, el SDK o la arquitectura, usa otro árbol de build. Para los builds normales, sigue la guía del port original. [Guía de compilación](ios-port.md).
- Se reutilizan kits oficiales de Qt y el parche existente recompila un único objeto de Qt. La IPA oficial contiene un ejecutable enlazado estáticamente, por lo que su publicación no ofrece bibliotecas intermedias utilizables para incorporar esta corrección. La IPA de prueba incluye avisos. El commit de la ejecución contiene las fuentes del proyecto y el parche de Qt. Las fuentes base correspondientes se descargan mediante el instalador fijado en el workflow o desde las fuentes publicadas por el proyecto original. [Fuentes y dependencias de v0.1.0](https://github.com/Jinketomy-Masheldia/CantoForge/releases/tag/v0.1.0).
