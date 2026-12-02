# Simulador de Asignación de Archivos - Tarea 3 Sistemas Operativos

Integrantes: Fernando Letelier - Jorge Latorre

## 1.- Descripción

Simulador de la gestión del almacenamiento secundario. El disco se divide en bloques y se guarda un registro de cuales están libres u ocupados. Cada 2 segundos se crea un archivo (simulado, no se crea físicamente) de tamaño aleatorio dentro de un rango, y se le asignan bloques según el mecanismo elegido: contigua, enlazada o indexada. A partir de los 30 segundos, cada 5 segundos se elimina un archivo al azar (liberando sus bloques) y se simula un acceso a una posición lógica de otro archivo al azar, mostrando el bloque físico y la cantidad de accesos a disco necesarios para encontrarlo. La simulación termina cuando un archivo nuevo no se puede almacenar, y ahí se muestran las estadísticas.

Mecanismos:

- Contigua: el archivo ocupa bloques seguidos (primer ajuste: el primer hueco donde cabe). Puede fallar por falta de espacio o por fragmentación externa (hay bloques libres suficientes, pero no seguidos). Acceder a un bloque cuesta 1 acceso, porque se calcula directo desde el bloque inicial.
- Enlazada: cada bloque guarda un puntero (4 bytes) al siguiente, por lo que en cada bloque caben 4 bytes menos de datos. Los bloques pueden estar en cualquier parte del disco. Para llegar al bloque lógico k hay que recorrer la lista desde el primero: k + 1 accesos.
- Indexada: un bloque índice guarda los punteros (4 bytes cada uno) a los bloques de datos del archivo. Si un bloque índice no alcanza, se encadena con otro (su último puntero apunta al siguiente bloque índice). Para llegar a un bloque de datos se leen los bloques índice necesarios y después el bloque de datos: normalmente 2 accesos.

Lo que se guarda para hacer el seguimiento:

- `duenio[b]`: archivo dueño del bloque b (o libre).
- `siguiente[b]`: puntero guardado dentro del bloque b (enlazada: siguiente bloque del archivo, indexada: siguiente bloque índice).
- Por cada archivo: su tamaño, la lista de sus bloques de datos en orden lógico y, en indexada, la lista de sus bloques índice.

## 2.- Compilación y uso

Compilar:

```
g++ -Wall -Wextra -std=c++17 -o simulador simulador.cpp -lpthread
```

Ejecutar:

```
./simulador [ms_por_segundo] [semilla]
```

Los dos argumentos son opcionales:

- `ms_por_segundo`: milisegundos reales que dura un segundo simulado. Por defecto 1000 (tiempo real). Con un número menor la simulación va más rápida (por ejemplo 100 la hace 10 veces más rápida), útil para probar.
- `semilla`: semilla de los números aleatorios, para repetir una prueba. Por defecto es la hora actual y se muestra al empezar.

Al ejecutar, el programa pide por teclado:

1. Tamaño del disco (MB).
2. Tamaño de cada bloque (KB), entre 1 y 1024.
3. Mecanismo de asignación: `contigua`, `enlazada` o `indexada`.
4. Tamaño mínimo de los archivos (KB).
5. Tamaño máximo de los archivos (KB).

El disco no puede tener más de 1000000 bloques (disco en MB x 1024 / bloque en KB). Si algún dato no es válido, el programa muestra un mensaje y termina con código 1.

