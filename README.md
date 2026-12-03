# Tarea 3: Simulación de Asignación de Archivos

Integrantes: Benjamín Zuñiga, Maximiliano Santibañez.

El programa simula la gestión del almacenamiento secundario en un disco dividido lógicamente en bloques, permitiendo comparar los mecanismos de asignación contigua, enlazada e indexada frente a creaciones, eliminaciones y lecturas periódicas.

## Compilación y ejecución

Desde la carpeta del repositorio, en un entorno UNIX, se compila con:

```bash
g++ -Wall -Wextra -std=c++17 -lpthread simulador.cpp -o simulador
```

Para ejecutar la simulación en tiempo real:

```bash
./simulador
```

También se dejaron dos parámetros opcionales por consola para facilitar las pruebas repetibles o acelerar el reloj durante revisiones largas:

```bash
./simulador --semilla 42 --velocidad 10
```

`--semilla N` fija la semilla aleatoria y `--velocidad N` acelera los intervalos de tiempo por un factor entre 1 y 1000 (por defecto es 1, respetando los segundos reales del enunciado).

## Parámetros de entrada

Al iniciar, el programa solicita por entrada estándar:

1. Tamaño del disco en MB.
2. Tamaño de cada bloque en KB.
3. Mecanismo de asignación (`contigua`, `enlazada` o `indexada`, o bien `1`, `2`, `3`).
4. Tamaño mínimo y tamaño máximo de los archivos a generar, en KB.

Se valida que todos los valores sean enteros positivos dentro de rango, que el bloque no supere el tamaño del disco y que el tamaño máximo de archivo realmente quepa en el disco considerando el espacio extra de punteros o bloques índice según el mecanismo elegido.

## Funcionamiento y decisiones de diseño

El disco se divide en `(discoMB * 1024) / bloqueKB` bloques lógicos. Se mantiene en todo momento qué archivo ocupa cada bloque, el tipo de bloque (libre, datos o índice), la lista de archivos activos con sus bloques asociados y las estructuras propias de cada mecanismo usando punteros de 4 bytes (`TAM_PUNTERO = 4`):

- **Asignación contigua (`buscarHuecoContiguo`, `asignarEspacio`):** busca el primer tramo de bloques libres seguidos donde quepa el archivo completo (primer ajuste). Para localizar una posición lógica basta con sumar el desplazamiento de bloque al bloque inicial, por lo que toma 1 acceso a disco.
- **Asignación enlazada (`siguienteBloque`):** cada bloque de datos reserva 4 bytes para apuntar al siguiente bloque del archivo, dejando `tamBloqueBytes - 4` bytes útiles para datos. Los bloques pueden quedar repartidos en cualquier parte libre del disco y se enlazan en `siguienteBloque` hasta `-1`. Al simular una lectura lógica se recorre la cadena desde el primer bloque, contando `bloqueLogico + 1` accesos.
- **Asignación indexada (`tablaIndice`):** además de los bloques de datos, se asigna un bloque índice que guarda las direcciones físicas (en un bloque caben `tamBloqueBytes / 4` punteros). Si un archivo grande supera las entradas de un solo bloque índice, el último puntero del bloque índice enlaza a otro bloque índice adicional. Una lectura normal toma 2 accesos (bloque índice más bloque de datos), o uno más por cada bloque índice extra recorrido.

## Concurrencia, fragmentación y término

Los eventos temporales corren en tres hilos sincronizados mediante un mutex (`mtxDisco`) y una variable de condición (`cvFin`):

- `hiloCreacionPeriodica`: intenta crear un archivo de tamaño aleatorio dentro del rango cada 2 segundos (`eventoCrearArchivo`).
- `hiloEliminacionPeriodica`: espera hasta los 30 segundos y luego elimina un archivo activo al azar cada 5 segundos, liberando sus bloques de datos e índices (`eventoEliminarArchivo`).
- `hiloAccesoPeriodico`: a partir de los 30 segundos, cada 5 segundos elige un archivo y un byte aleatorio dentro de él, traduce esa posición lógica a su bloque físico mostrando la cantidad de accesos (`eventoAccederArchivo`) y registra el estado del disco.

En asignación contigua la fragmentación externa se mide como el porcentaje de bloques libres que quedan fuera del hueco contiguo más grande (`1 - huecoMayor / totalLibres`), ya que ese espacio libre no puede juntarse para un solo archivo grande. En enlazada e indexada la fragmentación externa efectiva es 0% porque los bloques libres sueltos siguen siendo utilizables sin restricción de contigüidad. Si el disco tiene hasta 512 bloques también se muestra un mapa en consola con el estado de cada bloque.

Cuando `eventoCrearArchivo` no logra ubicar un archivo nuevo (sea por falta de bloques libres totales o porque la fragmentación externa impide hallar un hueco contiguo), avisa por `cvFin` al resto de los hilos para cerrar de inmediato y llama a `imprimirResumenFinal`, mostrando utilización del disco, archivos creados y eliminados, fragmentación externa y el promedio de accesos a disco.

## Video de demostración

Enlace al video: https://drive.google.com/file/d/1eoSXFomALUT4fsWXXh1A0fRnrJ6pCzqG/view?usp=sharing
