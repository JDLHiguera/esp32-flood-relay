# Manuales (PDF)

En esta carpeta hay dos manuales, con el mismo método: **HTML autocontenido → PDF A4 con
Chrome headless**. El HTML es la fuente; el PDF, lo que se imprime o se envía.

| Manual | Para quién | Páginas | Fuente |
| --- | --- | --- | --- |
| `manual-usuario.pdf` | Quien sólo quiere ponerlo en marcha, usarlo desde el móvil y configurarlo | 8 | `manual-usuario.html` |
| `manual-tecnico.pdf` | Quien instala, cablea y entiende la electrónica | 21 | `manual-tecnico.html` |

## Regenerar los dos PDF

Desde la raíz del repositorio:

```bash
CHROME="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"

"$CHROME" --headless --no-pdf-header-footer \
  --print-to-pdf=docs/manual/manual-usuario.pdf docs/manual/manual-usuario.html

"$CHROME" --headless --no-pdf-header-footer \
  --print-to-pdf=docs/manual/manual-tecnico.pdf docs/manual/manual-tecnico.html
```

Los dos HTML van autocontenidos —CSS, maqueta de la interfaz y fotos incluidas—, así que no
necesitan nada más para imprimirse en A4. Chrome escribe por la salida de error un par de
avisos de `CVDisplayLink` / `EGL` en macOS: son ruido y no afectan al PDF.

## Comprobar el resultado

Las páginas se maquetaron a mano, así que conviene mirarlas:

```bash
# 21 y 8 páginas, respectivamente
python3 -c "import re,sys
for f in ('docs/manual/manual-usuario.pdf','docs/manual/manual-tecnico.pdf'):
    d=open(f,'rb').read(); print(f, d.count(b'/Type /Page')-d.count(b'/Type /Pages'))"
```

Para verlas como imágenes (Mac, con las librerías de sistema):

```bash
qlmanage -t -s 1600 -o /tmp/paginas docs/manual/manual-usuario.pdf
```

## Qué cuenta cada uno

- **Manual de usuario**: qué hace el aparato, conectarse desde el móvil, la pantalla
  principal (sonda y bomba), los cuatro ajustes que se tocan, calibrar, forzados, copia de
  la configuración y seis problemas habituales. Nada de electrónica.
- **Manual técnico**: cableado pin a pin, seguridad de 230 V, montaje, esquema, la interfaz
  completa campo por campo, estados internos y ficha técnica.
