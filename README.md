# dynamic-connectivity-expiration

Code and experiments for the undergraduate thesis *Dynamic Data Structures for
Online Connectivity with Heterogeneous Expiration Applied to Fraud Ring
Identification* (UNI, Computer Science). Documentation below is in Spanish.

Implementación y experimentos de la tesis *Estructuras de datos dinámicas para
conectividad en línea con expiración heterogénea aplicadas a la identificación
de redes de fraude* (UNI, Ciencia de la Computación).

## Modelo

Grafo bipartito de cuentas y atributos. Cada arista tiene una fecha de
expiración propia (TTL heterogéneo) y está vigente en `now` si `exp > now`.

| Operación | Significado |
|---|---|
| `advance(t)` | Mueve el reloj (no decreciente) y elimina lo expirado |
| `insert(u, v, exp)` | Agrega una arista que expira en `exp` |
| `mark(u)` | Marca una cuenta (los atributos no se marcan) |
| `connected(u, v)` | ¿u y v están en la misma componente vigente? |
| `risk(u)` | (# cuentas, # cuentas marcadas) de la componente vigente de u |

Todas las estructuras cumplen el concepto `tce::Structure` (`include/tce/common.hpp`).

## Estructuras

| Archivo | Estructura | Estado |
|---|---|---|
| `include/tce/lct_msf.hpp` | LCT sobre el bosque generador máximo por expiración, con agregados en subárboles virtuales | Validada |
| `include/tce/oracle.hpp` | Oráculo BFS sobre el grafo vigente | Referencia |
| `include/tce/poec_exp.hpp` | POEC-exp: OEC-Forest (Song et al. 2024) con etiqueta = expiración; RIESGO bajo demanda, lineal en el tamaño de la componente | Validada |
| — | Adaptadores BIC (A1–A4), D-Tree, HDT | Pendiente |

## Compilar y probar

```bash
make test          # por estructura: sanitizers (ASan/UBSan) + 100k casos optimizados
# o con CMake
cmake -B build && cmake --build build && ctest --test-dir build
```

`build/stress <lct|poec> [casos] [semilla] [ops]` compara cada respuesta contra el oráculo
y, si falla, imprime la semilla y una secuencia mínima reproducible.

Glosario: LCT = Link-Cut Tree; MSF = Maximum Spanning Forest; TTL = Time To
Live; BFS = Breadth-First Search; POEC-exp = OEC-Forest con la fecha de
expiración como etiqueta; BIC = Bidirectional Incremental Computation.
