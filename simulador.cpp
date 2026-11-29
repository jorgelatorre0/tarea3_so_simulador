#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <cstdlib>
#include <ctime>
#include <unistd.h>
using namespace std;

//Simulador de asignación de archivos en disco: contigua, enlazada e indexada

//Constantes

//Valor de bloque libre, o de bloque sin puntero siguiente
#define ninguno -1
//Máximo de bloques que puede tener el disco
#define max_bloques 1000000
//Máximo de archivos que se pueden crear en una simulación
#define max_archivos 100000
//Tamaño en bytes de un puntero (enlazada: puntero al siguiente bloque, indexada: puntero a un bloque)
#define bytes_puntero 4
//Cada cuantos segundos se crea un archivo
#define intervalo_creacion 2
//Segundo desde el cual empiezan las eliminaciones y los accesos
#define inicio_eventos 30
//Cada cuantos segundos se elimina un archivo y se simula un acceso
#define intervalo_eventos 5
//Milisegundos que dura un segundo simulado por defecto (1000 = tiempo real)
#define ms_por_segundo_defecto 1000
//Tamaño máximo de bloque aceptado, en KB
#define max_bloque_kb 1024
//Si el disco tiene hasta esta cantidad de bloques, se dibuja el mapa del disco
#define max_mapa 256
//Bloques que se dibujan por fila del mapa
#define bloques_por_fila 64
//Cantidad máxima de bloques de un archivo que se escriben en pantalla
#define max_bloques_mostrados 20

//Mecanismos de asignación
enum Mecanismo{Contigua, Enlazada, Indexada};

//Resultado de intentar asignar un archivo
enum Asignacion{Asignado, SinEspacio, Fragmentado};

//Un archivo simulado (no existe físicamente), solo se guarda donde está en el disco
struct Archivo{
    //true si el archivo existe (creado y no eliminado)
    bool activo;
    //Tamaño del archivo en KB
    int tam_kb;
    //Bloques de datos del archivo, en orden lógico (el primero tiene el principio del archivo)
    vector<int> bloques;
    //Bloques índice del archivo (solo en indexada), en el orden en que se recorren
    vector<int> indices;
};

//Parámetros de la simulación (se leen al partir y después solo se consultan)

//Mecanismo elegido, cantidad de bloques del disco y tamaño de cada bloque en bytes
static Mecanismo mecanismo;
static int num_bloques;
static int tam_bloque_bytes;
//Rango de tamaños de los archivos en KB
static int tam_min_kb;
static int tam_max_kb;
//Enlazada: bytes de datos que caben en un bloque (el bloque trae un puntero al siguiente)
static int datos_por_bloque_enlazada;
//Indexada: punteros a bloques de datos que caben en un bloque índice (un puntero queda para el siguiente bloque índice)
static int datos_por_indice;
//Milisegundos que dura un segundo simulado
static int ms_por_segundo;

//Estado del disco

//duenio[b] es el archivo que tiene el bloque b, o ninguno si esta libre
static int duenio[max_bloques];
//es_indice[b] es true si el bloque b es un bloque índice (solo para dibujar el mapa)
static bool es_indice[max_bloques];
//siguiente[b] es el puntero guardado dentro del bloque b: en enlazada el siguiente bloque del archivo, en indexada el siguiente bloque índice
static int siguiente[max_bloques];
//Bloques libres que quedan
static int libres;
//Los archivos, el id de un archivo es su posición en este arreglo (se asignan en orden de creación)
static Archivo archivos[max_archivos];

//Estadísticas

//Archivos creados, eliminados y existentes ahora
static int creados = 0;
static int eliminados = 0;
static int activos = 0;
//Accesos simulados: cuantos se hicieron y cuantos accesos a disco costaron en total
static int num_accesos = 0;
static long long total_accesos = 0;
//Registro de la fragmentación externa: máxima, suma y cantidad de mediciones (para el promedio)
static double frag_max = 0;
static double frag_suma = 0;
static int frag_mediciones = 0;
