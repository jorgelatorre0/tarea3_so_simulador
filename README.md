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
Ejemplo:

```
./simulador 1000
Tamaño del disco (MB): 1
Tamaño de cada bloque (KB): 1
Mecanismo de asignación (contigua, enlazada o indexada): contigua
Tamaño mínimo de los archivos (KB): 20
Tamaño máximo de los archivos (KB): 100
```

Con esto el disco tiene 1024 bloques de 1 KB y se crean archivos de 20 a 100 KB. Termina a los 40 a 50 segundos aproximadamente, cuando un archivo ya no cabe.

Si el disco tiene 256 bloques o menos, después de cada creación y eliminación se dibuja el mapa del disco (`.` libre, `#` dato, `I` bloque índice).

## 3.- Funciones Implementadas

Utilidades:

- `nombre_mecanismo`: devuelve el nombre del mecanismo para mostrarlo.
- `necesarios`: cuantos bloques hacen falta para guardar cierta cantidad de bytes (redondea hacia arriba).
- `imprimir_lista`: escribe los bloques de un archivo (solo los primeros 20 si son muchos).
- `imprimir_mapa`: dibuja el mapa del disco si es pequeño.

Fragmentación externa:

- `calcular_fragmentacion`: recorre el disco buscando huecos (grupos de bloques libres seguidos). Entrega la cantidad de huecos y el tamaño del mayor, y calcula la fragmentación externa como el porcentaje del espacio libre que no cabe en el hueco mayor.
- `imprimir_estado`: muestra la utilización del disco y la fragmentación externa, y la anota en el registro (máxima y promedio). Se llama después de cada creación y eliminación.

Asignación:

- `ocupar_bloque`: marca un bloque como ocupado por un archivo.
- `proximo_libre`: devuelve el siguiente bloque libre del disco.
- `buscar_hueco`: busca el primer hueco con n bloques libres seguidos.
- `asignar_contigua` / `asignar_enlazada` / `asignar_indexada`: asignan los bloques de un archivo según cada mecanismo. Si no se puede, devuelven `SinEspacio` o `Fragmentado` y no dejan nada asignado.

Eventos:

- `crear_archivo`: elige un tamaño al azar dentro del rango, asigna los bloques y muestra donde quedaron. Devuelve false si no se pudo (termina la simulación).
- `elegir_activo`: elige al azar uno de los archivos que existen.
- `eliminar_archivo`: elimina un archivo al azar y libera sus bloques.
- `acceder_archivo`: elige un archivo y una posición lógica (un byte) al azar, localiza el bloque según el mecanismo, muestra su ubicación física y cuenta los accesos a disco.
- `imprimir_estadisticas`: muestra las estadísticas finales.

Entrada y main:

- `leer_datos`: pide los datos por teclado y los valida.
- `main`: lee los argumentos y los datos, deja el disco vacío y ejecuta el ciclo principal, donde cada vuelta es un segundo simulado.

## 4.- Decisiones de Diseño

Un solo hilo y un reloj simulado. Como no hay concurrencia que modelar, el programa es un ciclo donde cada vuelta es un segundo. En cada vuelta: si el segundo es múltiplo de 2 se crea un archivo, y si es mayor o igual a 30 y múltiplo de 5 se elimina un archivo y se simula un acceso. Al final de la vuelta se duerme con `usleep`, así no hay busy-waiting y no hacen falta mutex ni semáforos.

Espacio de punteros e índices. En enlazada cada bloque pierde 4 bytes de datos por el puntero, por lo que un archivo necesita `ceil(bytes / (tamaño de bloque - 4))` bloques. En indexada se necesitan los bloques de datos más los bloques índice, y cada bloque índice guarda `tamaño de bloque / 4 - 1` punteros a datos y uno al siguiente bloque índice. Estos bloques ocupan lugar en el disco y cuentan en la utilización.

Accesos necesarios. Contigua: 1. Enlazada: el número del bloque lógico más 1, porque hay que seguir los punteros desde el primer bloque. Indexada: los bloques índice que hay que leer hasta llegar al que apunta al bloque buscado, más 1 por el bloque de datos. Se asume que el directorio guarda el bloque inicial (o el primer bloque índice) del archivo y que no cuenta como acceso.

Fin de la simulación. Antes de asignar se comprueba si hay espacio, así un archivo que no cabe no deja nada a medias. En contigua se distingue entre "no hay espacio suficiente" (hay menos bloques libres de los necesarios) y "fragmentación externa" (hay bloques suficientes pero no seguidos). En enlazada e indexada solo puede fallar por falta de espacio, porque los bloques no tienen que estar juntos.

Registro de la fragmentación externa. Se mide después de cada creación y eliminación y se guarda el máximo y el promedio. Se calcula igual en los tres mecanismos, pero solo en contigua impide asignar archivos. En enlazada e indexada es un dato informativo (cuan partido está el espacio libre), ya que no afecta la asignación.

Primer ajuste. En contigua se usa el primer hueco donde cabe el archivo, por ser lo más simple. En enlazada e indexada se toman los primeros bloques libres del disco en orden.

Reproducibilidad. Con la misma semilla y los mismos datos de entrada la simulación se repite exactamente igual (no hay hilos).

## 5.- Limitaciones

- Máximo 1000000 bloques, 100000 archivos y bloques de hasta 1024 KB.
- El índice de la indexada se encadena (varios bloques índice enlazados). No se implementó índice de varios niveles.
- Los tamaños de archivo se dan en KB enteros, y las posiciones lógicas de acceso se eligen al azar dentro del archivo.
- No hay directorios ni nombres de archivo: cada archivo se identifica por su número de creación.
- Si se interrumpe con Ctrl+C no se muestran las estadísticas.
- Los datos de entrada se leen del teclado en el orden indicado, y no se vuelve a preguntar si uno es inválido.

https://drive.google.com/file/d/1g-TqKMSJ22r05KAym_q3tiW_Fv3fqiPE/view?usp=sharing
