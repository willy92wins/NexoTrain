# NexoTrain: retirar los trenes estáticos de la ruta en tu servidor

Es para la ruta `red_completa` de Chernarus. Lo aplicas tú: no se ha tocado nada de tu servidor.

## 1. Mod: trenes del mapa (WRP)
No hay que hacer nada aparte. El mod `NexoTrain` oculta **195** objetos del mapa que el tren atravesaría: 153 vagones y locomotoras, y otros 42 que salieron al recorrer la ruta con rayos en el servidor (18 contenedores, 8 pilas de tablas y palés, 2 BRDM, 7 hojas de portón de vía y 7 postes). Lo hace al arrancar, en el servidor y en cada cliente, y el cliente lo repite cuando el juego los vuelve a cargar al acercarse:
- quita los flags de visible y sólido;
- destruye el cuerpo físico.

Cada uno se identifica por modelo y posición, a ≤0,1 m. `ObjectDelete` no sirve con objetos del mapa: los dejaba igual.

## 2. Misión: evento StaticTrain y loot de los edificios ocultos
Desde esta carpeta, con Python 3:

```
python apply_mission_patch.py "<ruta a tu mpmissions>\dayzOffline.chernarusplus" --dry-run
python apply_mission_patch.py "<ruta a tu mpmissions>\dayzOffline.chernarusplus"
```

- `cfgeventspawns.xml`: comenta las **21** posiciones del evento `StaticTrain`, porque todas ponen un tren sobre la vía. Con eso el evento se queda sin sitios. El diff exacto está en `cfgeventspawns.diff.txt`.
- `mapgrouppos.xml`: quita los **95** grupos de loot de los trenes (86) y contenedores (9) que el mod oculta. Los otros 22 trenes con loot del mapa quedan fuera de la ruta y no se tocan. La lista está en `red_completa_mapgrouppos_exclude.json`.
- Antes de escribir guarda copias `*.bak-nexotrain`. Para deshacer, restaura esas copias.

En la vanilla 1.30, el `--dry-run` da: «21 of 21» y «95».

## Medido en el servidor de pruebas (solo servidor, DayZServer 1.30.164423.89)

| Comprobación | Con exclusión | Sin exclusión |
|---|---|---|
| Vagones de la ruta que siguen colisionando | 0 de 153 | 0 de 153 |
| Vagones de control fuera del gálibo intactos | 23 de 23 (16 de 16 colisionan) | 23 de 23 |
| Trenes del evento StaticTrain cerca de sus 21 posiciones | 0 | 0 |
| Ítems a ≤12 m de los 86 edificios ocultos (120 s) | **35** | **234** |
| Errores y avisos de la CE en el RPT | 0 errores, 14 avisos (los vanilla de Xmas) | igual |

## Pendiente: requiere un cliente
- Que el cliente no vea el vagón.
- Que no quede colisión fantasma al chocar o caminar.

El mod oculta también en el cliente, pero no lo he comprobado con un jugador. Prueba sugerida: entrar en la estación de Chernogorsk (6440, 2531) y en (10290, 2090), mirar y caminar por la vía.
