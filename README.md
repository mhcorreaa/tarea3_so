# Tarea 3 SO: Simulación de Asignación de Archivos en Disco

· Sebastián Saldivia, Martín Correa

Simulador de asignación de bloques de disco con los métodos contiguo, enlazado e indexado. Crea, elimina y accede a archivos de forma periódica y, al terminar, muestra estadísticas.

**Video:** [enlace al video](https://youtu.be/V8vpdUpwsu8)

## Compilación y ejecución

```bash
gcc -Wall -Wextra -std=c17 -o tarea3 main.c -lpthread
./tarea3 <disco_MB> <bloque_KB> <metodo> <min_KB> <max_KB>
```

- `disco_MB` y `bloque_KB`: tamaño del disco en MB y de cada bloque en KB (enteros mayores que 0).
- `metodo`: `0` contigua, `1` enlazada, `2` indexada.
- `min_KB` y `max_KB`: rango de tamaño de los archivos en KB, con `0 < min_KB <= max_KB`.

```bash
./tarea3 8 64 0 128 512   # contigua
./tarea3 8 16 1 64 512    # enlazada
./tarea3 8 32 2 64 512    # indexada
```

Los argumentos se validan antes de iniciar: deben ser enteros, y el archivo más grande debe caber en el disco y, en indexada, en un solo bloque índice. El disco admite como máximo 1.048.576 bloques.

## Funcionamiento

- Cada 2 s se crea un archivo de tamaño aleatorio y se le asignan bloques según el método.
- Desde los 30 s, cada 5 s se elimina un archivo al azar y se accede a una posición lógica de otro, mostrando el bloque físico y la cantidad de accesos.
- La fragmentación externa se mide después de cada creación y eliminación.
- La simulación termina cuando un archivo no cabe, por falta de espacio o, en contigua, por fragmentación externa. Al final se muestran el uso del disco, los archivos creados y eliminados, la fragmentación (final, promedio y máxima) y el promedio de accesos.

## Funciones principales

- `verificar`: valida los argumentos.
- `bloquesNecesarios`: calcula los bloques de un archivo, contando punteros y bloque índice.
- `asignar*` y `liberar*`: asignan y liberan bloques en cada método (contigua, enlazada, indexada).
- `crearArchivo`, `eliminarArchivo` y `accederPosicion`: los tres eventos de la simulación.
- `medirFragmentacion` y `mostrarEstadisticas`: registran y muestran los resultados.
- `hiloCreador`, `hiloEliminador` y `hiloAccesos`: ejecutan cada evento con su periodo.

## Decisiones de diseño

- **Estructuras:** el disco tiene un arreglo de bloques (libre u ocupado) y uno de archivos. Cada archivo guarda su `base`: el primer bloque en contigua, el inicio de la cadena en enlazada y el bloque índice en indexada.
- **Punteros de 4 B:** en enlazada cada bloque pierde 4 B para apuntar al siguiente. En indexada cada archivo usa un bloque índice completo, con capacidad para (tamaño del bloque / 4) punteros.
- **Contigua con first fit:** el archivo va en el primer hueco donde cabe.
- **Accesos:** se cuenta cada lectura de bloque. Contigua cuesta 1, enlazada cuesta bloque lógico + 1 e indexada cuesta 2 (índice y dato).
- **Fragmentación externa:** porcentaje del espacio libre fuera del hueco más grande. Solo aplica a contigua; en las otras vale 0, porque cualquier bloque libre sirve.
- **Concurrencia:** tres hilos comparten el disco protegido por un mutex, lo que evita condiciones de carrera. Las esperas se hacen fuera del mutex.
