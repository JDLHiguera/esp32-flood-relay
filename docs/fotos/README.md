# Fotos

Imágenes del equipo real. Todas las fotos de esta carpeta son del montaje que
hay en casa de Jesús, no ilustraciones.

| Archivo | Qué muestra | Tamaño |
| --- | --- | --- |
| [placa-esp32-hw394.jpg](placa-esp32-hw394.jpg) | La placa ESP32 DevKit de 30 pines tal como llegó: serigrafía **HW-394**, conector **USB-C** en el borde inferior y módulo **ESP32-WROOM-32D** ("ESP-32D" en el blindaje metálico). Sirve para reconocer la placa y los dos conectores de la fila (el del USB y el del otro extremo). | 1600 × 1200 |
| [pinout-esp32-30-pines.png](pinout-esp32-30-pines.png) | Referencia del **pinout** de las dos filas de 15 pines, con el nombre de cada pin a ambos lados. Es la imagen que hay que mirar para saber dónde caen `VIN`, `3V3`, `D26`, `D25` y `D34` en esta placa concreta. | 691 × 375 |

## Qué fotos faltan (y cómo añadirlas)

El montaje final todavía no está fotografiado. Cuando lo esté, estas son las que
tienen que ir aquí, y son justo las que valen para recordar cómo estaba todo
conectado dentro de la caja:

| Foto que falta | Qué debe verse |
| --- | --- |
| `montaje-caja-abierta.jpg` | La caja abierta con la placa, el relé y las regletas en su sitio, y por dónde entra cada cable |
| `montaje-rele-230v.jpg` | El lado de 230 V: fusible, `COM`, `NO`, el snubber si está puesto y las distancias al lado de baja tensión |
| `montaje-prensaestopas.jpg` | La entrada de cables: sonda por un prensaestopas, red por otro |
| `montaje-sonda-campo.jpg` | La sonda colocada en el suelo, en el punto bajo donde se acumula el agua |
| `montaje-bomba-taladro.jpg` | El taladro con el **gatillo fijado** (brida) y la bomba en el agua |

Convenciones para que la carpeta siga siendo útil:

- **JPG para fotos** (conversión de la cámara a JPG, anchura máxima 1600 px) y
  **PNG solo para capturas de pantalla o diagramas**.
- Nombre en kebab-case y en castellano, describiendo lo que se ve
  (`montaje-caja-abierta.jpg`), **sin** fechas ni numeritos de cámara.
- **Menos de 1 MB por archivo.** Si la foto pesa más, redimensiónala:
  `sips -s format jpeg -Z 1600 foto.jpg --out montaje-x.jpg` en macOS.
- Añade la fila correspondiente a la tabla de arriba cuando la subas: una foto
  sin explicación no sirve de nada dentro de un año.

Las fotos originales de la cámara (HEIC) **no** se suben al repositorio: GitHub
no las muestra en el navegador y pesan demasiado.
