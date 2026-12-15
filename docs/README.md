# Documentación del equipo

Todo lo que no es firmware: cómo se cablea, cómo se monta, cómo se usa y qué falta.

| Documento | Para qué |
| --- | --- |
| [esquemas/cableado.svg](esquemas/cableado.svg) | **El esquema de cableado**, dibujado, con las zonas de baja y alta tensión separadas |
| [esquemas/conexiones.md](esquemas/conexiones.md) | Tabla de conexiones pin a pin, con colores de cable y avisos (`VIN` ≠ `VN`) |
| [esquemas/bloques.md](esquemas/bloques.md) | Diagrama de bloques: sonda → ADC → control → relé → bomba |
| [montaje.md](montaje.md) | Montaje paso a paso y las dos listas de verificación (antes y después de enchufar 230 V) |
| [seguridad.md](seguridad.md) | 230 V y agua: fusible, snubber, precauciones y por qué el gatillo va fijado |
| [operacion.md](operacion.md) | Uso de la interfaz web: estados, parámetros, forzados, calibración, copias de seguridad |
| [materiales.md](materiales.md) | Lista de materiales: lo que hay y lo que falta por instalar |
| [fotos/](fotos/) | Fotos reales del equipo y hueco para las del montaje final |
| [manual/manual-usuario.pdf](manual/manual-usuario.pdf) | **Manual de usuario** (8 págs.): ponerlo en marcha, usarlo desde el móvil y configurarlo, sin electrónica |

| [manual/manual-tecnico.pdf](manual/manual-tecnico.pdf) | **Manual técnico** (21 págs.): el mismo contenido que estos documentos, reunido y maquetado para imprimir |

Los dos manuales tienen su versión web en la misma carpeta
([manual-usuario.html](manual/manual-usuario.html) y
[manual-tecnico.html](manual/manual-tecnico.html)) y sus fuentes están en
[manual/README.md](manual/README.md).

El firmware, la compilación y la API están en el [README del repositorio](../README.md).
