# Simulación de Asignación de Archivos en Disco

· Sebastián Saldivia, Martín Correa

Simulador de cómo un sistema operativo asigna los bloques del disco a los archivos, con asignación contigua, enlazada o indexada. Crea, elimina y accede a archivos de forma periódica y, al terminar, muestra estadísticas de uso, fragmentación y costo de acceso.

**Video:** [enlace al video](https://youtu.be/V8vpdUpwsu8)

## Compilación y ejecución

```bash
gcc -Wall -Wextra -std=c17 -o tarea3 main.c -lpthread
./tarea3 <disco_MB> <bloque_KB> <metodo> <min_KB> <max_KB>
```

- `disco_MB`: tamaño del disco en MB (entero mayor que 0).
- `bloque_KB`: tamaño de cada bloque en KB (entero mayor que 0 y no mayor que el disco).
- `metodo`: `0` contigua, `1` enlazada, `2` indexada.
- `min_KB` y `max_KB`: rango de tamaño de los archivos en KB. `min_KB` debe ser mayor que 0 y `max_KB` mayor o igual que `min_KB`.

Ejemplos de prueba:

```bash
./tarea3 8 64 0 128 512   # contigua: suele terminar por fragmentación externa
./tarea3 8 16 1 64 512    # enlazada: cadenas largas, varios accesos por consulta
./tarea3 8 32 2 64 512    # indexada: siempre 2 accesos
```

Los argumentos se validan antes de iniciar. Deben ser enteros escritos solo con dígitos (sin signos, letras ni decimales) y tener sentido entre sí. Además se rechazan:

- un disco que quede con más de 1.048.576 bloques;
- un tamaño máximo de archivo que no quepa en el disco vacío;
- en indexada, un archivo cuyos punteros no quepan en un solo bloque índice.

Los errores de formato y los de rango se informan todos juntos. Se usa 1 MB = 1024 KB y 1 KB = 1024 B. Si el disco no es múltiplo del bloque, los KB sobrantes no se usan.

## Funcionamiento

- **Hilos:** tres hilos trabajan sobre el mismo disco.
  - *Creador:* desde el inicio, cada 2 s crea un archivo de tamaño aleatorio dentro del rango y le asigna bloques según el método.
  - *Eliminador:* desde los 30 s, cada 5 s elimina un archivo al azar y libera sus bloques.
  - *Accesos:* desde los 30 s, cada 5 s elige un archivo y una posición lógica (en bytes) al azar, y muestra el bloque lógico, el bloque físico y la cantidad de accesos. En enlazada también imprime el recorrido de la cadena.
- **Fragmentación:** se mide después de cada creación y eliminación.
- **Término:** la simulación termina cuando un archivo nuevo no cabe, ya sea porque no quedan bloques libres suficientes o, en contigua, porque ningún hueco seguido alcanza (fragmentación externa). Se informa cuál de los dos motivos ocurrió.
- **Estadísticas finales:**
  - bloques ocupados y libres;
  - KB de datos frente a KB ocupados (la diferencia son punteros, bloques índice y el espacio sin usar del último bloque de cada archivo);
  - archivos creados, eliminados y en disco al final;
  - fragmentación externa final, promedio y máxima;
  - promedio de accesos por consulta.

## Estructuras (`disco.h`)

- `Bloque`: `estado` (libre u ocupado), `id_sig_bloque` (enlazada; `-1` marca el fin de la cadena) y `tabla_index` + `cantidad_index` (contenido del bloque índice en indexada).
- `Archivo`: tamaño, `cantidad_bloques`, `activo` y `base`. Según el método, `base` es el primer bloque (contigua), el inicio de la cadena (enlazada) o el bloque índice (indexada).
- `Disco`: parámetros del disco, arreglo de bloques, arreglo de archivos y contador de bloques libres.
- `Estadisticas`: archivos eliminados, accesos, consultas y mediciones de fragmentación.

Cada struct tiene los campos de los tres métodos y solo se usan los del método elegido. El bloque no guarda a qué archivo pertenece: esa información está en el archivo, como en un sistema de archivos real.

## Funciones (`main.c`)

- **Parámetros**
  - `verificar`: valida la cantidad, el formato y la coherencia de los argumentos.
  - `bloquesNecesarios`: calcula cuántos bloques ocupa un archivo según el método, contando el espacio de punteros y el bloque índice.
- **Inicio y cierre**
  - `inicializarDisco`: reserva los bloques y archivos y deja todo libre.
  - `inicializarEstadisticas`: pone los contadores en cero.
  - `liberarDisco`: libera toda la memoria al terminar, incluidas las tablas índice.
- **Asignación y liberación**
  - `asignarContigua` / `liberarContigua`: first fit sobre bloques seguidos.
  - `asignarEnlazada` / `liberarEnlazada`: encadenan bloques libres con `id_sig_bloque` y recorren la cadena al liberar.
  - `asignarIndexada` / `liberarIndexada`: toman un bloque índice y llenan su tabla con los bloques de datos.
- **Eventos**
  - `crearArchivo`: sortea el tamaño, asigna bloques y detecta si falta espacio o hay fragmentación.
  - `eliminarArchivo`: elige un archivo activo al azar y libera sus bloques.
  - `accederPosicion`: localiza el bloque físico de una posición lógica y cuenta los accesos.
  - `medirFragmentacion`: calcula la fragmentación externa y actualiza el promedio y el máximo.
- **Hilos**
  - `hiloCreador`, `hiloEliminador` y `hiloAccesos`: ejecutan cada evento con su periodo.
  - `seguir`: revisa con el mutex si la simulación continúa.
  - `esperar`: duerme de a 1 s, para que los hilos salgan apenas termina la simulación.
- **Resultados**
  - `mostrarEstadisticas`: imprime el resumen final.

## Decisiones de diseño

- **Punteros de 4 B:** en enlazada cada bloque reserva 4 B para el número del siguiente, así que aporta (tamaño del bloque − 4 B) de datos. En indexada cada archivo usa un bloque índice completo, con capacidad para (tamaño del bloque / 4 B) punteros. Por ejemplo, con bloques de 4 KB quedan 4092 B útiles por bloque en enlazada y caben 1024 punteros por índice.
- **Contigua con first fit:** el archivo va en el primer hueco donde cabe completo.
- **Enlazada e indexada:** toman los primeros bloques libres del disco, estén donde estén. En indexada, el primero de ellos queda como bloque índice.
- **Índice de un solo nivel:** no hay índices enlazados ni multinivel. Por eso se valida al inicio que los punteros del archivo más grande quepan en un bloque.
- **Costo de acceso:** se cuenta cada lectura de bloque.
  - Contigua: 1. El bloque físico se calcula como base + bloque lógico, sin leer otros bloques.
  - Enlazada: bloque lógico + 1, porque hay que recorrer la cadena desde el inicio.
  - Indexada: 2, el índice y el bloque de datos.

  En los tres métodos se supone que la entrada del archivo (su `base`) ya está en memoria.
- **Fragmentación externa:** porcentaje del espacio libre que queda fuera del hueco libre más grande. Solo se calcula en contigua. En enlazada e indexada vale 0, porque cualquier bloque libre sirve para un archivo.
- **Límite de bloques:** 1.048.576 bloques como máximo (unos 32 MB de memoria para el arreglo). Evita pedir memoria excesiva y simulaciones que no terminan nunca.
- **Arreglo de archivos:** tiene tantas posiciones como bloques, porque cada archivo ocupa al menos un bloque.

## Concurrencia

- **Mutex único:** `candado` protege el disco, las estadísticas y la bandera de término. Cada evento (crear y medir, eliminar y medir, acceder) es una sola sección crítica.
- **Condición de carrera:** sin el mutex, un acceso podría recorrer una cadena o leer una tabla índice que otro hilo está liberando, o dos hilos podrían alterar a la vez el contador de bloques libres.
- **Deadlock:** hay un solo mutex y ningún hilo lo pide dos veces.
- **Bloqueo y starvation:** los `sleep` se hacen fuera del mutex y las secciones críticas son cortas.
- **Término:** el creador marca `fin` cuando un archivo no cabe. Los otros hilos lo revisan cada segundo y terminan. `main` los espera con `pthread_join`, muestra las estadísticas y libera la memoria.

## Evaluación y pruebas

- Compila sin advertencias con el comando de la rúbrica.
- Se probó con `-fsanitize=address,undefined` en los tres métodos, sin errores de memoria ni fugas.
- Con los ejemplos, el promedio de accesos es 1 en contigua, 2 en indexada y varios en enlazada, porque crece con la posición accedida. Contigua es el único método que termina por fragmentación externa.
- Comparación de los métodos:
  - contigua: el acceso más barato, pero sufre fragmentación externa;
  - enlazada: aprovecha cualquier bloque, pero el acceso aleatorio es lento y pierde 4 B por bloque;
  - indexada: accede con 2 lecturas y no tiene fragmentación externa, a cambio de un bloque índice por archivo.
- Limitaciones:
  - los archivos no se crean físicamente;
  - la semilla aleatoria depende de la hora, así que cada ejecución es distinta;
  - los tiempos son aproximados, porque los hilos duermen de a 1 s.
