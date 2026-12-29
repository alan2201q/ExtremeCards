# ExtremeCards (Geode 5.11.2 · GD 2.2081)

## Compilar con GitHub
1. Cambia `id` y `developer` en `mod.json`.
2. Sube TODO el contenido de esta carpeta (incluida `.github`) a la raíz de un repositorio.
3. Pestaña **Actions** → *Build ExtremeCards* → cuando termine, descarga el artefacto `ExtremeCards`.
4. Instala el `.geode` (en iOS: ábrelo con el launcher de Geode).

## Datos que AREDL no aporta (o no verificados)
Intentos, tiempo y showcase oficial se leen de `resources/overrides.json`; si faltan, se muestra "No disponible".
La clave es el ID del nivel:

    { "ID_DEL_NIVEL": { "showcase": "https://...", "attempts": "...", "time": "..." } }

## Sin verificar
- El proyecto no se ha compilado todavía.
- Los campos `verifications[].submitted_by`, `achieved_at` y los nombres de usuario de AREDL se leen de forma defensiva;
  compruébalos en https://api.aredl.net/v2/docs.
- La decodificación WebP en iOS; si falla se usa el fotograma del vídeo de verificación.

## Notas
- Level Thumbnails es opcional: se usa su servicio web (no una API entre mods). Con el mod instalado se pide la imagen completa.
- Detalles y creador se piden solo para la carta seleccionada, por el límite de peticiones de AREDL.
