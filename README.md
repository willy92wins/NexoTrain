# NexoTrain

Un tren con script para DayZ que recorre la red ferroviaria vanilla: para en las estaciones, da la vuelta en los extremos y lleva loot en los vagones y una caja cerrada en el vagón plataforma.

**Estado: 0.9.0-rc5.** En servidor retail 1.30.164423 pasa las 11 pruebas de regresión y un soak de 6 horas (memoria estable, sin errores de script). Con cliente real se ha probado poco: unos pocos viajes de pasajero con un solo jugador. Falta rodaje con varios jugadores a la vez.

## Qué hace
- Chernarus: la red completa (`red_completa`) o una lanzadera de prueba de 2 estaciones (`lanzadera_cherno`).
- Livonia: `red_enoch`.
- Usa los modelos de tren que ya trae DayZ. Este repositorio no incluye modelos ni texturas.
- El loot de los vagones se crea cuando un jugador se acerca al tren parado.
- Pasajeros: el tren lleva a quien sube con el tren parado en una estación. Quien salta a un tren en marcha se queda en la vía.
- La caja se abre con una acción larga y su contenido se configura de tres formas: `depot`, `list` o `lbcore`.
- El tren y su loot no se guardan entre reinicios. Solo se guarda un estado mínimo, para que un reinicio no regenere la caja antes de tiempo.

## Requisitos
- DayZ 1.30.
- Badlands, para la caja (`GunCase`).
- LBmaster Core, opcional: solo para el modo `lbcore`. Probado con la 4.5.3.

## Instalación
1. Empaqueta la carpeta `NexoTrain/` como PBO con el prefijo `NexoTrain` y fírmalo con tu propia clave. Este repositorio no incluye el PBO ni ninguna clave privada.
2. Carga el mod con `-mod=@NexoTrain` en el servidor **y** en los clientes. No es un `-servermod`: cada cliente calcula la posición del tren.
3. Copia a la carpeta `keys/` del servidor la `.bikey` con la que esté firmado el PBO. `keys/NexoTrain.bikey` solo sirve para los PBO firmados por el autor.
4. Copia `server/config.default.json` a `<perfil del servidor>/NexoTrain/config.json` y ajústalo.
5. Aplica los kits de misión, primero con `--dry-run`:
   - `deploy/wrecks`: quita los trenes estáticos que estorban en la vía. Hace falta para `red_completa`.
   - `deploy/crate`: prepara el loot de la caja. Hace falta para el modo `depot`.

Cada kit tiene su propio `README_INSTALL.md`, en inglés.

## Configuración

| Campo | Qué es |
|---|---|
| `activeRoute` | `red_completa`, `lanzadera_cherno` o `red_enoch`. Si la ruta no es del mapa cargado, el tren se desactiva y la misión sigue normal |
| `stopMode` | `all` (todas las estaciones) o `terminals` (solo los extremos) |
| `vmax`, `accel`, `brake` | Velocidad en m/s; aceleración y frenada en m/s² |
| `dwellManeuver`, `dwellTerminal` | Segundos de parada |
| `lootCooldownS` | Tiempo mínimo entre reinicios del loot |
| `resetClearM` | No se reinicia el loot con un jugador a menos de esta distancia |
| `storeRadiusM` | Distancia a la que un jugador hace aparecer el loot de un vagón parado |
| `crateOpenS` | Segundos que tarda en abrirse la caja |
| `depotPos` | Posición del depósito; vacío = automática, junto al inicio de la ruta |
| `depotTarget` | Objetos hasta los que se repone el depósito; `0` lo desactiva |
| `crateLoot` | Loot de la caja; ver `deploy/crate/README_INSTALL.md` |

## Créditos
- Los modelos de tren y los datos del mapa son de Bohemia Interactive. Las coordenadas de las rutas y los kits de misión parten de los ficheros vanilla del juego.
- HypeTrain, AutoTrain y RailPilotAI han servido solo como referencia de ideas. Este proyecto no contiene código suyo.

## Licencia
Todos los derechos reservados salvo indicación.
