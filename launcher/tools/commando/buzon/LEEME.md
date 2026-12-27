# Buzón de informes de fallo (OpenRAC: Commando)

Un proyecto de Vercel con una sola función, `POST /api/report` (`lib/buzon.js`). Recibe el .zip que
hace el launcher (`launcher/core/src/report_send.rs`), lo comprueba, le pone él el nombre
(`AAAA-MM-DD/ABCD-1234.zip`, fecha UTC) y lo guarda en un Vercel Blob **privado**. Contesta el
código. No hay ninguna ruta que devuelva ni liste informes: `api/` tiene solo `report.js` y
`public/` (lo único que se sirve como fichero) solo `robots.txt`.

La función no guarda IP ni identificador de nadie. Vercel, como cualquier servidor web, ve la IP de
la conexión; el firewall la usa para contar (regla de abajo).

## Qué rechaza

| Caso | Respuesta |
|---|---|
| Método distinto de POST | 405 |
| Con `?...` en la dirección o con `Content-Disposition` (intento de poner nombre) | 400 |
| Tipo distinto de `application/zip` | 415 |
| Más de 1 000 000 bytes | 413 |
| No es el .zip del launcher: nombres fuera de la lista (`..` incluido), repetidos, datos de más, tamaños falsos, más de 4 MB al descomprimir, cabecera `report.json` mal | 400 |
| Ya van 20 informes ese día | 429 |
| El almacén falla (o se ha pasado el plan) | 503 |

Pruebas, sin instalar nada: `node --test` en esta carpeta.

## Límites de la cuenta Hobby (mirados el 27-12-2026)

- Blob: 1 GB al mes, 10 000 lecturas y 2 000 operaciones de escribir o listar. Si se pasa, no cobra:
  se corta el acceso al Blob 30 días.
  <https://vercel.com/docs/vercel-blob/usage-and-pricing>
- Cada informe guardado gasta 1 listado (contar el día) y 1 escritura. Con el tope de 20 al día son
  como mucho 1 240 al mes; quedan 760 para `leer_informes.py` (1 listado por pasada). Cada informe
  bajado es 1 lectura (de las 10 000): bajar no gasta operaciones de escribir o listar.
  Mirar la lista en el panel de Vercel también gasta (cada refresco es un listado).
- Un informe normal pesa decenas de KB y el máximo es 1 MB. Borrar desde el panel es gratis.
- Almacén privado: <https://vercel.com/docs/vercel-blob/private-storage>
- Función: cuerpo de 4,5 MB como mucho en Vercel (aquí se corta antes, en 1 MB).
  <https://vercel.com/docs/functions/limitations>
- Límite de envíos gratis en Hobby, dos capas:
  1. El tope de 20 al día de la función (no usa IP).
  2. **Una** regla de rate limit del firewall por proyecto (ventana fija de 10 s a 10 min, clave IP
     o JA4). Frena una avalancha antes de que llegue a la función. La cuenta la lleva el firewall;
     nosotros no la vemos ni la guardamos.
     <https://vercel.com/docs/vercel-firewall/vercel-waf/rate-limiting>
- Sin carpeta `public/`, un proyecto "Other" sirve como ficheros todo lo de su raíz.
  <https://vercel.com/docs/builds/configure-a-build>

## Puesta en marcha (solo con el sí del dueño de la cuenta)

Desde esta carpeta, con la CLI `vercel` ya conectada a la cuenta:

1. `vercel link --yes --project openrac-commando-buzon` (crea el proyecto).
2. `vercel blob create-store openrac-commando-informes --access private --yes` (lo crea y lo conecta
   al proyecto en todos los entornos; la función entra con OIDC, sin claves en el código).
3. `vercel deploy --prod`
4. Regla del firewall (queda en borrador hasta publicarla):
   `vercel firewall rules add limite-informes --condition '{"type":"path","op":"eq","value":"/api/report"}' --action rate_limit --rate-limit-window 600 --rate-limit-requests 10 --yes`
   y después `vercel firewall publish` (la CLI pide el sí del dueño para este paso).
5. Comprobar con la dirección de **producción** (las de cada despliegue piden sesión de Vercel:
   <https://vercel.com/docs/deployment-protection>):
   - `curl -i https://<dirección>/api/report` debe dar 405.
   - `curl -i https://<dirección>/lib/buzon.js` debe dar 404.
6. Poner `https://<dirección>/api/report` en `MAILBOX_URL`
   (`launcher/core/src/report_send.rs`) y compilar el launcher. Con la constante vacía el botón
   «Send report» no sale.
7. `vercel env pull .env.local` (credenciales para leer; `.env*` está ignorado por git; el lector usa la
   clave del almacén, no el token OIDC, que caduca a las 12 horas) y
   `python -X utf8 ../leer_informes.py`.
8. Enviar un informe de prueba desde el launcher y ver que `leer_informes.py` lo baja.

## En este PC, sin Vercel

`node local.mjs <carpeta> 8787` es el mismo manejador en `127.0.0.1`, guardando en la carpeta, con
una línea por conexión y por petición. `--wait 5` tarda 5 s en contestar; `--status 503` falla.
