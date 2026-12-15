# Manual del usuario (PDF)

Para regenerar el PDF desde el HTML fuente, desde la raíz del repositorio:

```bash
"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" \
  --headless --no-pdf-header-footer \
  --print-to-pdf=docs/manual/manual-usuario.pdf docs/manual/manual-usuario.html
```

El HTML (`manual-usuario.html`) es la fuente y va autocontenido —CSS, esquema y fotos incluidos—, así que
no necesita nada más para imprimirse en A4.
